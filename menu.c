#include "menu.h"
#include "arquivo.h"
#include "imagem.h"
#include "metricas.h"
#include "pacote.h"
#include "rastreio.h"
#include "registro.h"
#include "selo.h"
#include "stego.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define PASTA_SAIDA   "saida"
#define ARQ_HISTORICO "saida/historico.log"
#define ARQ_LOTE      "saida/lote.csv"

/* Tudo que o menu precisa lembrar entre uma opcao e outra. */
typedef struct {
    Imagem  *img;        /* imagem aberta (ou NULL) */
    Registro log;        /* historico de operacoes */
} Contexto;

#ifdef _WIN32
/* No console do Windows, getchar() entrega acentos numa codificacao antiga e o
 * caminho "2o PERIODO" chega estragado. Aqui lemos em UTF-16 (ReadConsoleW) e
 * convertemos para UTF-8, que e o que o resto do programa usa. */
static char *ler_linha_console(HANDLE teclado)
{
    size_t capacidade = 128, tamanho = 0;
    wchar_t *w = malloc(capacidade * sizeof *w);
    char *linha = NULL;
    DWORD lidos = 0;

    if (w == NULL)
        fprintf(stderr, "Erro: sem memoria.\n");
    while (w != NULL) {
        if (!ReadConsoleW(teclado, w + tamanho, (DWORD)(capacidade - tamanho - 1), &lidos, NULL) ||
            lidos == 0)
            break;                                        /* erro ou fim da entrada */
        tamanho += lidos;
        if (w[tamanho - 1] == L'\n') {                    /* chegou o Enter */
            while (tamanho > 0 && (w[tamanho - 1] == L'\n' || w[tamanho - 1] == L'\r'))
                tamanho--;
            w[tamanho] = L'\0';
            int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
            linha = n > 0 ? malloc((size_t)n) : NULL;
            if (linha != NULL)
                WideCharToMultiByte(CP_UTF8, 0, w, -1, linha, n, NULL, NULL);
            else
                fprintf(stderr, "Erro: sem memoria.\n");
            break;
        }
        wchar_t *temp = realloc(w, capacidade * 2 * sizeof *w);
        if (temp == NULL) {
            fprintf(stderr, "Erro: sem memoria.\n");
            break;
        }
        w = temp;
        capacidade *= 2;
    }
    free(w);
    return linha;
}
#endif

/* Le uma linha de qualquer tamanho do teclado, com alocacao dinamica.
 * Devolve NULL em fim de entrada ou erro; o chamador faz free(). */
static char *ler_linha(const char *pergunta)
{
#ifdef _WIN32
    HANDLE teclado = GetStdHandle(STD_INPUT_HANDLE);
    DWORD modo;
    if (GetConsoleMode(teclado, &modo)) {                 /* 0 se a entrada vem de arquivo */
        printf("%s", pergunta);
        fflush(stdout);
        return ler_linha_console(teclado);
    }
#endif
    size_t capacidade = 64, tamanho = 0;
    char *linha = malloc(capacidade);
    if (linha == NULL) {
        fprintf(stderr, "Erro: sem memoria.\n");
        return NULL;
    }

    printf("%s", pergunta);
    fflush(stdout);

    int c;
    while ((c = getchar()) != '\n' && c != EOF) {
        if (tamanho + 1 >= capacidade) {
            size_t nova = capacidade * 2;
            char *temp = realloc(linha, nova);   /* temporario: se falhar, "linha" nao se perde */
            if (temp == NULL) {
                fprintf(stderr, "Erro: sem memoria.\n");
                free(linha);
                return NULL;
            }
            linha = temp;
            capacidade = nova;
        }
        linha[tamanho++] = (char)c;
    }
    if (c == EOF && tamanho == 0) {
        free(linha);
        return NULL;
    }
    if (tamanho > 0 && linha[tamanho - 1] == '\r')   /* arquivos com fim de linha do Windows */
        tamanho--;
    linha[tamanho] = '\0';
    return linha;
}

/* Le um caminho de arquivo. Arrastar um arquivo para o terminal escreve o
 * caminho entre aspas; elas sao retiradas, junto com espacos nas pontas. */
static char *ler_caminho(const char *pergunta)
{
    char *c = ler_linha(pergunta);
    if (c == NULL)
        return NULL;
    size_t ini = 0, fim = strlen(c);
    while (c[ini] == ' ')
        ini++;
    while (fim > ini && c[fim - 1] == ' ')
        fim--;
    if (fim - ini >= 2 && c[ini] == '"' && c[fim - 1] == '"') {
        ini++;
        fim--;
    }
    memmove(c, c + ini, fim - ini);
    c[fim - ini] = '\0';
    return c;
}

