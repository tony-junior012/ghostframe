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
#include "intro.h"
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
    char arquivo_csv[TAM_CAMINHO];
    int  nao_salva;              /* a imagem em memoria tem mudancas ainda nao gravadas */

    char  status[640];
    Color cor_status;
    char  resultado[4096];       /* caixa de resultado do modo atual */
    float rolagem;
    int   selo_estado;           /* -1 nenhum, 0 valido, 1 alterado, 2 ausente, 3 pede senha */

    int    tem_stats;            /* ultima comparacao (aba Analisar) */
    double stat_mse, stat_psnr;  /* psnr < 0 = infinito */
    size_t stat_alterados, stat_total;
    int    stat_dif_max;

    Registro log;
    long erro_pos;               /* posicao do arquivo de erros antes da acao */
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
        Imagem *mapa = a->base != NULL ? metricas_mapa_diferenca(a->base, a->img, 255) : NULL;
        derivada = mapa != NULL ? dilatar(mapa) : NULL;
        liberar_imagem(mapa);
        fonte = derivada;
    }
    if (fonte != NULL) {
        a->tex = ui_textura(fonte);
        a->tem_tex = a->tex.id != 0;
    }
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

/* Dois caminhos apontam para o mesmo arquivo? No Windows "C:\a\B.bmp" e
 * "c:/a/b.bmp" sao o mesmo: tratamos '/' = '\' e ignoramos maiusculas (ASCII). */
static int mesmo_caminho(const char *x, const char *y)
{
    for (; *x != '\0' && *y != '\0'; x++, y++) {
        char cx = *x == '\\' ? '/' : (*x >= 'A' && *x <= 'Z') ? (char)(*x + 32) : *x;
        char cy = *y == '\\' ? '/' : (*y >= 'A' && *y <= 'Z') ? (char)(*y + 32) : *y;
        if (cx != cy)
            return 0;
    }
    return *x == *y;
}

