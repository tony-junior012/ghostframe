#include "gui.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"

#include "arquivo.h"
#include "dialogos.h"
#include "externo/tinyfiledialogs.h"
#include "imagem.h"
#include "marca.h"
#include "metricas.h"
#include "pacote.h"
#include "rastreio.h"
#include "registro.h"
#include "selo.h"
#include "stego.h"
#include "ui.h"

#define PASTA_SAIDA   "saida"
#define ARQ_HISTORICO "saida/historico.log"
#define ARQ_LOTE      "saida/lote.csv"
#define ARQ_ERROS     "saida/erros_gui.txt"
#define TAM_CAMINHO   1024

typedef enum { MODO_ESCONDER, MODO_RASTREAR, MODO_SELAR, MODO_ANALISAR, MODO_HISTORICO, MODO_LIMITES, MODO_QTD } Modo;
typedef enum { VISAO_NORMAL, VISAO_BIT0, VISAO_DIFERENCA } Visao;

/* Cada clique de botao so ANOTA o que fazer; a acao roda no quadro seguinte,
 * depois de a tela mostrar "Processando..." (a derivacao da chave leva ~0,3 s
 * por operacao e congelaria a janela sem aviso). Acoes "DLG" abrem uma janela
 * nativa do sistema para escolher ou salvar um arquivo. */
typedef enum {
    ACAO_NENHUMA,
    ACAO_DLG_ABRIR, ACAO_ABRIR_CAMINHO, ACAO_DLG_SALVAR,
    ACAO_DLG_ARQUIVO, ACAO_DLG_CSV, ACAO_DLG_COMPARAR,
    ACAO_ESCONDER, ACAO_EXTRAIR, ACAO_GERAR, ACAO_IDENTIFICAR,
    ACAO_SELAR, ACAO_VERIFICAR, ACAO_COMPARAR_ORIGINAL,
    ACAO_SALVAR_MAPA, ACAO_SALVAR_PLANO
} Acao;

typedef struct {
    Imagem   *img;               /* imagem em edicao */
    Imagem   *base;              /* copia de como ela estava ao ser aberta */
    Imagem   *comparada;         /* ultima imagem escolhida em "Outra imagem..." (NULL = usa a base) */
    char      nome_comparada[TAM_CAMINHO];
    Texture2D tex;
    int       tem_tex, refazer_tex;
    Visao     visao;
    Modo      modo;
    Acao      pendente;
    int       pendente_mostrado;
    char      caminho_tmp[TAM_CAMINHO];   /* caminho entregue por arrastar-e-soltar */

    CampoTexto c_mensagem, c_senha;
    int  tipo_conteudo;          /* 0 = esconder texto, 1 = esconder arquivo */
    int  espalhar;
    char arquivo_esconder[TAM_CAMINHO];
    long tam_arquivo;            /* tamanho dele em bytes (-1 = nao deu para medir) */
    char arquivo_csv[TAM_CAMINHO];
    int  nao_salva;              /* a imagem em memoria tem mudancas ainda nao gravadas */

    char  status[640];
    Color cor_status;
    char  resultado[4096];       /* caixa de resultado do modo atual */
    float rolagem;
    int   selo_estado;           /* -1 nenhum, 0 valido, 1 alterado, 2 ausente, 3 pede senha */

    int    tem_stats;            /* ultima comparacao (aba Analisar) */
    double stat_mse, stat_psnr;  /* psnr < 0 = infinito */
    size_t stat_alterados;

    Registro log;
    long erro_pos;               /* posicao do arquivo de erros antes da acao */

    double splash_inicio;        /* quando a tela de abertura apareceu (< 0: ja saiu) */
} App;

/* ---- mensagens ---------------------------------------------------------- */

static void dizer(App *a, Color cor, const char *formato, ...)
{
    va_list args;
    va_start(args, formato);
    vsnprintf(a->status, sizeof a->status, formato, args);
    va_end(args);
    a->cor_status = cor;
}

/* Caminho completo de um arquivo relativo (para o usuario saber onde foi parar). */
static void caminho_completo(const char *relativo, char *dest, size_t cap)
{
    char pasta[TAM_CAMINHO];
    arquivo_pasta_atual(pasta, sizeof pasta);
    snprintf(dest, cap, "%s/%s", pasta, relativo);
}

/* Imagem de referencia da aba Analisar e da visao "Diferenca": a ultima escolhida em
 * "Outra imagem...", ou, se nenhuma, a imagem como estava ao ser aberta. */
static const Imagem *referencia(const App *a)
{
    return a->comparada != NULL ? a->comparada : a->base;
}

static void esquecer_comparada(App *a)
{
    liberar_imagem(a->comparada);
    a->comparada = NULL;
    a->nome_comparada[0] = '\0';
}

static void resultado_definir(App *a, const char *texto)
{
    snprintf(a->resultado, sizeof a->resultado, "%s", texto);
    a->rolagem = 0;
}

/* Os modulos do nucleo explicam seus erros em stderr; redirecionamos o stderr
 * para um arquivo e mostramos a ultima linha na janela. */
static void erros_iniciar(App *a)
{
    arquivo_criar_pasta(PASTA_SAIDA);
    if (freopen(ARQ_ERROS, "w", stderr) == NULL)
        a->erro_pos = -1;
}

static void erros_marcar(App *a)
{
    fflush(stderr);
    a->erro_pos = ftell(stderr);
}

/* Devolve a ultima linha escrita em stderr desde erros_marcar (ou "" se nada). */
static void erros_ler(const App *a, char *dest, size_t cap)
{
    dest[0] = '\0';
    if (a->erro_pos < 0)
        return;
    fflush(stderr);
    size_t n = 0;
    unsigned char *texto = arquivo_ler_tudo(ARQ_ERROS, 1u << 20, &n);
    if (texto == NULL)
        return;
    if ((size_t)a->erro_pos < n) {
        char *ini = (char *)texto + a->erro_pos;
        size_t len = strlen(ini);
        while (len > 0 && (ini[len - 1] == '\n' || ini[len - 1] == '\r'))
            ini[--len] = '\0';
        char *ultima = strrchr(ini, '\n');
        snprintf(dest, cap, "%s", ultima != NULL ? ultima + 1 : ini);
    }
    free(texto);
}

/* Os erros do nucleo citam o caminho inteiro entre aspas: 'E:\pasta\...\foto.bmp'.
 * Num caminho longo, a barra de status cortaria a frase antes do motivo; por isso
 * cada trecho entre aspas vira so o nome do arquivo: 'foto.bmp'. */
static void encurtar_caminhos(const char *origem, char *dest, size_t cap)
{
    size_t n = 0;
    while (*origem != '\0' && n + 1 < cap) {
        const char *fecha = *origem == '\'' ? strchr(origem + 1, '\'') : NULL;
        if (fecha != NULL) {
            const char *nome = origem + 1;                 /* ultimo pedaco depois de / ou \ */
            for (const char *p = origem + 1; p < fecha; p++)
                if (*p == '/' || *p == '\\')
                    nome = p + 1;
            int k = snprintf(dest + n, cap - n, "'%.*s'", (int)(fecha - nome), nome);
            if (k < 0 || (size_t)k >= cap - n)
                break;
            n += (size_t)k;
            origem = fecha + 1;
        } else {
            dest[n++] = *origem++;
        }
    }
    dest[n] = '\0';
}

static void falhou(App *a, const char *o_que)
{
    char motivo[3 * TAM_CAMINHO], curto[640];
    erros_ler(a, motivo, sizeof motivo);
    encurtar_caminhos(motivo[0] != '\0' ? motivo : o_que, curto, sizeof curto);
    dizer(a, COR_ERRO, "%s", curto);
}

/* ---- janelas nativas de arquivo (dialogos.c) ------------------------------ */

/* Mostra "Abrir" e devolve 1 se um arquivo foi escolhido (gravado em "destino",
 * TAM_CAMINHO bytes). Cancelar nao faz nada; um erro vai para a barra de status. */
static int escolher_arquivo(App *a, const char *titulo, FiltroDialogo filtro, char *destino)
{
    ResultadoDialogo r = dialogo_abrir_arquivo(GetWindowHandle(), titulo, filtro, destino, TAM_CAMINHO);
    if (r == DIALOGO_ERRO)
        falhou(a, "Não foi possível escolher o arquivo.");
    return r == DIALOGO_OK;
}

/* ---- imagem na tela ----------------------------------------------------- */

/* Engorda cada ponto claro (3x3): na visao "Diferenca" os pixels alterados sao
 * minusculos e sumiriam ao reduzir a imagem para caber na tela. So afeta o que
 * e mostrado, nunca a imagem de verdade. */
static Imagem *dilatar(const Imagem *src)
{
    Imagem *dst = criar_imagem(src->largura, src->altura);
    if (dst == NULL)
        return NULL;
    for (int y = 0; y < src->altura; y++) {
        for (int x = 0; x < src->largura; x++) {
            unsigned char r = 0, g = 0, b = 0;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    int yy = y + dy, xx = x + dx;
                    if (yy < 0 || yy >= src->altura || xx < 0 || xx >= src->largura)
                        continue;
                    const Pixel *p = &src->pixels[yy][xx];
                    if (p->r > r) r = p->r;
                    if (p->g > g) g = p->g;
                    if (p->b > b) b = p->b;
                }
            }
            dst->pixels[y][x].r = r;
            dst->pixels[y][x].g = g;
            dst->pixels[y][x].b = b;
        }
    }
    return dst;
}