/* Pergunta uma senha (Enter = sem senha). O texto aparece na tela enquanto
 * e digitado: aceitavel para uma demonstracao, mas nunca num programa real.
 * Devolve NULL em fim de entrada; senao uma string (possivelmente vazia). */
static char *ler_senha(void)
{
    return ler_linha("Senha (Enter = sem senha): ");
}

static int resposta_sim(const char *pergunta)
{
    char *r = ler_linha(pergunta);
    int sim = r != NULL && (r[0] == 's' || r[0] == 'S' || r[0] == 'y' || r[0] == 'Y');
    free(r);
    return sim;
}

static void mostrar_menu(const Contexto *ctx)
{
    printf("\n=========== GHOST FRAME ===========\n");
    if (ctx->img != NULL)
        printf(" Imagem: %s (%dx%d)\n", ctx->img->meta.nome, ctx->img->largura, ctx->img->altura);
    else
        printf(" Nenhuma imagem aberta\n");
    printf("-----------------------------------\n");
    printf(" 1) Abrir imagem BMP\n");
    printf(" 2) Informacoes e capacidade\n");
    printf(" -- Canal secreto --\n");
    printf(" 3) Esconder texto\n");
    printf(" 4) Esconder arquivo\n");
    printf(" 5) Extrair conteudo escondido\n");
    printf(" -- Rastreador de vazamentos --\n");
    printf(" 6) Gerar copias rastreadas (CSV)\n");
    printf(" 7) Identificar a origem de uma imagem\n");
    printf(" -- Selo de integridade --\n");
    printf(" 8) Selar a imagem\n");
    printf(" 9) Verificar o selo\n");
    printf(" -- Analise --\n");
    printf("10) Comparar com outra imagem (PSNR)\n");
    printf("11) Historico de operacoes\n");
    printf("12) Salvar imagem\n");
    printf(" 0) Sair\n");
}

static void abrir_imagem(Contexto *ctx)
{
    char *caminho = ler_caminho("Caminho do BMP: ");
    if (caminho == NULL)
        return;
    if (caminho[0] == '\0') {
        printf("Nenhum caminho informado.\n");
        free(caminho);
        return;
    }

    Imagem *nova = carregar_bmp(caminho);
    registro_adicionar(&ctx->log, "abrir", caminho, nova != NULL);
    free(caminho);
    if (nova == NULL)
        return;                       /* a mensagem de erro ja foi exibida */

    liberar_imagem(ctx->img);         /* so troca depois de carregar com sucesso */
    ctx->img = nova;
    printf("Imagem carregada: %dx%d pixels.\n", nova->largura, nova->altura);
}

static void mostrar_info(const Imagem *img)
{
    printf("Arquivo .........: %s\n", img->meta.nome);
    printf("Dimensoes .......: %d x %d pixels\n", img->largura, img->altura);
    printf("Canais de cor ...: %zu (1 bit escondido em cada)\n", imagem_total_canais(img));
    printf("Capacidade total : %zu bytes\n", stego_capacidade_total(img));
    printf("Para o conteudo .: %zu bytes (menos %d do cabecalho)\n",
           stego_capacidade_payload(img), TAM_CABECALHO_SERIALIZADO);
}

/* Embute um pacote perguntando senha/espalhamento e mostra o impacto na imagem. */
static int embutir_com_opcoes(Contexto *ctx, const Pacote *p)
{
    char *senha = ler_senha();
    if (senha == NULL)
        return -1;

    int espalhar = 0;
    if (senha[0] != '\0')
        espalhar = resposta_sim("Espalhar os bits por posicoes secretas? (s/n): ");

    Imagem *original = clonar_imagem(ctx->img);
    if (original == NULL) {
        free(senha);
        return -1;
    }

    if (senha[0] != '\0')
        printf("Derivando a chave (pode levar um instante)...\n");
    int r = stego_embutir_ex(ctx->img, p, senha, espalhar);
    if (r == 0) {
        int dif_max = 0;
        size_t alterados = imagem_comparar(original, ctx->img, &dif_max);
        double mse = metricas_mse(original, ctx->img);
        printf("Embutido: %u bytes%s%s.\n", (unsigned)p->cab.tamanho,
               senha[0] != '\0' ? ", cifrados" : "", espalhar ? " e espalhados" : "");
        printf("Canais alterados: %zu de %zu (maior diferenca: %d).\n",
               alterados, imagem_total_canais(ctx->img), dif_max);
        if (alterados > 0)
            printf("PSNR: %.2f dB (acima de 50 dB e imperceptivel).\n", metricas_psnr(mse));
        printf("Use a opcao 12 para salvar a imagem.\n");
    }
    liberar_imagem(original);
    free(senha);
    return r;
}