static void acao_salvar(App *a, const char *destino)
{
    if (mesmo_caminho(destino, a->img->meta.nome)) {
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
    if (p->cab.tipo == TIPO_TEXTO) {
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
        snprintf(buf, sizeof buf, "ORIGEM IDENTIFICADA\n\nID da cópia: %s\nDestinatário: %s\nE-mail: %s\nArquivo original: %s",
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

/* outra == NULL compara com a imagem como foi aberta. */
static void acao_comparar(App *a, const char *caminho_outra)
{
    Imagem *outra = a->base;
    int liberar = 0;
    if (caminho_outra != NULL) {
        outra = carregar_bmp(caminho_outra);
        liberar = 1;
        if (outra == NULL) {
            falhou(a, "Não foi possível abrir a imagem para comparar.");
            return;
        }
    }

    int dif_max = 0;
    size_t alterados = imagem_comparar(a->img, outra, &dif_max);
    if (alterados == (size_t)-1) {
        char buf[200];
        snprintf(buf, sizeof buf, "As imagens têm dimensões diferentes (%dx%d e %dx%d): não dá para comparar.",
                 a->img->largura, a->img->altura, outra->largura, outra->altura);
        resultado_definir(a, buf);
        a->tem_stats = 0;
        dizer(a, COR_AVISO, "Dimensões diferentes.");
    } else {
        a->stat_mse = metricas_mse(a->img, outra);
        a->stat_psnr = metricas_psnr(a->stat_mse);
        a->stat_alterados = alterados;
        a->stat_total = imagem_total_canais(a->img);
        a->stat_dif_max = dif_max;
        a->tem_stats = 1;
        char buf[600];
        snprintf(buf, sizeof buf, "Comparando com %s.\n\nMaior diferença em um canal: %d nível(is).\n"
                 "Acima de 50 dB de PSNR a diferença é invisível a olho nu; imagens idênticas têm PSNR infinito.",
                 caminho_outra != NULL ? arquivo_nome_base(caminho_outra) : "a imagem como foi aberta", dif_max);
        resultado_definir(a, buf);
        dizer(a, COR_OK, "Comparação concluída.");
    }
    log_acao(a, "comparar", a->img->meta.nome, alterados != (size_t)-1);
    if (liberar)
        liberar_imagem(outra);
}

static void acao_salvar_derivada(App *a, int plano)
{
    arquivo_criar_pasta(PASTA_SAIDA);
    Imagem *d = plano ? metricas_plano_de_bits(a->img, 0)
                      : (a->base != NULL ? metricas_mapa_diferenca(a->base, a->img, 255) : NULL);
    const char *destino = plano ? PASTA_SAIDA "/plano_bit0.bmp" : PASTA_SAIDA "/mapa_diferenca.bmp";
    if (d != NULL && salvar_bmp(d, destino) == 0) {
        char completo[2 * TAM_CAMINHO];
        caminho_completo(destino, completo, sizeof completo);
        dizer(a, COR_OK, "Salvo em %s", completo);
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
            copiar(a->arquivo_esconder, sizeof a->arquivo_esconder, c);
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

static void tratar_arquivo_solto(App *a)
{
    if (!IsFileDropped())
        return;
    FilePathList lista = LoadDroppedFiles();
    if (lista.count > 0) {
        const char *caminho = lista.paths[0];
        if (termina_com(caminho, ".bmp")) {
            copiar(a->caminho_tmp, sizeof a->caminho_tmp, caminho);
            a->pendente = ACAO_ABRIR_CAMINHO;
        } else if (termina_com(caminho, ".csv")) {
            copiar(a->arquivo_csv, sizeof a->arquivo_csv, caminho);
            a->modo = MODO_RASTREAR;
            dizer(a, COR_OK, "CSV de destinatários: %s", GetFileName(caminho));
        } else {
            copiar(a->arquivo_esconder, sizeof a->arquivo_esconder, caminho);
            a->tipo_conteudo = 1;
            a->modo = MODO_ESCONDER;
            dizer(a, COR_OK, "Arquivo a esconder: %s", GetFileName(caminho));
        }
    }
    UnloadDroppedFiles(lista);
}

/* ---- desenho ------------------------------------------------------------
 * Layout do quadro 1280x800:
 *   cabecalho (0..64) | indice lateral (0..196) | visor (220..820) | painel (868..1256)
 *   barra de status (756..800) */

#define LADO_W   196
#define VISOR_X  220
#define VISOR_W  600
#define PAINEL_X 868
#define PAINEL_W 388
#define MEIO_W   188                      /* largura de um botao em uma dupla */
#define TOPO     84                       /* onde comeca o conteudo */
#define BASE     740                      /* onde termina o conteudo */

/* Texto cortado na largura dada (nomes de arquivo longos). */
static void texto_cortado(float x, float y, const char *t, float largura, int tam, Color cor, int estilo)
{
    ui_recorte_iniciar(x, y - 2, largura, (float)tam + 8);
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
    tracejado(area.x, area.y, area.x + area.width, area.y, COR_SUAVE);
    tracejado(area.x, area.y + area.height, area.x + area.width, area.y + area.height, COR_SUAVE);
    tracejado(area.x, area.y, area.x, area.y + area.height, COR_SUAVE);
    tracejado(area.x + area.width, area.y, area.x + area.width, area.y + area.height, COR_SUAVE);

    float cx = area.x + area.width / 2;
    const char *t1 = "NENHUMA IMAGEM ABERTA";
    const char *t2 = "Arraste um arquivo .bmp para esta área";
    ui_texto(cx - ui_largura(t1, 28, EST_TITULO) / 2, area.y + 130, t1, 28, COR_TEXTO, EST_TITULO);
    ui_texto(cx - ui_largura(t2, 16, 0) / 2, area.y + 172, t2, 16, COR_SUAVE, 0);
    if (ui_botao((Rectangle){ cx - 110, area.y + 214, 220, 44 }, "Abrir imagem…", BTN_PRIMARIO))
        a->pendente = ACAO_DLG_ABRIR;
    const char *t3 = "Ctrl+O";
    ui_texto(cx - ui_largura(t3, 14, EST_MONO) / 2, area.y + 270, t3, 14, COR_SUAVE, EST_MONO);
}

static void desenhar_visor(App *a)
{
    Rectangle mesa = { VISOR_X, TOPO + 4, VISOR_W, 428 };

    if (!a->tem_tex) {
        visor_vazio(a, mesa);
    } else {
        /* "Mesa de luz": fundo escuro, a foto centralizada e marcas de corte. */
        DrawRectangleRec(mesa, COR_MESA);
        Rectangle caixa = { mesa.x + 28, mesa.y + 28, mesa.width - 56, mesa.height - 56 };
        float e = caixa.width / (float)a->tex.width;
        float e2 = caixa.height / (float)a->tex.height;
        if (e2 < e)
            e = e2;
        float w = (float)a->tex.width * e, h = (float)a->tex.height * e;
        Rectangle destino = { caixa.x + (caixa.width - w) / 2, caixa.y + (caixa.height - h) / 2, w, h };
        DrawTexturePro(a->tex, (Rectangle){ 0, 0, (float)a->tex.width, (float)a->tex.height }, destino,
                       (Vector2){ 0, 0 }, 0, WHITE);
        ui_marcas_de_corte(destino, 12, (Color){ 150, 145, 135, 255 });
    }

    static const char *nomes[3] = { "Normal", "Raio-X do bit 0", "Diferença" };
    int sel = (int)a->visao;
    if (ui_segmento((Rectangle){ VISOR_X, mesa.y + mesa.height + 10, VISOR_W, 38 }, nomes, 3, &sel) && a->img != NULL) {
        a->visao = (Visao)sel;
        a->refazer_tex = 1;
    }

    /* Legenda da imagem, como a de uma figura */
    float y = mesa.y + mesa.height + 66;
    if (a->img == NULL) {
        ui_etiqueta(VISOR_X, y, "COMO USAR");
        static const char *passos[3] = {
            "1  Abra uma imagem BMP de 24 bits.",
            "2  Escolha uma ferramenta no índice à esquerda.",
            "3  Salve o resultado com “Salvar como…”." };
        for (int i = 0; i < 3; i++)
            ui_texto(VISOR_X, y + 24 + (float)i * 26, passos[i], 16, COR_TEXTO, 0);
        return;
    }
    ui_etiqueta(VISOR_X, y, "FIG. 1");
    texto_cortado(VISOR_X + 56, y - 5, arquivo_nome_base(a->img->meta.nome), VISOR_W - 56, 22, COR_TEXTO, EST_TITULO);

    char ficha[64];
    float x = VISOR_X;
    snprintf(ficha, sizeof ficha, "%d×%d px", a->img->largura, a->img->altura);
    x += ui_ficha(x, y + 28, ficha, COR_SUAVE) + 8;
    snprintf(ficha, sizeof ficha, "%.1f KB livres", (double)stego_capacidade_payload(a->img) / 1024.0);
    x += ui_ficha(x, y + 28, ficha, COR_SUAVE) + 8;
    if (a->nao_salva)
        ui_ficha(x, y + 28, "NÃO SALVA", COR_DESTAQUE);

    const char *explicacao =
        a->visao == VISAO_NORMAL ? "A imagem como está agora na memória."
        : a->visao == VISAO_BIT0 ? "Cada canal vira preto (bit 0 = 0) ou branco (bit 0 = 1). É ali que os dados moram: onde há conteúdo escondido, aparece ruído."
                                 : "Só os pixels que mudaram desde que a imagem foi aberta, realçados. Mostra onde os bits foram parar.";
    float rol = 0;
    ui_texto_quebrado((Rectangle){ VISOR_X, y + 64, VISOR_W, 50 }, explicacao, &rol, COR_SUAVE);
}

static void campo_arquivo(float x, float y, const char *rotulo_botao, const char *caminho, const char *vazio,
                          Acao acao, App *a)
{
    if (ui_botao((Rectangle){ x, y, 150, 42 }, rotulo_botao, BTN_SECUNDARIO))
        a->pendente = acao;
    if (caminho[0] != '\0')
        texto_cortado(x + 164, y + 13, arquivo_nome_base(caminho), PAINEL_W - 164, 16, COR_TEXTO, EST_MONO);
    else
        ui_texto(x + 164, y + 12, vazio, 16, COR_SUAVE, 0);
}

static float bloco_senha(App *a, float y)
{
    ui_etiqueta(PAINEL_X, y, "SENHA (OPCIONAL)");
    ui_campo(10, (Rectangle){ PAINEL_X, y + 20, PAINEL_W - 74, 42 }, &a->c_senha, "sem senha, fica legível");
    if (ui_botao((Rectangle){ PAINEL_X + PAINEL_W - 66, y + 20, 66, 42 }, a->c_senha.mascarar ? "Ver" : "Ocultar", BTN_SECUNDARIO))
        a->c_senha.mascarar = !a->c_senha.mascarar;
    return y + 78;
}

static void cartao_resultado(App *a, float y)
{
    ui_etiqueta(PAINEL_X, y, "RESULTADO");
    Rectangle r = { PAINEL_X, y + 20, PAINEL_W, BASE - (y + 20) };
    ui_cartao(r);
    if (a->resultado[0] == '\0')
        ui_texto(r.x + 14, r.y + 12, "—", 16, COR_BORDA, 0);
    ui_texto_quebrado((Rectangle){ r.x + 14, r.y + 12, r.width - 32, r.height - 24 }, a->resultado, &a->rolagem, COR_TEXTO);
}

/* Cabeca do painel: numero da secao, titulo e uma linha explicando. */
static void titulo_painel(const char *numero, const char *titulo, const char *subtitulo)
{
    ui_texto(PAINEL_X, TOPO, numero, 14, COR_DESTAQUE, EST_MONO_NEGRITO);
    ui_texto(PAINEL_X, TOPO + 18, titulo, 28, COR_TEXTO, EST_TITULO);
    ui_texto(PAINEL_X, TOPO + 54, subtitulo, 16, COR_SUAVE, 0);
}

static int estilo_se(int condicao, int estilo)
{
    return condicao ? estilo : BTN_DESATIVADO;
}

static void modo_esconder(App *a)
{
    titulo_painel("01", "ESCONDER E EXTRAIR", "Guarda um texto ou arquivo dentro dos pixels.");
    static const char *tipos[2] = { "Texto", "Arquivo" };
    ui_segmento((Rectangle){ PAINEL_X, 168, PAINEL_W, 36 }, tipos, 2, &a->tipo_conteudo);

    float y = 222;
    if (!a->tipo_conteudo) {
        ui_etiqueta(PAINEL_X, y, "MENSAGEM");
        ui_campo(12, (Rectangle){ PAINEL_X, y + 20, PAINEL_W, 42 }, &a->c_mensagem, "digite o texto secreto");
    } else {
        ui_etiqueta(PAINEL_X, y, "ARQUIVO  (ou arraste para a janela)");
        campo_arquivo(PAINEL_X, y + 20, "Escolher…", a->arquivo_esconder, "nenhum arquivo", ACAO_DLG_ARQUIVO, a);
    }
    y = bloco_senha(a, y + 78);
    ui_chave((Rectangle){ PAINEL_X, y, PAINEL_W, 44 }, "Espalhar os bits pela imagem", "exige senha; dificulta achar os dados", &a->espalhar);
    y += 60;
    if (ui_botao((Rectangle){ PAINEL_X, y, MEIO_W, 44 }, "Esconder", estilo_se(a->img != NULL, BTN_PRIMARIO)))
        a->pendente = ACAO_ESCONDER;
    if (ui_botao((Rectangle){ PAINEL_X + PAINEL_W - MEIO_W, y, MEIO_W, 44 }, "Extrair", estilo_se(a->img != NULL, BTN_SECUNDARIO)))
        a->pendente = ACAO_EXTRAIR;
    cartao_resultado(a, y + 64);
}

static void modo_rastrear(App *a)
{
    titulo_painel("02", "RASTREAR VAZAMENTOS", "Uma cópia por pessoa, cada uma com um ID invisível.");
    ui_etiqueta(PAINEL_X, 172, "DESTINATÁRIOS  (CSV: nome;email)");
    campo_arquivo(PAINEL_X, 192, "Escolher…", a->arquivo_csv, "nenhum arquivo", ACAO_DLG_CSV, a);
    float y = bloco_senha(a, 252);
    ui_chave((Rectangle){ PAINEL_X, y, PAINEL_W, 44 }, "Espalhar os bits pela imagem", "exige senha", &a->espalhar);
    y += 60;
    if (ui_botao((Rectangle){ PAINEL_X, y, MEIO_W, 44 }, "Gerar cópias", estilo_se(a->img != NULL, BTN_PRIMARIO)))
        a->pendente = ACAO_GERAR;
    if (ui_botao((Rectangle){ PAINEL_X + PAINEL_W - MEIO_W, y, MEIO_W, 44 }, "Identificar esta", estilo_se(a->img != NULL, BTN_SECUNDARIO)))
        a->pendente = ACAO_IDENTIFICAR;
    cartao_resultado(a, y + 64);
}

/* Contorno de um retangulo girado (o raylib so gira retangulos cheios). */
static void contorno_girado(float cx, float cy, float w, float h, float graus, float esp, Color cor)
{
    float rad = graus * DEG2RAD, c = cosf(rad), s = sinf(rad);
    Vector2 p[4];
    float xs[4] = { -w / 2, w / 2, w / 2, -w / 2 }, ys[4] = { -h / 2, -h / 2, h / 2, h / 2 };
    for (int i = 0; i < 4; i++)
        p[i] = (Vector2){ cx + xs[i] * c - ys[i] * s, cy + xs[i] * s + ys[i] * c };
    for (int i = 0; i < 4; i++)
        DrawLineEx(p[i], p[(i + 1) % 4], esp, cor);
}

static void modo_selar(App *a)
{
    titulo_painel("03", "SELO DE INTEGRIDADE", "Prova que a imagem não mudou nem um bit.");
    float y = bloco_senha(a, 172);
    int ok = a->img != NULL;
    if (ui_botao((Rectangle){ PAINEL_X, y, MEIO_W, 44 }, "Selar", estilo_se(ok, BTN_PRIMARIO)))
        a->pendente = ACAO_SELAR;
    if (ui_botao((Rectangle){ PAINEL_X + PAINEL_W - MEIO_W, y, MEIO_W, 44 }, "Verificar", estilo_se(ok, BTN_SECUNDARIO)))
        a->pendente = ACAO_VERIFICAR;

    /* O resultado aparece como um carimbo, levemente torto. */
    Rectangle area = { PAINEL_X, y + 64, PAINEL_W, 150 };
    ui_cartao(area);
    const char *carimbo = NULL, *sub = "Selar grava na imagem uma impressão digital dela.";
    Color cor = COR_SUAVE;
    if (a->selo_estado == 0)      { carimbo = "ÍNTEGRA";  cor = COR_OK;       sub = "Idêntica à imagem que foi selada."; }
    else if (a->selo_estado == 1) { carimbo = "ALTERADA"; cor = COR_DESTAQUE; sub = "Mudou depois do selo (ou a senha está errada)."; }
    else if (a->selo_estado == 2) { carimbo = "SEM SELO"; cor = COR_AVISO;    sub = "Não há selo nesta imagem."; }
    else if (a->selo_estado == 3) { carimbo = "SENHA?";   cor = COR_AVISO;    sub = "Este selo usa senha: digite-a acima."; }

    float cx = area.x + area.width / 2, cy = area.y + 58;
    if (carimbo == NULL) {
        const char *t = "AINDA NÃO VERIFICADA";
        ui_texto(cx - ui_largura(t, 22, EST_TITULO) / 2, cy - 11, t, 22, COR_BORDA, EST_TITULO);
    } else {
        float w = ui_largura(carimbo, 40, EST_TITULO) + 44;
        contorno_girado(cx, cy, w, 64, -5, 3, cor);
        contorno_girado(cx, cy, w - 10, 54, -5, 1, cor);
        ui_texto_girado(cx, cy, carimbo, 40, cor, EST_TITULO, -5);
    }
    ui_texto(area.x + (area.width - ui_largura(sub, 16, 0)) / 2, area.y + 112, sub, 16, COR_TEXTO, 0);

    ui_etiqueta(PAINEL_X, area.y + area.height + 22, "COMO FUNCIONA");
    Rectangle ex = { PAINEL_X, area.y + area.height + 42, PAINEL_W, BASE - (area.y + area.height + 42) };
    ui_texto_quebrado((Rectangle){ ex.x, ex.y, ex.width - 12, ex.height },
        "O selo é o SHA-256 (ou HMAC-SHA256, se houver senha) de todos os pixels, gravado nos próprios bits da imagem. "
        "Mudar qualquer pixel, nem que seja 1 bit, invalida o selo.\n\n"
        "Sem senha, qualquer um verifica. Com senha, só quem a tem consegue refazer um selo válido.\n\n"
        "BMP e PNG preservam o selo; JPEG, print ou redimensionar o destroem.",
        &a->rolagem, COR_TEXTO);
}

/* Uma linha da "ficha tecnica" da aba Analisar. */
static void linha_dado(float y, const char *rotulo, const char *explica, const char *valor, Color cor)
{
    ui_texto(PAINEL_X, y + 6, rotulo, 16, COR_TEXTO, EST_NEGRITO);
    ui_texto(PAINEL_X, y + 28, explica, 14, COR_SUAVE, 0);
    ui_texto(PAINEL_X + PAINEL_W - ui_largura(valor, 28, EST_MONO), y + 10, valor, 28, cor, EST_MONO);
    ui_regua(PAINEL_X, y + 56, PAINEL_X + PAINEL_W, y + 56);
}

static void modo_analisar(App *a)
{
    titulo_painel("04", "ANALISAR", "Mede quanto uma imagem mudou em relação a outra.");
    int ok = a->img != NULL;
    if (ui_botao((Rectangle){ PAINEL_X, 172, MEIO_W, 44 }, "Com a original", estilo_se(ok, BTN_PRIMARIO)))
        a->pendente = ACAO_COMPARAR_ORIGINAL;
    if (ui_botao((Rectangle){ PAINEL_X + PAINEL_W - MEIO_W, 172, MEIO_W, 44 }, "Outra imagem…", estilo_se(ok, BTN_SECUNDARIO)))
        a->pendente = ACAO_DLG_COMPARAR;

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
    ui_regua(PAINEL_X, 236, PAINEL_X + PAINEL_W, 236);
    linha_dado(236, "PSNR", "acima de 50 dB é invisível", v1, c1);
    linha_dado(292, "MSE", "erro quadrático médio", v2, a->tem_stats ? COR_TEXTO : COR_SUAVE);
    linha_dado(348, "Canais", "quantos valores mudaram", v3, a->tem_stats ? COR_TEXTO : COR_SUAVE);

    if (ui_botao((Rectangle){ PAINEL_X, 424, MEIO_W, 42 }, "Salvar mapa", estilo_se(ok, BTN_SECUNDARIO)))
        a->pendente = ACAO_SALVAR_MAPA;
    if (ui_botao((Rectangle){ PAINEL_X + PAINEL_W - MEIO_W, 424, MEIO_W, 42 }, "Salvar plano bit 0", estilo_se(ok, BTN_SECUNDARIO)))
        a->pendente = ACAO_SALVAR_PLANO;
    cartao_resultado(a, 486);
}

static void modo_historico(App *a)
{
    titulo_painel("05", "HISTÓRICO", "Gravado também em saida/historico.log.");
    float y = 172;
    ui_etiqueta(PAINEL_X, y, "HORA");
    ui_etiqueta(PAINEL_X + 90, y, "OPERAÇÃO");
    ui_etiqueta(PAINEL_X + PAINEL_W - 44, y, "FIM");
    ui_regua(PAINEL_X, y + 22, PAINEL_X + PAINEL_W, y + 22);
    if (a->log.qtd == 0)
        ui_texto(PAINEL_X, y + 34, "Nenhuma operação ainda.", 16, COR_SUAVE, 0);
    int linhas = 20;
    int inicio = a->log.qtd > linhas ? a->log.qtd - linhas : 0;
    for (int i = inicio; i < a->log.qtd; i++) {
        const RegistroLog *rg = &a->log.itens[a->log.qtd - 1 - (i - inicio)];  /* mais recente em cima */
        float ly = y + 30 + (float)(i - inicio) * 27;
        ui_texto(PAINEL_X, ly, rg->data_hora + 11, 14, COR_SUAVE, EST_MONO);
        ui_texto(PAINEL_X + 90, ly, rg->operacao, 14, COR_TEXTO, EST_MONO);
        ui_texto(PAINEL_X + PAINEL_W - 44, ly, rg->sucesso ? "ok" : "ERRO", 14,
                 rg->sucesso ? COR_OK : COR_ERRO, EST_MONO_NEGRITO);
        ui_regua(PAINEL_X, ly + 21, PAINEL_X + PAINEL_W, ly + 21);
    }
}

/* Para as perguntas da banca: o que o programa NAO faz, dito com honestidade. */
static void modo_limites(App *a)
{
    titulo_painel("06", "LIMITES", "O que esta técnica não resolve.");
    ui_texto_quebrado((Rectangle){ PAINEL_X, 172, PAINEL_W - 12, BASE - 172 },
        "Só BMP de 24 bits sem compressão. Os dados ficam nos bits; qualquer formato com perdas os destrói.\n\n"
        "JPEG, print de tela, redimensionar ou recortar apagam a mensagem, o ID de rastreio e o selo. PNG preserva.\n\n"
        "LSB esconde a existência, mas não resiste a análise estatística (esteganálise). Espalhar os bits com senha dificulta; quem protege o conteúdo é a cifra (ChaCha20 + PBKDF2), não o esconderijo.\n\n"
        "Uma coisa por imagem: mensagem, ID de rastreio e selo usam o mesmo começo da imagem. Selar uma imagem que tinha mensagem apaga a mensagem.\n\n"
        "Conluio: duas pessoas que comparam as cópias veem quais pixels diferem e podem apagar o ID.\n\n"
        "Sem senha, o conteúdo pode ser lido por quem conhece o formato.\n\n"
        "A derivação da chave (100 000 rodadas) bloqueia a janela por cerca de 0,3 s: não há threads.",
        &a->rolagem, COR_TEXTO);
}

static void desenhar(App *a)
{
    ClearBackground(COR_FUNDO);

    /* Cabecalho: marca, nome e os dois botoes de arquivo */
    DrawRectangle(24, 24, 14, 14, COR_DESTAQUE);
    ui_texto(48, 17, "GHOST FRAME", 28, COR_TEXTO, EST_TITULO);
    ui_texto(48 + ui_largura("GHOST FRAME", 28, EST_TITULO) + 16, 26, "esteganografia em BMP · UTFPR", 14, COR_SUAVE, EST_MONO);
    if (ui_botao((Rectangle){ 1256 - 150, 12, 150, 40 }, "Abrir imagem…", BTN_SECUNDARIO))
        a->pendente = ACAO_DLG_ABRIR;
    if (ui_botao((Rectangle){ 1256 - 150 - 10 - 140, 12, 140, 40 }, "Salvar como…",
                 a->img == NULL ? BTN_DESATIVADO : (a->nao_salva ? BTN_PRIMARIO : BTN_SECUNDARIO)))
        a->pendente = ACAO_DLG_SALVAR;
    ui_regua(0, 64, UI_L, 64);

    /* Indice lateral */
    static const char *numeros[MODO_QTD] = { "01", "02", "03", "04", "05", "06" };
    static const char *titulos[MODO_QTD] = { "ESCONDER", "RASTREAR", "SELAR", "ANALISAR", "HISTÓRICO", "LIMITES" };
    for (int i = 0; i < MODO_QTD; i++)
        if (ui_item_menu((Rectangle){ 0, TOPO + (float)i * 50, LADO_W, 44 }, numeros[i], titulos[i], a->modo == (Modo)i) && a->modo != (Modo)i) {
            a->modo = (Modo)i;
            resultado_definir(a, "");
        }
    ui_regua(LADO_W, 64, LADO_W, 756);
    ui_etiqueta(16, 600, "ARRASTE PARA A JANELA");
    ui_texto(16, 622, ".bmp  abre", 14, COR_SUAVE, EST_MONO);
    ui_texto(16, 642, ".csv  destinatários", 14, COR_SUAVE, EST_MONO);
    ui_texto(16, 662, "outro esconde", 14, COR_SUAVE, EST_MONO);
    ui_etiqueta(16, 694, "ATALHOS");
    ui_texto(16, 716, "Ctrl+O Ctrl+S F11", 14, COR_SUAVE, EST_MONO);

    desenhar_visor(a);
    ui_regua(PAINEL_X - 24, 64, PAINEL_X - 24, 756);
    switch (a->modo) {
    case MODO_ESCONDER:  modo_esconder(a);  break;
    case MODO_RASTREAR:  modo_rastrear(a);  break;
    case MODO_SELAR:     modo_selar(a);     break;
    case MODO_ANALISAR:  modo_analisar(a);  break;
    case MODO_HISTORICO: modo_historico(a); break;
    default:             modo_limites(a);   break;
    }

    /* Barra de status */
    DrawRectangle(0, 756, UI_L, 44, COR_SUPERF2);
    ui_regua(0, 756, UI_L, 756);
    DrawRectangle(20, 774, 8, 8, a->cor_status);
    texto_cortado(40, 770, a->status, 1220, 14, a->cor_status, EST_MONO);

    if (a->pendente != ACAO_NENHUMA && acao_demorada(a->pendente)) {
        DrawRectangle(0, 0, UI_L, UI_A, Fade(COR_FUNDO, 0.86f));
        const char *t = "PROCESSANDO…";
        const char *t2 = "com senha, a chave passa por 100 000 rodadas de PBKDF2";
        ui_texto(((float)UI_L - ui_largura(t, 40, EST_TITULO)) / 2, (float)UI_A / 2 - 34, t, 40, COR_TEXTO, EST_TITULO);
        ui_texto(((float)UI_L - ui_largura(t2, 14, EST_MONO)) / 2, (float)UI_A / 2 + 18, t2, 14, COR_SUAVE, EST_MONO);
    }
}

/* Ctrl+O abre uma imagem; Ctrl+S salva. */
static void atalhos(App *a)
{
    int ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (ctrl && IsKeyPressed(KEY_O))
        a->pendente = ACAO_DLG_ABRIR;
    if (ctrl && IsKeyPressed(KEY_S) && a->img != NULL)
        a->pendente = ACAO_DLG_SALVAR;
}

int gui_executar(int mostrar_abertura, const char *imagem_inicial)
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

    if (mostrar_abertura)
        intro_executar();

    if (imagem_inicial != NULL) {
        erros_marcar(&a);
        acao_abrir(&a, imagem_inicial);
    }

    while (!WindowShouldClose()) {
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
    ui_fontes_descarregar();
    CloseWindow();
    liberar_imagem(a.img);
    liberar_imagem(a.base);
    registro_liberar(&a.log);
    return 0;
}