#define LADO_MAXIMO_TELA 4096

/* Copia reduzida (um pixel a cada "passo") so para mostrar: placas de video
 * tem um tamanho maximo de textura. A imagem de verdade nao muda. */
static Imagem *reduzir_para_tela(const Imagem *src)
{
    int maior = src->largura > src->altura ? src->largura : src->altura;
    int passo = (maior + LADO_MAXIMO_TELA - 1) / LADO_MAXIMO_TELA;
    Imagem *dst = criar_imagem((src->largura + passo - 1) / passo, (src->altura + passo - 1) / passo);
    if (dst == NULL)
        return NULL;
    for (int y = 0; y < dst->altura; y++)
        for (int x = 0; x < dst->largura; x++)
            dst->pixels[y][x] = src->pixels[y * passo][x * passo];
    return dst;
}

static void textura_atualizar(App *a)
{
    if (a->tem_tex) {
        UnloadTexture(a->tex);
        a->tem_tex = 0;
    }
    a->refazer_tex = 0;
    if (a->img == NULL)
        return;

    Imagem *derivada = NULL;
    const Imagem *fonte = a->img;
    if (a->visao == VISAO_BIT0) {
        derivada = metricas_plano_de_bits(a->img, 0);
        fonte = derivada;
    } else if (a->visao == VISAO_DIFERENCA) {
        const Imagem *ref = referencia(a);
        Imagem *mapa = ref != NULL ? metricas_mapa_diferenca(ref, a->img, 255) : NULL;
        derivada = mapa != NULL ? dilatar(mapa) : NULL;
        liberar_imagem(mapa);
        fonte = derivada;
    }
    if (fonte != NULL) {
        Imagem *menor = NULL;
        if (fonte->largura > LADO_MAXIMO_TELA || fonte->altura > LADO_MAXIMO_TELA)
            menor = reduzir_para_tela(fonte);
        a->tex = ui_textura(menor != NULL ? menor : fonte);
        a->tem_tex = a->tex.id != 0;
        liberar_imagem(menor);
    }
    if (!a->tem_tex)
        dizer(a, COR_ERRO, "Sem memória para mostrar a imagem na tela.");
    liberar_imagem(derivada);
}

/* ---- acoes -------------------------------------------------------------- */

static void log_acao(App *a, const char *op, const char *arq, int ok)
{
    registro_adicionar(&a->log, op, arq, ok);
}

static void acao_abrir(App *a, const char *caminho)
{
    Imagem *nova = carregar_bmp(caminho);
    log_acao(a, "abrir", caminho, nova != NULL);
    if (nova == NULL) {
        falhou(a, "Não foi possível abrir a imagem (só aceito BMP de 24 bits sem compressão).");
        return;
    }
    liberar_imagem(a->img);
    liberar_imagem(a->base);
    esquecer_comparada(a);
    a->img = nova;
    a->base = clonar_imagem(nova);
    a->visao = VISAO_NORMAL;
    a->refazer_tex = 1;
    a->selo_estado = -1;
    a->nao_salva = 0;
    a->tem_stats = 0;
    resultado_definir(a, "");
    dizer(a, COR_OK, "Imagem aberta: %dx%d pixels; cabem até %zu bytes.",
          nova->largura, nova->altura, stego_capacidade_payload(nova));
}

static void acao_salvar(App *a, const char *destino)
{
    if (arquivo_mesmo(destino, a->img->meta.nome)) {
        dizer(a, COR_AVISO, "Por segurança, não sobrescrevo o original. Escolha outro nome.");
    } else if (salvar_bmp(a->img, destino) == 0) {
        dizer(a, COR_OK, "Imagem salva em '%s'.", destino);
        a->nao_salva = 0;
        log_acao(a, "salvar", destino, 1);
    } else {
        falhou(a, "Não foi possível salvar a imagem.");
        log_acao(a, "salvar", destino, 0);
    }
}

static void acao_esconder(App *a)
{
    const char *senha = a->c_senha.texto;
    if (a->espalhar && senha[0] == '\0') {
        dizer(a, COR_AVISO, "Espalhar os bits exige uma senha.");
        return;
    }

    Pacote *p = NULL;
    if (!a->tipo_conteudo) {
        if (a->c_mensagem.texto[0] == '\0') {
            dizer(a, COR_AVISO, "Digite a mensagem a esconder.");
            return;
        }
        p = criar_pacote(TIPO_TEXTO, NULL, (const unsigned char *)a->c_mensagem.texto,
                         strlen(a->c_mensagem.texto));
    } else {
        if (a->arquivo_esconder[0] == '\0') {
            dizer(a, COR_AVISO, "Escolha o arquivo a esconder.");
            return;
        }
        size_t tam = 0;
        unsigned char *dados = arquivo_ler_tudo(a->arquivo_esconder, TAM_PAYLOAD_MAX, &tam);
        if (dados == NULL || tam == 0) {
            free(dados);
            falhou(a, "Não foi possível ler o arquivo (ou ele está vazio).");
            log_acao(a, "esconder_arquivo", a->arquivo_esconder, 0);
            return;
        }
        char nome[TAM_NOME_ARQUIVO];
        arquivo_sanitizar_nome(arquivo_nome_base(a->arquivo_esconder), nome, sizeof nome);
        p = criar_pacote(TIPO_ARQUIVO, nome, dados, tam);
        free(dados);
    }
    if (p == NULL) {
        falhou(a, "Conteúdo grande demais ou sem memória.");
        return;
    }

    Imagem *antes = clonar_imagem(a->img);
    int r = antes != NULL ? stego_embutir_ex(a->img, p, senha, a->espalhar) : -1;
    const char *op = a->tipo_conteudo ? "esconder_arquivo" : "esconder_texto";
    if (r == 0) {
        int dif_max = 0;
        size_t alterados = imagem_comparar(antes, a->img, &dif_max);
        double psnr = metricas_psnr(metricas_mse(antes, a->img));
        char buf[640];
        snprintf(buf, sizeof buf,
                 "Escondidos %u bytes%s%s.\n"
                 "Canais alterados: %zu de %zu (no máximo 1 nível de diferença).\n"
                 "PSNR: %.2f dB. Acima de 50 dB ninguém percebe a diferença.\n\n"
                 "O visor passou para \"Diferença\": cada ponto é um canal que mudou. "
                 "Agora use \"Salvar como…\" no alto da janela.",
                 (unsigned)p->cab.tamanho, senha[0] != '\0' ? ", cifrados" : "",
                 a->espalhar ? " e espalhados" : "", alterados, imagem_total_canais(a->img), psnr);
        resultado_definir(a, buf);
        dizer(a, COR_OK, "Conteúdo escondido. Falta salvar a imagem.");
        a->selo_estado = -1;
        a->tem_stats = 0;
        esquecer_comparada(a);           /* "Diferenca" volta a mostrar o que mudou desde a abertura */
        a->nao_salva = 1;
        a->visao = VISAO_DIFERENCA;
        a->refazer_tex = 1;
    } else {
        falhou(a, "O conteúdo não cabe nesta imagem.");
    }
    log_acao(a, op, a->img->meta.nome, r == 0);
    liberar_imagem(antes);
    liberar_pacote(p);
}

static void acao_extrair(App *a)
{
    StatusExtracao st;
    Pacote *p = stego_extrair_ex(a->img, a->c_senha.texto, &st);
    if (p == NULL) {
        const char *msg;
        switch (st) {
        case EXTRACAO_SEM_MENSAGEM:     msg = "Nenhuma mensagem encontrada nesta imagem."; break;
        case EXTRACAO_TAMANHO_INVALIDO: msg = "Cabeçalho inválido: o tamanho não cabe na imagem."; break;
        case EXTRACAO_CORROMPIDO:       msg = "Há uma mensagem, mas a senha está errada ou os dados foram alterados."; break;
        case EXTRACAO_SENHA_NECESSARIA: msg = "Há uma mensagem cifrada aqui. Informe a senha."; break;
        default:                        msg = "Erro de memória ao extrair."; break;
        }
        dizer(a, COR_AVISO, "%s", msg);
        resultado_definir(a, msg);
        log_acao(a, "extrair", a->img->meta.nome, 0);
        return;
    }

    char buf[4096];
    int ok = 1;
    if (p->cab.tipo == TIPO_TEXTO && p->cab.tamanho > 3000) {
        /* nao cabe na caixa de resultado: salva inteiro em um arquivo .txt */
        char destino[256], completo[2 * TAM_CAMINHO];
        arquivo_criar_pasta(PASTA_SAIDA);
        arquivo_caminho_livre(PASTA_SAIDA, "mensagem_extraida.txt", destino, sizeof destino);
        ok = arquivo_gravar(destino, p->dados, p->cab.tamanho) == 0;
        if (ok) {
            int corte = 1500;                    /* corta sem partir um caractere acentuado */
            while (corte > 0 && (p->dados[corte] & 0xC0) == 0x80)
                corte--;
            caminho_completo(destino, completo, sizeof completo);
            snprintf(buf, sizeof buf, "Mensagem de texto longa (%u bytes), salva inteira em:\n%s\n\n"
                     "Começo da mensagem:\n%.*s…", (unsigned)p->cab.tamanho, completo, corte,
                     (const char *)p->dados);
            dizer(a, COR_OK, "Mensagem extraída para '%s'.", destino);
        } else {
            snprintf(buf, sizeof buf, "Não foi possível gravar a mensagem extraída.");
            falhou(a, buf);
        }
    } else if (p->cab.tipo == TIPO_TEXTO) {
        snprintf(buf, sizeof buf, "Mensagem de texto (%u bytes):\n\n%s", (unsigned)p->cab.tamanho,
                 (const char *)p->dados);
        dizer(a, COR_OK, "Mensagem extraída.");
    } else if (p->cab.tipo == TIPO_ARQUIVO) {
        char nome[TAM_NOME_ARQUIVO], destino[256];
        arquivo_sanitizar_nome(p->cab.nome_arquivo, nome, sizeof nome);
        arquivo_criar_pasta(PASTA_SAIDA);
        arquivo_caminho_livre(PASTA_SAIDA, nome, destino, sizeof destino);
        ok = arquivo_gravar(destino, p->dados, p->cab.tamanho) == 0;
        if (ok) {
            char completo[2 * TAM_CAMINHO];
            caminho_completo(destino, completo, sizeof completo);
            snprintf(buf, sizeof buf, "Arquivo escondido recuperado (%u bytes).\n\nSalvo em:\n%s", (unsigned)p->cab.tamanho, completo);
            dizer(a, COR_OK, "Arquivo recuperado em '%s'.", destino);
        } else {
            snprintf(buf, sizeof buf, "Não foi possível gravar o arquivo recuperado.");
            falhou(a, buf);
        }
    } else if (p->cab.tipo == TIPO_RASTREIO) {
        snprintf(buf, sizeof buf, "Esta imagem tem um identificador de cópia: %.*s\n\nUse o modo Rastrear para descobrir a quem ela foi entregue.",
                 (int)p->cab.tamanho, (const char *)p->dados);
        dizer(a, COR_OK, "Identificador de cópia encontrado.");
    } else {
        snprintf(buf, sizeof buf, "Esta imagem tem um selo de integridade. Use o modo Selar para verificar.");
        dizer(a, COR_OK, "Selo encontrado.");
    }
    resultado_definir(a, buf);
    log_acao(a, "extrair", a->img->meta.nome, ok);
    liberar_pacote(p);
}