static void esconder_texto(Contexto *ctx)
{
    char *texto = ler_linha("Mensagem a esconder: ");
    if (texto == NULL)
        return;
    if (texto[0] == '\0') {
        printf("Mensagem vazia: nada a fazer.\n");
        free(texto);
        return;
    }

    Pacote *p = criar_pacote(TIPO_TEXTO, NULL, (const unsigned char *)texto, strlen(texto));
    free(texto);
    if (p == NULL)
        return;
    int r = embutir_com_opcoes(ctx, p);
    registro_adicionar(&ctx->log, "esconder_texto", ctx->img->meta.nome, r == 0);
    liberar_pacote(p);
}

static void esconder_arquivo(Contexto *ctx)
{
    char *caminho = ler_caminho("Arquivo a esconder: ");
    if (caminho == NULL)
        return;
    if (caminho[0] == '\0') {
        printf("Nenhum caminho informado.\n");
        free(caminho);
        return;
    }

    size_t tam = 0;
    unsigned char *dados = arquivo_ler_tudo(caminho, TAM_PAYLOAD_MAX, &tam);
    if (dados == NULL || tam == 0) {
        if (dados != NULL)
            printf("O arquivo esta vazio.\n");
        registro_adicionar(&ctx->log, "esconder_arquivo", caminho, 0);
        free(dados);
        free(caminho);
        return;
    }

    char nome[TAM_NOME_ARQUIVO];
    arquivo_sanitizar_nome(arquivo_nome_base(caminho), nome, sizeof nome);
    Pacote *p = criar_pacote(TIPO_ARQUIVO, nome, dados, tam);
    free(dados);
    int r = -1;
    if (p != NULL) {
        r = embutir_com_opcoes(ctx, p);
        liberar_pacote(p);
    }
    registro_adicionar(&ctx->log, "esconder_arquivo", caminho, r == 0);
    free(caminho);
}

static void extrair_conteudo(Contexto *ctx)
{
    char *senha = ler_senha();
    if (senha == NULL)
        return;

    StatusExtracao st;
    Pacote *p = stego_extrair_ex(ctx->img, senha, &st);
    free(senha);

    if (p == NULL) {
        switch (st) {
        case EXTRACAO_SEM_MENSAGEM:
            printf("Nenhuma mensagem encontrada nesta imagem.\n");
            break;
        case EXTRACAO_TAMANHO_INVALIDO:
            printf("Cabecalho invalido: o tamanho informado nao cabe na imagem.\n");
            break;
        case EXTRACAO_CORROMPIDO:
            printf("Mensagem encontrada, mas nao foi possivel valida-la:\n"
                   "senha incorreta ou dados alterados (CRC nao confere).\n");
            break;
        case EXTRACAO_SENHA_NECESSARIA:
            printf("Ha uma mensagem cifrada aqui. Informe a senha.\n");
            break;
        default:
            printf("Erro de memoria ao extrair.\n");
            break;
        }
        registro_adicionar(&ctx->log, "extrair", ctx->img->meta.nome, 0);
        return;
    }

    printf("Mensagem encontrada:\n");
    imprimir_cabecalho(p->cab);               /* struct por valor */
    int ok = 1;
    if (p->cab.tipo == TIPO_TEXTO) {
        printf("  Texto .......: %s\n", (const char *)p->dados);
    } else if (p->cab.tipo == TIPO_ARQUIVO) {
        /* O nome veio de dentro da imagem: nao confiar nele (pode ter "../"). */
        char nome[TAM_NOME_ARQUIVO], destino[256];
        arquivo_sanitizar_nome(p->cab.nome_arquivo, nome, sizeof nome);
        ok = arquivo_criar_pasta(PASTA_SAIDA) == 0;
        if (ok) {
            arquivo_caminho_livre(PASTA_SAIDA, nome, destino, sizeof destino);
            ok = arquivo_gravar(destino, p->dados, p->cab.tamanho) == 0;
            if (ok)
                printf("  Arquivo recuperado em '%s'.\n", destino);
        }
    } else if (p->cab.tipo == TIPO_RASTREIO) {
        printf("  Identificador de copia: %.*s (use a opcao 7).\n", (int)p->cab.tamanho,
               (const char *)p->dados);
    } else {
        printf("  Selo de integridade (use a opcao 9).\n");
    }
    registro_adicionar(&ctx->log, "extrair", ctx->img->meta.nome, ok);
    liberar_pacote(p);
}

static void gerar_copias(Contexto *ctx)
{
    char *csv = ler_caminho("CSV de destinatarios (nome;email): ");
    if (csv == NULL)
        return;
    int qtd = 0;
    Destinatario *lista = csv[0] != '\0' ? rastreio_carregar_csv(csv, &qtd) : NULL;
    if (lista == NULL) {
        printf("Nao consegui ler destinatarios de '%s'.\n", csv);
        registro_adicionar(&ctx->log, "gerar_copias", csv, 0);
        free(csv);
        return;
    }
    free(csv);

    char *senha = ler_senha();
    if (senha == NULL) {
        free(lista);
        return;
    }
    int espalhar = senha[0] != '\0' && resposta_sim("Espalhar os bits por posicoes secretas? (s/n): ");

    printf("Gerando %d copias%s...\n", qtd, senha[0] != '\0' ? " (cifradas; cada uma deriva a sua chave)" : "");
    int geradas = arquivo_criar_pasta(PASTA_SAIDA) == 0
                      ? rastreio_gerar(ctx->img, arquivo_nome_base(ctx->img->meta.nome), lista, qtd,
                                       PASTA_SAIDA "/copias", senha, espalhar, ARQ_LOTE)
                      : -1;
    if (geradas >= 0) {
        for (int i = 0; i < qtd; i++)
            if (lista[i].arquivo[0] != '\0')
                printf("  %s  %-20s -> %s\n", lista[i].id, lista[i].nome, lista[i].arquivo);
        printf("%d de %d copias geradas. Livro-razao: %s\n", geradas, qtd, ARQ_LOTE);
        printf("Guarde o livro-razao%s: sem ele o ID nao leva a ninguem.\n",
               senha[0] != '\0' ? " e a senha" : "");
    }
    registro_adicionar(&ctx->log, "gerar_copias", ctx->img->meta.nome, geradas > 0);
    free(senha);
    free(lista);
}

static void identificar_origem(Contexto *ctx)
{
    char *senha = ler_senha();
    if (senha == NULL)
        return;
    char *lote = ler_caminho("Livro-razao (Enter = " ARQ_LOTE "): ");
    if (lote == NULL) {
        free(senha);
        return;
    }

    char id[TAM_ID_COPIA + 1];
    Destinatario dono;
    memset(&dono, 0, sizeof dono);
    StatusRastreio st = rastreio_identificar(ctx->img, senha, lote[0] != '\0' ? lote : ARQ_LOTE, id, &dono);

    switch (st) {
    case RASTREIO_OK:
        printf("ID da copia: %s\n", id);
        printf("Destinatario: %s <%s>\n", dono.nome, dono.email);
        printf("Copia original: %s\n", dono.arquivo);
        break;
    case RASTREIO_ID_DESCONHECIDO:
        printf("ID da copia: %s, mas ele nao consta no livro-razao informado.\n", id);
        break;
    case RASTREIO_SENHA:
        printf("Ha um identificador cifrado: senha ausente ou incorreta.\n");
        break;
    default:
        printf("Esta imagem nao tem identificador de copia.\n");
        break;
    }
    registro_adicionar(&ctx->log, "identificar", ctx->img->meta.nome, st == RASTREIO_OK);
    free(lote);
    free(senha);
}

static void selar(Contexto *ctx)
{
    char *senha = ler_senha();
    if (senha == NULL)
        return;
    int r = selo_aplicar(ctx->img, senha);
    if (r == 0)
        printf("Selo aplicado (%s). Use a opcao 12 para salvar.\n",
               senha[0] != '\0' ? "HMAC-SHA256 com senha" : "SHA-256");
    else
        printf("Nao foi possivel aplicar o selo (imagem pequena demais?).\n");
    registro_adicionar(&ctx->log, "selar", ctx->img->meta.nome, r == 0);
    free(senha);
}

static void verificar_selo(Contexto *ctx)
{
    char *senha = ler_senha();
    if (senha == NULL)
        return;
    StatusSelo st = selo_verificar(ctx->img, senha);
    printf("%s\n", selo_descricao(st));
    registro_adicionar(&ctx->log, "verificar_selo", ctx->img->meta.nome, st == SELO_VALIDO);
    free(senha);
}