static void acao_gerar(App *a)
{
    if (a->espalhar && a->c_senha.texto[0] == '\0') {
        dizer(a, COR_AVISO, "Espalhar os bits exige uma senha.");
        return;
    }
    if (a->arquivo_csv[0] == '\0') {
        dizer(a, COR_AVISO, "Escolha primeiro o CSV de destinatários (nome;email).");
        return;
    }
    int qtd = 0;
    Destinatario *lista = rastreio_carregar_csv(a->arquivo_csv, &qtd);
    if (lista == NULL) {
        falhou(a, "Não consegui ler destinatários desse CSV (formato: nome;email).");
        log_acao(a, "gerar_copias", a->arquivo_csv, 0);
        return;
    }
    int geradas = arquivo_criar_pasta(PASTA_SAIDA) == 0
                      ? rastreio_gerar(a->img, arquivo_nome_base(a->img->meta.nome), lista, qtd,
                                       PASTA_SAIDA "/copias", a->c_senha.texto, a->espalhar, ARQ_LOTE)
                      : -1;
    if (geradas < 0) {
        falhou(a, "Não foi possível gerar as cópias (imagem pequena demais?).");
    } else {
        char buf[4096];
        char pasta_copias[2 * TAM_CAMINHO], livro[2 * TAM_CAMINHO];
        caminho_completo(PASTA_SAIDA "/copias", pasta_copias, sizeof pasta_copias);
        caminho_completo(ARQ_LOTE, livro, sizeof livro);
        size_t n = (size_t)snprintf(buf, sizeof buf, "%d de %d cópias geradas em:\n%s\n\nLivro-razão:\n%s\n\n",
                                    geradas, qtd, pasta_copias, livro);
        for (int i = 0; i < qtd && n < sizeof buf - 160; i++)
            if (lista[i].arquivo[0] != '\0')
                n += (size_t)snprintf(buf + n, sizeof buf - n, "%s   %s\n", lista[i].id, lista[i].nome);
        resultado_definir(a, buf);
        dizer(a, COR_OK, "%d cópias rastreadas geradas. Guarde o livro-razão%s.", geradas,
              a->c_senha.texto[0] != '\0' ? " e a senha" : "");
    }
    log_acao(a, "gerar_copias", a->img->meta.nome, geradas > 0);
    free(lista);
}

static void acao_identificar(App *a)
{
    char id[TAM_ID_COPIA + 1];
    Destinatario dono;
    memset(&dono, 0, sizeof dono);
    StatusRastreio st = rastreio_identificar(a->img, a->c_senha.texto, ARQ_LOTE, id, &dono);
    char buf[2400];
    switch (st) {
    case RASTREIO_OK:
        snprintf(buf, sizeof buf, "Origem identificada.\n\nID da cópia: %s\nDestinatário: %s\nE-mail: %s\nArquivo original: %s",
                 id, dono.nome, dono.email, dono.arquivo);
        dizer(a, COR_OK, "Esta cópia foi entregue a %s.", dono.nome);
        break;
    case RASTREIO_ID_DESCONHECIDO:
        snprintf(buf, sizeof buf, "ID da cópia: %s\nMas ele não consta no livro-razão (%s).", id, ARQ_LOTE);
        dizer(a, COR_AVISO, "ID encontrado, mas não está no livro-razão.");
        break;
    case RASTREIO_SENHA:
        snprintf(buf, sizeof buf, "Há um identificador cifrado: senha ausente ou incorreta.");
        dizer(a, COR_AVISO, "Senha ausente ou incorreta.");
        break;
    default:
        snprintf(buf, sizeof buf, "Esta imagem não tem identificador de cópia.");
        dizer(a, COR_AVISO, "Nenhum identificador de cópia nesta imagem.");
        break;
    }
    resultado_definir(a, buf);
    log_acao(a, "identificar", a->img->meta.nome, st == RASTREIO_OK);
}

static void acao_selar(App *a)
{
    int r = selo_aplicar(a->img, a->c_senha.texto);
    if (r == 0) {
        a->selo_estado = 0;
        a->tem_stats = 0;
        esquecer_comparada(a);
        a->nao_salva = 1;
        a->refazer_tex = 1;
        dizer(a, COR_OK, "Selo aplicado (%s). Falta salvar a imagem.",
              a->c_senha.texto[0] != '\0' ? "HMAC-SHA256 com senha" : "SHA-256");
    } else {
        dizer(a, COR_ERRO, "Não foi possível selar (imagem pequena demais?).");
    }
    log_acao(a, "selar", a->img->meta.nome, r == 0);
}

static void acao_verificar(App *a)
{
    StatusSelo st = selo_verificar(a->img, a->c_senha.texto);
    a->selo_estado = st == SELO_VALIDO ? 0 : st == SELO_ALTERADO ? 1 : st == SELO_SENHA_NECESSARIA ? 3 : 2;
    /* selo_descricao() e para o terminal (sem acentos); a janela usa frases proprias. */
    const char *frase = st == SELO_VALIDO   ? "Selo válido: a imagem é exatamente a que foi selada."
                      : st == SELO_ALTERADO ? "Imagem ALTERADA depois do selo (ou a senha está errada)."
                      : st == SELO_SENHA_NECESSARIA ? "Este selo usa senha: digite-a e verifique de novo."
                      : st == SELO_AUSENTE  ? "Não há selo nesta imagem."
                                            : "Erro de memória ao verificar.";
    dizer(a, st == SELO_VALIDO ? COR_OK : st == SELO_ALTERADO ? COR_ERRO : COR_AVISO, "%s", frase);
    log_acao(a, "verificar_selo", a->img->meta.nome, st == SELO_VALIDO);
}

/* caminho_outra == NULL compara com a imagem como foi aberta. Uma imagem escolhida
 * em "Outra imagem..." fica guardada: o mapa salvo e a visao "Diferenca" passam a
 * usa-la, ate abrir outra imagem, esconder, selar ou clicar "Com a original". */
static void acao_comparar(App *a, const char *caminho_outra)
{
    if (caminho_outra == NULL) {
        esquecer_comparada(a);
    } else {
        Imagem *outra = carregar_bmp(caminho_outra);
        if (outra == NULL) {
            falhou(a, "Não foi possível abrir a imagem para comparar.");
            return;
        }
        esquecer_comparada(a);
        a->comparada = outra;
        snprintf(a->nome_comparada, sizeof a->nome_comparada, "%s", arquivo_nome_base(caminho_outra));
    }
    const Imagem *ref = referencia(a);
    a->refazer_tex = 1;                  /* a visao "Diferenca" depende da referencia */

    int dif_max = 0;
    size_t alterados = imagem_comparar(a->img, ref, &dif_max);
    if (alterados == (size_t)-1) {
        char buf[200];
        snprintf(buf, sizeof buf, "As imagens têm dimensões diferentes (%dx%d e %dx%d): não dá para comparar.",
                 a->img->largura, a->img->altura, ref->largura, ref->altura);
        resultado_definir(a, buf);
        a->tem_stats = 0;
        esquecer_comparada(a);           /* nao serve de referencia para o mapa */
        dizer(a, COR_AVISO, "Dimensões diferentes.");
    } else {
        a->stat_mse = metricas_mse(a->img, ref);
        a->stat_psnr = metricas_psnr(a->stat_mse);
        a->stat_alterados = alterados;
        a->tem_stats = 1;
        char buf[TAM_CAMINHO + 600];
        if (alterados == 0 && caminho_outra == NULL)
            snprintf(buf, sizeof buf, "A imagem não mudou desde que foi aberta: PSNR infinito.\n\n"
                     "\"Com a original\" compara com a imagem do jeito que ela foi aberta. Se você abriu "
                     "um arquivo já modificado, use \"Outra imagem…\" e escolha a foto original.");
        else if (alterados == 0)
            snprintf(buf, sizeof buf, "Comparando com %s: as duas imagens são iguais (PSNR infinito).",
                     a->nome_comparada);
        else
            snprintf(buf, sizeof buf, "Comparando com %s.\n\nMaior diferença em um canal: %d nível(is).\n"
                     "Acima de 50 dB de PSNR a diferença é invisível a olho nu; imagens idênticas têm PSNR infinito.\n\n"
                     "\"Salvar mapa\" e a visão \"Diferença\" mostram os canais que mudaram em relação a essa imagem.",
                     caminho_outra != NULL ? a->nome_comparada : "a imagem como foi aberta", dif_max);
        resultado_definir(a, buf);
        dizer(a, COR_OK, "Comparação concluída.");
    }
    log_acao(a, "comparar", a->img->meta.nome, alterados != (size_t)-1);
}