static void comparar(Contexto *ctx)
{
    char *caminho = ler_caminho("Imagem para comparar (ex.: o original): ");
    if (caminho == NULL)
        return;
    Imagem *outra = caminho[0] != '\0' ? carregar_bmp(caminho) : NULL;
    if (outra == NULL) {
        registro_adicionar(&ctx->log, "comparar", caminho, 0);
        free(caminho);
        return;
    }

    int dif_max = 0;
    size_t alterados = imagem_comparar(ctx->img, outra, &dif_max);
    if (alterados == (size_t)-1) {
        printf("As imagens tem dimensoes diferentes (%dx%d e %dx%d).\n",
               ctx->img->largura, ctx->img->altura, outra->largura, outra->altura);
    } else {
        double mse = metricas_mse(ctx->img, outra);
        double psnr = metricas_psnr(mse);
        printf("Canais diferentes: %zu de %zu (maior diferenca: %d)\n",
               alterados, imagem_total_canais(ctx->img), dif_max);
        printf("MSE: %.6f\n", mse);
        if (psnr < 0)
            printf("PSNR: infinito (imagens identicas)\n");
        else
            printf("PSNR: %.2f dB\n", psnr);

        if (arquivo_criar_pasta(PASTA_SAIDA) == 0) {
            Imagem *mapa = metricas_mapa_diferenca(ctx->img, outra, 255);
            Imagem *plano = metricas_plano_de_bits(ctx->img, 0);
            if (mapa != NULL && salvar_bmp(mapa, PASTA_SAIDA "/mapa_diferenca.bmp") == 0)
                printf("Mapa de diferencas (x255): " PASTA_SAIDA "/mapa_diferenca.bmp\n");
            if (plano != NULL && salvar_bmp(plano, PASTA_SAIDA "/plano_bit0.bmp") == 0)
                printf("Plano de bits 0 desta imagem: " PASTA_SAIDA "/plano_bit0.bmp\n");
            liberar_imagem(mapa);
            liberar_imagem(plano);
        }
    }
    registro_adicionar(&ctx->log, "comparar", caminho, alterados != (size_t)-1);
    liberar_imagem(outra);
    free(caminho);
}

static void salvar_imagem(Contexto *ctx)
{
    char *caminho = ler_caminho("Salvar como (ex.: saida.bmp): ");
    if (caminho == NULL)
        return;
    int ok = 0;
    if (caminho[0] == '\0') {
        printf("Nenhum caminho informado.\n");
    } else if (arquivo_mesmo(caminho, ctx->img->meta.nome)) {
        /* Nunca sobrescreva o original: ele e a sua prova de comparacao. */
        printf("Por seguranca, nao sobrescrevo o arquivo original. Use outro nome.\n");
    } else if (salvar_bmp(ctx->img, caminho) == 0) {
        printf("Imagem salva em '%s'.\n", caminho);
        ok = 1;
    }
    registro_adicionar(&ctx->log, "salvar", caminho, ok);
    free(caminho);
}

void executar_menu(void)
{
    Contexto ctx;
    ctx.img = NULL;
    arquivo_criar_pasta(PASTA_SAIDA);
    registro_iniciar(&ctx.log, ARQ_HISTORICO);

    int opcao;
    do {
        mostrar_menu(&ctx);

        char *entrada = ler_linha("Opcao: ");
        if (entrada == NULL) {                /* fim da entrada (Ctrl+D / Ctrl+Z) */
            opcao = 0;
        } else {
            char *fim;
            long valor = strtol(entrada, &fim, 10);
            opcao = (fim != entrada && *fim == '\0') ? (int)valor : -1;
            free(entrada);
        }

        if (opcao == 0) {
            /* sair */
        } else if (opcao == 1) {
            abrir_imagem(&ctx);
        } else if (opcao == 11) {
            registro_imprimir(&ctx.log, 20);
        } else if (opcao >= 2 && opcao <= 12) {
            if (ctx.img == NULL) {
                printf("Abra uma imagem primeiro (opcao 1).\n");
            } else {
                switch (opcao) {
                case 2:  mostrar_info(ctx.img);     break;
                case 3:  esconder_texto(&ctx);      break;
                case 4:  esconder_arquivo(&ctx);    break;
                case 5:  extrair_conteudo(&ctx);    break;
                case 6:  gerar_copias(&ctx);        break;
                case 7:  identificar_origem(&ctx);  break;
                case 8:  selar(&ctx);               break;
                case 9:  verificar_selo(&ctx);      break;
                case 10: comparar(&ctx);            break;
                default: salvar_imagem(&ctx);       break;
                }
            }
        } else {
            printf("Opcao invalida.\n");
        }
    } while (opcao != 0);

    liberar_imagem(ctx.img);
    registro_liberar(&ctx.log);
    printf("Ate logo.\n");
}