static void acao_salvar_derivada(App *a, int plano)
{
    arquivo_criar_pasta(PASTA_SAIDA);
    const Imagem *ref = referencia(a);
    Imagem *d = plano ? metricas_plano_de_bits(a->img, 0)
                      : (ref != NULL ? metricas_mapa_diferenca(ref, a->img, 255) : NULL);
    const char *destino = plano ? PASTA_SAIDA "/plano_bit0.bmp" : PASTA_SAIDA "/mapa_diferenca.bmp";
    if (d != NULL && salvar_bmp(d, destino) == 0) {
        char completo[2 * TAM_CAMINHO];
        caminho_completo(destino, completo, sizeof completo);
        if (plano)
            dizer(a, COR_OK, "Salvo em %s", completo);
        else if (imagem_comparar(a->img, ref, NULL) == 0 && a->comparada != NULL)
            dizer(a, COR_AVISO, "Salvo em %s, mas fica todo preto: a imagem é igual a %s.", completo,
                  a->nome_comparada);
        else if (imagem_comparar(a->img, ref, NULL) == 0)
            dizer(a, COR_AVISO, "Salvo em %s, mas fica todo preto: a imagem não mudou desde que foi aberta "
                  "(para comparar com a original, use \"Outra imagem…\").", completo);
        else
            dizer(a, COR_OK, "Mapa (diferença com %s) salvo em %s", a->comparada != NULL ? a->nome_comparada
                                                                     : "a imagem como foi aberta", completo);
    }
    else
        falhou(a, "Não foi possível gerar a imagem.");
    liberar_imagem(d);
}

/* Nome sugerido na janela "Salvar como": <imagem>_ghost.bmp */
static void nome_sugerido(const App *a, char *dest, size_t cap)
{
    snprintf(dest, cap, "resultado.bmp");
    if (a->img == NULL)
        return;
    char base[128];
    snprintf(base, sizeof base, "%s", arquivo_nome_base(a->img->meta.nome));
    char *ponto = strrchr(base, '.');
    if (ponto != NULL)
        *ponto = '\0';
    snprintf(dest, cap, "%s_ghost.bmp", base);
}

static void copiar(char *dest, size_t cap, const char *origem)
{
    snprintf(dest, cap, "%s", origem);
}

/* Tamanho de um arquivo em bytes, ou -1 se nao der para abrir. */
static long medir_arquivo(const char *caminho)
{
    FILE *f = arquivo_abrir(caminho, "rb");
    if (f == NULL)
        return -1;
    long n = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    fclose(f);
    return n;
}

/* O arquivo escolhido cabe na imagem aberta? (sem imagem, ainda nao se sabe) */
static int arquivo_cabe(const App *a)
{
    return a->img == NULL || a->tam_arquivo < 0 ||
           (size_t)a->tam_arquivo <= stego_capacidade_payload(a->img);
}

/* Guarda o arquivo a esconder e diz na barra de status se ele serve. */
static void escolher_para_esconder(App *a, const char *caminho)
{
    copiar(a->arquivo_esconder, sizeof a->arquivo_esconder, caminho);
    a->tam_arquivo = medir_arquivo(caminho);
    a->tipo_conteudo = 1;
    a->modo = MODO_ESCONDER;
    const char *nome = arquivo_nome_base(caminho);
    if (a->tam_arquivo <= 0)
        dizer(a, COR_AVISO, "'%s' está vazio ou não pode ser lido.", nome);
    else if (!arquivo_cabe(a))
        dizer(a, COR_AVISO, "'%s' tem %.1f KB e não cabe: esta imagem aceita %.1f KB.", nome,
              (double)a->tam_arquivo / 1024.0, (double)stego_capacidade_payload(a->img) / 1024.0);
    else
        dizer(a, COR_SUAVE, "'%s' escolhido para ser escondido. Falta clicar em Esconder.", nome);
}

static void executar_acao(App *a)
{
    Acao acao = a->pendente;
    a->pendente = ACAO_NENHUMA;
    erros_marcar(a);

    if ((acao == ACAO_DLG_ABRIR || acao == ACAO_ABRIR_CAMINHO) && a->nao_salva &&
        !tinyfd_messageBox("Ghost Frame", "A imagem atual tem alterações não salvas. Abrir outra e descartá-las?",
                           "yesno", "question", 0))
        return;
    if (acao == ACAO_DLG_ABRIR) {
        char c[TAM_CAMINHO];
        if (escolher_arquivo(a, "Abrir imagem BMP", FILTRO_BMP, c))
            acao_abrir(a, c);
        return;
    }
    if (acao == ACAO_ABRIR_CAMINHO) {
        acao_abrir(a, a->caminho_tmp);
        return;
    }
    if (acao == ACAO_DLG_ARQUIVO) {
        char c[TAM_CAMINHO];
        if (escolher_arquivo(a, "Escolha o arquivo a esconder", FILTRO_TODOS, c))
            escolher_para_esconder(a, c);
        return;
    }
    if (acao == ACAO_DLG_CSV) {
        char c[TAM_CAMINHO];
        if (escolher_arquivo(a, "Lista de destinatários (CSV)", FILTRO_CSV, c))
            copiar(a->arquivo_csv, sizeof a->arquivo_csv, c);
        return;
    }
    if (a->img == NULL) {
        dizer(a, COR_AVISO, "Abra uma imagem BMP primeiro.");
        return;
    }
    switch (acao) {
    case ACAO_DLG_SALVAR: {
        char sugerido[160], c[TAM_CAMINHO];
        nome_sugerido(a, sugerido, sizeof sugerido);
        ResultadoDialogo r = dialogo_salvar_bmp(GetWindowHandle(), "Salvar imagem como",
                                                sugerido, c, sizeof c);
        if (r == DIALOGO_OK)
            acao_salvar(a, c);
        else if (r == DIALOGO_ERRO)
            falhou(a, "Não foi possível salvar a imagem.");
        break;
    }
    case ACAO_DLG_COMPARAR: {
        char c[TAM_CAMINHO];
        if (escolher_arquivo(a, "Comparar com a imagem…", FILTRO_BMP, c))
            acao_comparar(a, c);
        break;
    }
    case ACAO_ESCONDER:           acao_esconder(a);           break;
    case ACAO_EXTRAIR:            acao_extrair(a);            break;
    case ACAO_GERAR:              acao_gerar(a);              break;
    case ACAO_IDENTIFICAR:        acao_identificar(a);        break;
    case ACAO_SELAR:              acao_selar(a);              break;
    case ACAO_VERIFICAR:          acao_verificar(a);          break;
    case ACAO_COMPARAR_ORIGINAL:  acao_comparar(a, NULL);     break;
    case ACAO_SALVAR_MAPA:        acao_salvar_derivada(a, 0); break;
    case ACAO_SALVAR_PLANO:       acao_salvar_derivada(a, 1); break;
    default:                      break;
    }
}

/* Dialogos nativos e acoes rapidas nao precisam do aviso "Processando...". */
static int acao_demorada(Acao acao)
{
    return acao == ACAO_ESCONDER || acao == ACAO_EXTRAIR || acao == ACAO_GERAR ||
           acao == ACAO_IDENTIFICAR || acao == ACAO_SELAR || acao == ACAO_VERIFICAR;
}

/* ---- arrastar e soltar -------------------------------------------------- */

static int termina_com(const char *texto, const char *fim)
{
    size_t a = strlen(texto), b = strlen(fim);
    if (b > a)
        return 0;
    for (size_t i = 0; i < b; i++) {
        char x = texto[a - b + i], y = fim[i];
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (x != y)
            return 0;
    }
    return 1;
}

/* Nome da extensao em maiusculas se o arquivo for uma imagem que o programa
 * NAO abre (JPG, PNG...); NULL caso contrario. */
static const char *outro_formato_de_imagem(const char *caminho)
{
    static const char *const ext[][2] = {
        { ".jpg", "JPG" }, { ".jpeg", "JPG" }, { ".png", "PNG" }, { ".gif", "GIF" },
        { ".webp", "WEBP" }, { ".tif", "TIFF" }, { ".tiff", "TIFF" }, { ".heic", "HEIC" } };
    for (size_t i = 0; i < sizeof ext / sizeof *ext; i++)
        if (termina_com(caminho, ext[i][0]))
            return ext[i][1];
    return NULL;
}

/* O que fazer com um arquivo arrastado para a janela:
 *   .bmp  abre            .csv  vira a lista de destinatarios
 *   outro vira o arquivo a esconder; MAS uma foto JPG/PNG solta fora da aba
 *   "Arquivo" quase sempre e alguem querendo ABRI-LA, entao explicamos em vez
 *   de fingir que deu certo. */
static void tratar_arquivo_solto(App *a)
{
    if (!IsFileDropped())
        return;
    FilePathList lista = LoadDroppedFiles();
    if (lista.count > 0) {
        const char *caminho = lista.paths[0];
        const char *nome = arquivo_nome_base(caminho);
        const char *formato = outro_formato_de_imagem(caminho);
        int escondendo_arquivo = a->modo == MODO_ESCONDER && a->tipo_conteudo == 1;

        if (!arquivo_existe(caminho)) {
            dizer(a, COR_AVISO, "'%s' não é um arquivo que eu consiga abrir (pastas não valem).", nome);
        } else if (termina_com(caminho, ".bmp")) {
            copiar(a->caminho_tmp, sizeof a->caminho_tmp, caminho);
            a->pendente = ACAO_ABRIR_CAMINHO;
        } else if (termina_com(caminho, ".csv")) {
            copiar(a->arquivo_csv, sizeof a->arquivo_csv, caminho);
            a->modo = MODO_RASTREAR;
            resultado_definir(a, "");
            dizer(a, COR_OK, "CSV de destinatários: %s", nome);
        } else if (formato != NULL && !escondendo_arquivo) {
            char texto[900];
            snprintf(texto, sizeof texto,
                     "Não abri '%.200s': ele é uma imagem %s, e o programa só trabalha com BMP de 24 bits.\n\n"
                     "Para convertê-la: abra no Paint, Arquivo, Salvar como, Imagem BMP (24 bits).\n\n"
                     "Se a ideia era ESCONDER essa foto dentro de outra imagem, vá em Esconder, aba "
                     "Arquivo, e arraste-a de novo.", nome, formato);
            a->modo = MODO_ESCONDER;
            resultado_definir(a, texto);
            dizer(a, COR_AVISO, "'%s' não foi aberta: só abro imagens BMP de 24 bits.", nome);
        } else {
            resultado_definir(a, "");
            escolher_para_esconder(a, caminho);
        }
    }
    UnloadDroppedFiles(lista);
}

/* ---- desenho ------------------------------------------------------------
 * O layout e recalculado a cada quadro a partir da area logica ui_L() x ui_A(),
 * que acompanha o tamanho da janela:
 *
 *   +---------+---------------- barra superior (64) -----------------+
 *   | menu    |  visor da imagem (estica)      | painel da ferramenta |
 *   | lateral |                                | (cartao branco)      |
 *   | (logo)  +---------------- barra de status (36) ----------------+
 *   +---------+ */

#define BARRA_TOPO   64
#define BARRA_STATUS 36
#define MARGEM       20

typedef struct {
    float L, A;               /* area logica inteira */
    float lado_w;             /* largura do menu lateral */
    float vx, vw;             /* visor: x e largura */
    float cx, cw;             /* cartao do painel: x e largura */
    float px, pw;             /* conteudo do painel: x e largura */
    float y0, y1;             /* faixa vertical util (entre as barras) */
    float topo, base;         /* conteudo do painel: de onde ate onde */
} Layout;

static Layout lay;

static float limitar_f(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static void calcular_layout(void)
{
    lay.L = ui_L();
    lay.A = ui_A();
    lay.lado_w = lay.L < 1100 ? 196 : 224;
    lay.pw = limitar_f(lay.L * 0.30f, 320, 440);
    lay.cw = lay.pw + 2 * MARGEM;
    lay.cx = lay.L - MARGEM - lay.cw;
    lay.px = lay.cx + MARGEM;
    lay.vx = lay.lado_w + MARGEM;
    lay.vw = lay.cx - MARGEM - lay.vx;
    lay.y0 = BARRA_TOPO + 14;
    lay.y1 = lay.A - BARRA_STATUS - 14;
    lay.topo = lay.y0 + 18;
    lay.base = lay.y1 - 18;
}

/* Largura de cada botao quando dois ficam lado a lado no painel. */
#define MEIO_W ((lay.pw - 12) / 2)

/* Texto cortado na largura dada (nomes de arquivo longos). */
static void texto_cortado(float x, float y, const char *t, float largura, int tam, Color cor, int estilo)
{
    ui_recorte_iniciar(x, y - 2, largura, (float)tam * 1.5f + 4);
    ui_texto(x, y, t, tam, cor, estilo);
    ui_recorte_terminar();
}

/* Linha tracejada (moldura do "solte aqui"). */
static void tracejado(float x1, float y1, float x2, float y2, Color cor)
{
    float dx = x2 - x1, dy = y2 - y1;
    float comp = dx * dx + dy * dy > 0 ? sqrtf(dx * dx + dy * dy) : 1;
    for (float s = 0; s < comp; s += 12) {
        float e = s + 6 < comp ? s + 6 : comp;
        DrawLineEx((Vector2){ x1 + dx * s / comp, y1 + dy * s / comp },
                   (Vector2){ x1 + dx * e / comp, y1 + dy * e / comp }, 1.5f, cor);
    }
}

static void visor_vazio(App *a, Rectangle area)
{
    Color linha = COR_BORDA2;
    Rectangle z = { area.x + 14, area.y + 14, area.width - 28, area.height - 28 };
    tracejado(z.x, z.y, z.x + z.width, z.y, linha);
    tracejado(z.x, z.y + z.height, z.x + z.width, z.y + z.height, linha);
    tracejado(z.x, z.y, z.x, z.y + z.height, linha);
    tracejado(z.x + z.width, z.y, z.x + z.width, z.y + z.height, linha);

    float cx = area.x + area.width / 2, cy = area.y + area.height / 2;
    if (area.height >= 300) {                              /* emblema, se houver espaco */
        marca_icone((Rectangle){ cx - 48, cy - 134, 96, 96 }, 1.0f);
        cy += 50;
    }
    const char *t1 = "Nenhuma imagem aberta";
    const char *t2 = "Arraste um arquivo .bmp para cá, ou";
    ui_texto(cx - ui_largura(t1, 22, EST_TITULO) / 2, cy - 74, t1, 22, COR_TEXTO, EST_TITULO);
    ui_texto(cx - ui_largura(t2, 16, 0) / 2, cy - 36, t2, 16, COR_SUAVE, 0);
    if (ui_botao((Rectangle){ cx - 100, cy - 2, 200, 44 }, "Abrir imagem…", BTN_PRIMARIO))
        a->pendente = ACAO_DLG_ABRIR;
}

static const char *explicacao_visao(Visao v)
{
    return v == VISAO_NORMAL ? "A imagem como está agora."
         : v == VISAO_BIT0   ? "Cada canal vira preto (bit 0 = 0) ou branco (bit 0 = 1). É ali que os dados moram: onde há conteúdo escondido, aparece ruído."
                             : "Só os pixels que mudaram desde que a imagem foi aberta, realçados. Mostra onde os bits foram parar.";
}

static const char *const COMO_USAR = "1. Abra uma imagem BMP de 24 bits.\n"
                                     "2. Escolha uma ferramenta no menu à esquerda.\n"
                                     "3. Salve o resultado em \"Salvar como…\".";

static void desenhar_visor(App *a)
{
    /* Altura que a legenda vai ocupar embaixo da imagem; o visor fica com o resto. */
    float legenda = a->img == NULL ? 30 + ui_altura_texto(COMO_USAR, 15, lay.vw)
                                   : ui_altura_texto(explicacao_visao(a->visao), 15, lay.vw);
    float altura = lay.y1 - lay.y0 - 66 - legenda;
    if (altura < 200)
        altura = 200;
    Rectangle mesa = { lay.vx, lay.y0, lay.vw, altura };
    ui_caixa(mesa, 12, COR_MESA, BLANK);

    if (!a->tem_tex) {
        visor_vazio(a, mesa);
    } else {
        /* a imagem ocupa o maior tamanho que cabe, sem distorcer */
        Rectangle caixa = { mesa.x + 16, mesa.y + 16, mesa.width - 32, mesa.height - 32 };
        float e = fminf(caixa.width / (float)a->tex.width, caixa.height / (float)a->tex.height);
        float w = (float)a->tex.width * e, h = (float)a->tex.height * e;
        Rectangle destino = { caixa.x + (caixa.width - w) / 2, caixa.y + (caixa.height - h) / 2, w, h };
        DrawRectangleRec((Rectangle){ destino.x + 2, destino.y + 3, w, h }, Fade(BLACK, 0.10f));  /* sombra */
        DrawTexturePro(a->tex, (Rectangle){ 0, 0, (float)a->tex.width, (float)a->tex.height }, destino,
                       (Vector2){ 0, 0 }, 0, WHITE);
    }

    static const char *nomes[3] = { "Normal", "Raio-X do bit 0", "Diferença" };
    int sel = (int)a->visao;
    float sw = fminf(lay.vw, 480);
    if (ui_segmento((Rectangle){ lay.vx, mesa.y + mesa.height + 12, sw, 40 }, nomes, 3, &sel) && a->img != NULL) {
        a->visao = (Visao)sel;
        a->refazer_tex = 1;
    }

    /* legenda da imagem */
    float y = mesa.y + mesa.height + 66;
    if (a->img == NULL) {
        ui_texto(lay.vx, y, "Como usar", 16, COR_TEXTO, EST_NEGRITO);
        float rol = 0;
        ui_texto_quebrado((Rectangle){ lay.vx, y + 28, lay.vw, ui_altura_texto(COMO_USAR, 15, lay.vw) },
                          COMO_USAR, 15, &rol, COR_SUAVE);
        return;
    }
    const char *explicacao = explicacao_visao(a->visao);
    float rol = 0;
    ui_texto_quebrado((Rectangle){ lay.vx, y, lay.vw, ui_altura_texto(explicacao, 15, lay.vw) },
                      explicacao, 15, &rol, COR_SUAVE);
}

/* "detalhe" (pode ser NULL) aparece numa segunda linha, ao lado do botao. */
static float campo_arquivo(float y, const char *rotulo_botao, const char *caminho, const char *vazio,
                           const char *detalhe, Color cor_detalhe, Acao acao, App *a)
{
    if (ui_botao((Rectangle){ lay.px, y, 130, 40 }, rotulo_botao, BTN_SECUNDARIO))
        a->pendente = acao;
    float x = lay.px + 142, w = lay.pw - 142;
    if (caminho[0] != '\0') {
        texto_cortado(x, y + (detalhe != NULL ? 0 : 10), arquivo_nome_base(caminho), w, 16, COR_TEXTO, EST_NORMAL);
        if (detalhe != NULL)
            texto_cortado(x, y + 22, detalhe, w, 14, cor_detalhe, EST_NORMAL);
    } else
        ui_texto(x, y + 10, vazio, 16, COR_SUAVE, 0);
    return y + 40;
}

static float bloco_senha(App *a, float y)
{
    ui_etiqueta(lay.px, y, "Senha (opcional)");
    ui_campo(10, (Rectangle){ lay.px, y + 22, lay.pw - 90, 40 }, &a->c_senha, "sem senha, fica legível");
    if (ui_botao((Rectangle){ lay.px + lay.pw - 82, y + 22, 82, 40 }, a->c_senha.mascarar ? "Mostrar" : "Ocultar", BTN_SECUNDARIO))
        a->c_senha.mascarar = !a->c_senha.mascarar;
    return y + 74;
}

static void cartao_resultado(App *a, float y)
{
    ui_etiqueta(lay.px, y, "Resultado");
    float h = lay.base - (y + 22);
    if (h < 70)
        h = 70;
    Rectangle r = { lay.px, y + 22, lay.pw, h };
    ui_caixa(r, 8, COR_CAIXA, COR_BORDA);
    if (a->resultado[0] == '\0')
        ui_texto(r.x + 14, r.y + 12, "O resultado das ações aparece aqui.", 15, COR_APAGADO, 0);
    else
        ui_texto_quebrado((Rectangle){ r.x + 14, r.y + 12, r.width - 34, r.height - 24 }, a->resultado, 15, &a->rolagem, COR_TEXTO);
}

/* Cabeca do painel: titulo e uma frase explicando. Devolve onde o conteudo comeca. */
static float titulo_painel(const char *titulo, const char *subtitulo)
{
    ui_texto(lay.px, lay.topo, titulo, 22, COR_TEXTO, EST_TITULO);
    ui_caixa((Rectangle){ lay.px, lay.topo + 32, 34, 4 }, 2, COR_CIANO, BLANK);
    float rol = 0;
    float h = ui_altura_texto(subtitulo, 15, lay.pw);
    ui_texto_quebrado((Rectangle){ lay.px, lay.topo + 42, lay.pw, h }, subtitulo, 15, &rol, COR_SUAVE);
    return lay.topo + 42 + h + 8;
}

static int estilo_se(int condicao, int estilo)
{
    return condicao ? estilo : BTN_DESATIVADO;
}

/* Dois botoes lado a lado; devolve 1 ou 2 conforme o clicado (0 = nenhum). */
static int dupla_botoes(float y, const char *b1, int e1, const char *b2, int e2)
{
    int r = 0;
    if (ui_botao((Rectangle){ lay.px, y, MEIO_W, 42 }, b1, e1))
        r = 1;
    if (ui_botao((Rectangle){ lay.px + lay.pw - MEIO_W, y, MEIO_W, 42 }, b2, e2))
        r = 2;
    return r;
}

static void modo_esconder(App *a)
{
    float y = titulo_painel("Esconder e extrair", "Guarda um texto ou um arquivo dentro dos pixels da imagem.");
    static const char *tipos[2] = { "Texto", "Arquivo" };
    ui_segmento((Rectangle){ lay.px, y, lay.pw, 38 }, tipos, 2, &a->tipo_conteudo);
    y += 50;

    if (!a->tipo_conteudo) {
        int cheio = strlen(a->c_mensagem.texto) >= UI_TAM_CAMPO - 4;
        ui_etiqueta(lay.px, y, cheio ? "Mensagem (limite atingido: para textos maiores, use Arquivo)" : "Mensagem");
        ui_campo(12, (Rectangle){ lay.px, y + 22, lay.pw, 40 }, &a->c_mensagem, "digite o texto secreto");
        y += 74;
    } else {
        ui_etiqueta(lay.px, y, "Arquivo (ou arraste para a janela)");
        char detalhe[64] = "";
        int cabe = arquivo_cabe(a);
        if (a->tam_arquivo >= 0)
            snprintf(detalhe, sizeof detalhe, cabe ? "%.1f KB" : "%.1f KB: não cabe nesta imagem",
                     (double)a->tam_arquivo / 1024.0);
        y = campo_arquivo(y + 22, "Escolher…", a->arquivo_esconder, "nenhum arquivo", detalhe,
                          cabe ? COR_SUAVE : COR_ERRO, ACAO_DLG_ARQUIVO, a) + 12;
    }
    y = bloco_senha(a, y);
    ui_chave((Rectangle){ lay.px, y, lay.pw, 44 }, "Espalhar os bits pela imagem", "exige senha; dificulta achar os dados", &a->espalhar);
    y += 54;
    int b = dupla_botoes(y, "Esconder", estilo_se(a->img != NULL, BTN_PRIMARIO),
                         "Extrair", estilo_se(a->img != NULL, BTN_SECUNDARIO));
    if (b == 1)
        a->pendente = ACAO_ESCONDER;
    else if (b == 2)
        a->pendente = ACAO_EXTRAIR;
    cartao_resultado(a, y + 56);
}

static void modo_rastrear(App *a)
{
    float y = titulo_painel("Rastrear vazamentos", "Gera uma cópia por pessoa, cada uma com um código invisível.");
    ui_etiqueta(lay.px, y, "Destinatários (CSV: nome;email)");
    y = campo_arquivo(y + 22, "Escolher…", a->arquivo_csv, "nenhum arquivo", NULL, COR_SUAVE,
                      ACAO_DLG_CSV, a) + 12;
    y = bloco_senha(a, y);
    ui_chave((Rectangle){ lay.px, y, lay.pw, 44 }, "Espalhar os bits pela imagem", "exige senha", &a->espalhar);
    y += 54;
    int b = dupla_botoes(y, "Gerar cópias", estilo_se(a->img != NULL, BTN_PRIMARIO),
                         "Identificar esta", estilo_se(a->img != NULL, BTN_SECUNDARIO));
    if (b == 1)
        a->pendente = ACAO_GERAR;
    else if (b == 2)
        a->pendente = ACAO_IDENTIFICAR;
    cartao_resultado(a, y + 56);
}

/* Icone redondo do resultado do selo: um "v", um "x" ou um "!" desenhados com linhas. */
static void icone_selo(float cx, float cy, int estado, Color cor)
{
    DrawCircleV((Vector2){ cx, cy }, 22, (Color){ cor.r, cor.g, cor.b, 36 });
    if (estado == 0) {
        DrawLineEx((Vector2){ cx - 9, cy + 1 }, (Vector2){ cx - 3, cy + 7 }, 3.2f, cor);
        DrawLineEx((Vector2){ cx - 3, cy + 7 }, (Vector2){ cx + 9, cy - 6 }, 3.2f, cor);
    } else if (estado == 1) {
        DrawLineEx((Vector2){ cx - 7, cy - 7 }, (Vector2){ cx + 7, cy + 7 }, 3.2f, cor);
        DrawLineEx((Vector2){ cx + 7, cy - 7 }, (Vector2){ cx - 7, cy + 7 }, 3.2f, cor);
    } else {
        DrawLineEx((Vector2){ cx, cy - 9 }, (Vector2){ cx, cy + 3 }, 3.2f, cor);
        DrawCircleV((Vector2){ cx, cy + 9 }, 2.2f, cor);
    }
}

static void modo_selar(App *a)
{
    float y = titulo_painel("Selo de integridade", "Prova que a imagem não mudou nem um bit desde que foi selada.");
    y = bloco_senha(a, y);
    int ok = a->img != NULL;
    int b = dupla_botoes(y, "Selar", estilo_se(ok, BTN_PRIMARIO), "Verificar", estilo_se(ok, BTN_SECUNDARIO));
    if (b == 1)
        a->pendente = ACAO_SELAR;
    else if (b == 2)
        a->pendente = ACAO_VERIFICAR;
    y += 58;

    const char *titulo = "Ainda não verificada";
    const char *sub = "Selar grava na imagem uma impressão digital dela.";
    Color cor = COR_SUAVE;
    if (a->selo_estado == 0)      { titulo = "Imagem íntegra";  cor = COR_OK;    sub = "Idêntica à imagem que foi selada."; }
    else if (a->selo_estado == 1) { titulo = "Imagem alterada"; cor = COR_ERRO;  sub = "Mudou depois do selo, ou a senha está errada."; }
    else if (a->selo_estado == 2) { titulo = "Sem selo";        cor = COR_AVISO; sub = "Esta imagem não tem selo."; }
    else if (a->selo_estado == 3) { titulo = "Precisa da senha"; cor = COR_AVISO; sub = "Este selo usa senha: digite-a acima."; }

    float tx = lay.px + 76, tw = lay.pw - 76 - 16;
    float hs = ui_altura_texto(sub, 15, tw);
    float h = fmaxf(96, 46 + hs + 14);
    Rectangle card = { lay.px, y, lay.pw, h };
    ui_caixa(card, 10, a->selo_estado < 0 ? COR_CAIXA : (Color){ cor.r, cor.g, cor.b, 18 },
             a->selo_estado < 0 ? COR_BORDA : (Color){ cor.r, cor.g, cor.b, 90 });
    icone_selo(lay.px + 40, y + h / 2, a->selo_estado < 0 ? 3 : (a->selo_estado == 0 ? 0 : a->selo_estado == 1 ? 1 : 2), cor);
    ui_texto(tx, y + 16, titulo, 19, a->selo_estado < 0 ? COR_TEXTO : cor, EST_NEGRITO);
    float rol0 = 0;
    ui_texto_quebrado((Rectangle){ tx, y + 46, tw, hs }, sub, 15, &rol0, COR_TEXTO);
    y += h + 24;

    ui_etiqueta(lay.px, y, "Como funciona");
    float hc = lay.base - (y + 26);
    if (hc > 30)
        ui_texto_quebrado((Rectangle){ lay.px, y + 26, lay.pw - 10, hc },
            "O selo é o SHA-256 (ou HMAC-SHA256, se houver senha) de todos os pixels, gravado nos próprios bits da imagem. "
            "Mudar qualquer pixel, nem que seja 1 bit, invalida o selo.\n\n"
            "Sem senha, qualquer um verifica. Com senha, só quem a tem consegue refazer um selo válido.\n\n"
            "BMP e PNG preservam o selo; JPEG, print ou redimensionar o destroem.",
            15, &a->rolagem, COR_SUAVE);
}

/* Uma linha da tabela da aba Analisar. */
static void linha_dado(float y, const char *rotulo, const char *explica, const char *valor, Color cor)
{
    ui_texto(lay.px, y + 8, rotulo, 16, COR_TEXTO, EST_NEGRITO);
    ui_texto(lay.px, y + 31, explica, 14, COR_SUAVE, 0);
    ui_texto(lay.px + lay.pw - ui_largura(valor, 22, EST_NEGRITO), y + 14, valor, 22, cor, EST_NEGRITO);
    ui_regua(lay.px, y + 60, lay.px + lay.pw, y + 60);
}

static void modo_analisar(App *a)
{
    float y = titulo_painel("Analisar", "Mede quanto a imagem mudou em relação à original ou a outra imagem.");
    int ok = a->img != NULL;
    int b = dupla_botoes(y, "Com a original", estilo_se(ok, BTN_PRIMARIO), "Outra imagem…", estilo_se(ok, BTN_SECUNDARIO));
    if (b == 1)
        a->pendente = ACAO_COMPARAR_ORIGINAL;
    else if (b == 2)
        a->pendente = ACAO_DLG_COMPARAR;
    y += 54;

    char v1[48] = "—", v2[48] = "—", v3[48] = "—";
    Color c1 = COR_SUAVE;
    if (a->tem_stats) {
        if (a->stat_psnr < 0)
            snprintf(v1, sizeof v1, "infinito");
        else
            snprintf(v1, sizeof v1, "%.1f dB", a->stat_psnr);
        c1 = (a->stat_psnr < 0 || a->stat_psnr >= 50) ? COR_OK : COR_AVISO;
        snprintf(v2, sizeof v2, "%.5f", a->stat_mse);
        snprintf(v3, sizeof v3, "%zu", a->stat_alterados);
    }
    linha_dado(y, "PSNR", "acima de 50 dB é invisível", v1, c1);
    linha_dado(y + 62, "MSE", "erro quadrático médio", v2, a->tem_stats ? COR_TEXTO : COR_SUAVE);
    linha_dado(y + 124, "Canais alterados", "quantos valores mudaram", v3, a->tem_stats ? COR_TEXTO : COR_SUAVE);
    y += 196;

    b = dupla_botoes(y, "Salvar mapa", estilo_se(ok, BTN_SECUNDARIO), "Salvar plano bit 0", estilo_se(ok, BTN_SECUNDARIO));
    if (b == 1)
        a->pendente = ACAO_SALVAR_MAPA;
    else if (b == 2)
        a->pendente = ACAO_SALVAR_PLANO;
    cartao_resultado(a, y + 56);
}

static void modo_historico(App *a)
{
    float y = titulo_painel("Histórico", "As últimas operações. Também ficam gravadas em saida/historico.log.");
    ui_etiqueta(lay.px, y, "Hora");
    ui_etiqueta(lay.px + 86, y, "Operação");
    ui_etiqueta(lay.px + lay.pw - 52, y, "Status");
    ui_regua(lay.px, y + 26, lay.px + lay.pw, y + 26);
    if (a->log.qtd == 0)
        ui_texto(lay.px, y + 40, "Nenhuma operação ainda.", 15, COR_SUAVE, 0);
    int linhas = (int)((lay.base - (y + 34)) / 32);
    if (linhas < 1)
        linhas = 1;
    int mostrar = a->log.qtd < linhas ? a->log.qtd : linhas;
    for (int k = 0; k < mostrar; k++) {
        const RegistroLog *rg = &a->log.itens[a->log.qtd - 1 - k];   /* mais recente em cima */
        float ly = y + 36 + (float)k * 32;
        ui_texto(lay.px, ly, rg->data_hora + 11, 15, COR_SUAVE, EST_NORMAL);
        texto_cortado(lay.px + 86, ly, rg->operacao, lay.pw - 86 - 60, 15, COR_TEXTO, EST_NORMAL);
        ui_texto(lay.px + lay.pw - 52, ly, rg->sucesso ? "ok" : "erro", 15, rg->sucesso ? COR_OK : COR_ERRO, EST_NEGRITO);
        ui_regua(lay.px, ly + 26, lay.px + lay.pw, ly + 26);
    }
}

/* Para as perguntas da banca: o que o programa NAO faz, dito com honestidade. */
static void modo_limites(App *a)
{
    float y = titulo_painel("Limites", "O que esta técnica não resolve.");
    ui_texto_quebrado((Rectangle){ lay.px, y, lay.pw - 10, lay.base - y },
        "Só BMP de 24 bits sem compressão. Os dados ficam nos bits; qualquer formato com perdas os destrói.\n\n"
        "JPEG, print de tela, redimensionar ou recortar apagam a mensagem, o código de rastreio e o selo. PNG preserva.\n\n"
        "LSB esconde a existência, mas não resiste a análise estatística. Espalhar os bits com senha dificulta; quem protege o conteúdo é a cifra (ChaCha20 + PBKDF2).\n\n"
        "Uma coisa por imagem: mensagem, código de rastreio e selo usam o mesmo começo da imagem. Selar uma imagem que tinha mensagem apaga a mensagem.\n\n"
        "Duas pessoas que comparam as cópias veem quais pixels diferem e podem apagar o código.\n\n"
        "Sem senha, o conteúdo pode ser lido por quem conhece o formato.\n\n"
        "Com senha, a janela fica parada por cerca de 0,3 s enquanto a chave é calculada.",
        15, &a->rolagem, COR_TEXTO);
}

/* Menu lateral azul-marinho: o logo em cima, as ferramentas no meio e as dicas embaixo. */
static void desenhar_menu(App *a)
{
    DrawRectangle(0, 0, (int)lay.lado_w, (int)lay.A + 1, COR_MARINHO);

    ui_caixa((Rectangle){ 14, 12, 50, 50 }, 10, COR_SUPERF, BLANK);
    marca_icone((Rectangle){ 17, 15, 44, 44 }, 1.0f);
    ui_texto(74, 20, "Ghost", 21, COR_CINZA_AZUL, EST_TITULO);
    ui_texto(74 + ui_largura("Ghost", 21, EST_TITULO), 20, "Frame", 21, WHITE, EST_TITULO);
    ui_texto(75, 47, "imagens BMP", 12, Fade(COR_CINZA_AZUL, 0.75f), 0);

    static const char *titulos[MODO_QTD] = { "Esconder", "Rastrear", "Selar", "Analisar", "Histórico", "Limites" };
    static const Icone icones[MODO_QTD] = { ICONE_CADEADO, ICONE_ALVO, ICONE_ESCUDO,
                                            ICONE_BARRAS, ICONE_RELOGIO, ICONE_INFO };
    float y0 = 92;
    for (int i = 0; i < MODO_QTD; i++)
        if (ui_item_menu((Rectangle){ 10, y0 + (float)i * 48, lay.lado_w - 20, 42 }, titulos[i], icones[i],
                         a->modo == (Modo)i) && a->modo != (Modo)i) {
            a->modo = (Modo)i;
            resultado_definir(a, "");
        }

    const char *dicas = "Arraste um arquivo .bmp para a janela para abri-lo.\n"
                        "Ctrl+O abre e Ctrl+S salva.\n"
                        "Ctrl + e Ctrl − mudam o tamanho do texto.";
    float hd = ui_altura_texto(dicas, 13, lay.lado_w - 36);
    float yd = lay.A - 16 - hd;
    if (yd > y0 + MODO_QTD * 48 + 16) {
        float rol = 0;
        ui_texto_quebrado((Rectangle){ 20, yd, lay.lado_w - 36, hd }, dicas, 13, &rol, COR_CINZA_AZUL);
    }
}

/* Barra superior: qual imagem esta aberta e os dois botoes de arquivo. */
static void desenhar_topo(App *a)
{
    float x0 = lay.lado_w;
    DrawRectangle((int)x0, 0, (int)(lay.L - x0) + 1, BARRA_TOPO, COR_SUPERF);
    ui_regua(x0, BARRA_TOPO, lay.L, BARRA_TOPO);

    float botoes = lay.L - MARGEM - 150 - 10 - 140;
    float x = x0 + MARGEM, largura = botoes - x - 16;
    if (a->img == NULL) {
        ui_texto(x, 20, "Nenhuma imagem aberta", 17, COR_SUAVE, 0);
    } else {
        texto_cortado(x, 8, arquivo_nome_base(a->img->meta.nome), largura, 17, COR_TEXTO, EST_NEGRITO);
        char ficha[64];
        float fx = x;
        ui_recorte_iniciar(x, 30, largura, 30);
        snprintf(ficha, sizeof ficha, "%d × %d pixels", a->img->largura, a->img->altura);
        fx += ui_ficha(fx, 33, ficha, COR_SUAVE) + 8;
        snprintf(ficha, sizeof ficha, "cabem %.1f KB", (double)stego_capacidade_payload(a->img) / 1024.0);
        fx += ui_ficha(fx, 33, ficha, COR_ACO) + 8;
        if (a->nao_salva)
            ui_ficha(fx, 33, "alterações não salvas", COR_AVISO);
        ui_recorte_terminar();
    }

    if (ui_botao((Rectangle){ lay.L - MARGEM - 150, 13, 150, 38 }, "Abrir imagem…", BTN_SECUNDARIO))
        a->pendente = ACAO_DLG_ABRIR;
    if (ui_botao((Rectangle){ botoes, 13, 140, 38 }, "Salvar como…",
                 a->img == NULL ? BTN_DESATIVADO : (a->nao_salva ? BTN_PRIMARIO : BTN_SECUNDARIO)))
        a->pendente = ACAO_DLG_SALVAR;
}

static void desenhar(App *a)
{
    calcular_layout();
    ClearBackground(COR_FUNDO);

    desenhar_topo(a);
    desenhar_menu(a);

    /* Visor e painel */
    desenhar_visor(a);
    ui_cartao((Rectangle){ lay.cx, lay.y0, lay.cw, lay.y1 - lay.y0 });
    switch (a->modo) {
    case MODO_ESCONDER:  modo_esconder(a);  break;
    case MODO_RASTREAR:  modo_rastrear(a);  break;
    case MODO_SELAR:     modo_selar(a);     break;
    case MODO_ANALISAR:  modo_analisar(a);  break;
    case MODO_HISTORICO: modo_historico(a); break;
    default:             modo_limites(a);   break;
    }

    /* Barra de status */
    float ys = lay.A - BARRA_STATUS, x0 = lay.lado_w;
    DrawRectangle((int)x0, (int)ys, (int)(lay.L - x0) + 1, BARRA_STATUS + 2, COR_SUPERF);
    ui_regua(x0, ys, lay.L, ys);
    DrawCircleV((Vector2){ x0 + 24, ys + BARRA_STATUS / 2.0f }, 5, a->cor_status);
    texto_cortado(x0 + 40, ys + 8, a->status, lay.L - x0 - 56, 15, a->cor_status, EST_NORMAL);

    if (a->pendente != ACAO_NENHUMA && acao_demorada(a->pendente)) {
        DrawRectangle(0, 0, (int)lay.L + 1, (int)lay.A + 1, Fade(COR_MARINHO, 0.55f));
        const char *t = "Processando…";
        const char *t2 = "com senha, a chave leva um instante para ser calculada";
        float w = ui_largura(t2, 15, 0) + 60;
        Rectangle c = { (lay.L - w) / 2, lay.A / 2 - 90, w, 180 };
        ui_caixa(c, 14, COR_SUPERF, BLANK);
        marca_icone((Rectangle){ lay.L / 2 - 32, c.y + 18, 64, 64 }, 1.0f);
        ui_texto((lay.L - ui_largura(t, 24, EST_TITULO)) / 2, c.y + 94, t, 24, COR_TEXTO, EST_TITULO);
        ui_texto((lay.L - ui_largura(t2, 15, 0)) / 2, c.y + 138, t2, 15, COR_SUAVE, 0);
    }
}

/* ---- tela de abertura (splash) ------------------------------------------ */

#define SPLASH_SEGUNDOS 2.2

/* Mostra o logo completo por um instante. Clique, tecla ou arquivo solto pulam. */
static void desenhar_splash(App *a)
{
    double t = GetTime() - a->splash_inicio;
    float surge = (float)(t / 0.35), some = (float)((SPLASH_SEGUNDOS - t) / 0.35);
    float alfa = limitar_f(surge < some ? surge : some, 0, 1);
    float L = ui_L(), A = ui_A();

    ClearBackground(COR_SUPERF);
    float largura = limitar_f(fminf(L * 0.46f, A * 0.95f), 300, 620);
    marca_completa(L / 2, A / 2 - 24, largura, alfa);
    float by = A / 2 - 24 + largura * 963.0f / 1588.0f / 2 + 36;
    ui_caixa((Rectangle){ L / 2 - 90, by, 180, 5 }, 2.5f, Fade(COR_SUPERF2, alfa), BLANK);
    ui_caixa((Rectangle){ L / 2 - 90, by, 180 * limitar_f((float)(t / SPLASH_SEGUNDOS), 0.03f, 1), 5 },
             2.5f, Fade(COR_DESTAQUE, alfa), BLANK);

    if (t >= SPLASH_SEGUNDOS || GetKeyPressed() != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsFileDropped()) {
        a->splash_inicio = -1;
        while (GetCharPressed() > 0) {
            /* a tecla que pulou a abertura nao vai para um campo de texto */
        }
    }
}

/* Ctrl+O abre uma imagem; Ctrl+S salva. */
static void atalhos(App *a)
{
    int ctrl = (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) &&
               !IsKeyDown(KEY_RIGHT_ALT);              /* AltGr nao e Ctrl */
    if (ctrl && IsKeyPressed(KEY_O))
        a->pendente = ACAO_DLG_ABRIR;
    if (ctrl && IsKeyPressed(KEY_S) && a->img != NULL)
        a->pendente = ACAO_DLG_SALVAR;
}

int gui_executar(const char *imagem_inicial)
{
    static App a;                         /* static: zerado, e grande demais para a pilha */
    memset(&a, 0, sizeof a);
    a.selo_estado = -1;
    a.cor_status = COR_SUAVE;
    a.c_senha.mascarar = 1;
    erros_iniciar(&a);
    registro_iniciar(&a.log, ARQ_HISTORICO);
    dizer(&a, COR_SUAVE, "Abra uma imagem BMP para começar.");
    if (FileExists("exemplos/destinatarios.csv"))
        copiar(a.arquivo_csv, sizeof a.arquivo_csv, "exemplos/destinatarios.csv");

#ifdef _WIN32
    tinyfd_winUtf8 = 1;                   /* janelas de arquivo do Windows devolvem UTF-8 */
#endif
    SetTraceLogLevel(LOG_WARNING);
    ui_janela_abrir("Ghost Frame");
    SetExitKey(KEY_NULL);                 /* ESC nao fecha a janela */
    SetTargetFPS(60);
    ui_fontes_carregar();
    marca_carregar();

    if (imagem_inicial != NULL) {
        erros_marcar(&a);
        acao_abrir(&a, imagem_inicial);
    }

    a.splash_inicio = GetTime();
    for (;;) {
        if (WindowShouldClose() &&
            (!a.nao_salva ||
             tinyfd_messageBox("Ghost Frame", "A imagem tem alterações não salvas. Sair e perdê-las?",
                               "yesno", "question", 0)))
            break;
        if (a.splash_inicio >= 0) {          /* tela de abertura: so o logo */
            BeginDrawing();
            ui_escala_comecar();
            desenhar_splash(&a);
            ui_escala_terminar();
            EndDrawing();
            continue;
        }
        tratar_arquivo_solto(&a);
        if (a.refazer_tex)
            textura_atualizar(&a);

        atalhos(&a);
        BeginDrawing();
        ui_escala_comecar();
        ui_inicio_quadro();
        desenhar(&a);
        ui_fim_quadro();
        ui_escala_terminar();
        EndDrawing();

        if (a.pendente != ACAO_NENHUMA) {
            if (!acao_demorada(a.pendente) || a.pendente_mostrado) {
                executar_acao(&a);
                a.pendente_mostrado = 0;
            } else {
                a.pendente_mostrado = 1;  /* este quadro ja mostrou "Processando..." */
            }
        }
    }

    if (a.tem_tex)
        UnloadTexture(a.tex);
    marca_descarregar();
    ui_fontes_descarregar();
    CloseWindow();
    liberar_imagem(a.img);
    liberar_imagem(a.base);
    liberar_imagem(a.comparada);
    registro_liberar(&a.log);
    return 0;
}
