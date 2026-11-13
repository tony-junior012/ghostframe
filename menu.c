#include "menu.h"
#include "imagem.h"
#include "pacote.h"
#include "stego.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Le uma linha de qualquer tamanho do teclado, com alocacao dinamica.
 * Devolve NULL em fim de entrada ou erro; o chamador faz free(). */
static char *ler_linha(const char *pergunta)
{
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

static void mostrar_menu(const Imagem *atual)
{
    printf("\n=========== GHOST FRAME ===========\n");
    if (atual != NULL)
        printf(" Imagem: %s (%dx%d)\n", atual->meta.nome, atual->largura, atual->altura);
    else
        printf(" Nenhuma imagem aberta\n");
    printf("-----------------------------------\n");
    printf(" 1) Abrir imagem BMP\n");
    printf(" 2) Informacoes e capacidade\n");
    printf(" 3) Esconder texto\n");
    printf(" 4) Extrair texto\n");
    printf(" 5) Salvar imagem\n");
    printf(" 0) Sair\n");
}

static void abrir_imagem(Imagem **atual)
{
    char *caminho = ler_linha("Caminho do BMP: ");
    if (caminho == NULL)
        return;
    if (caminho[0] == '\0') {
        printf("Nenhum caminho informado.\n");
        free(caminho);
        return;
    }

    Imagem *nova = carregar_bmp(caminho);
    free(caminho);
    if (nova == NULL)
        return;                       /* a mensagem de erro ja foi exibida */

    liberar_imagem(*atual);           /* so troca depois de carregar com sucesso */
    *atual = nova;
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

static void esconder_texto(Imagem *img)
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

    /* Guarda uma copia para mostrar quanto a imagem mudou. */
    Imagem *original = clonar_imagem(img);
    if (original == NULL) {
        liberar_pacote(p);
        return;
    }

    if (stego_embutir(img, p) == 0) {
        int dif_max = 0;
        size_t alterados = imagem_comparar(original, img, &dif_max);
        printf("Mensagem embutida: %u bytes.\n", (unsigned)p->cab.tamanho);
        printf("Canais alterados: %zu de %zu (maior diferenca: %d).\n",
               alterados, imagem_total_canais(img), dif_max);
        printf("Use a opcao 5 para salvar a imagem.\n");
    }

    liberar_imagem(original);
    liberar_pacote(p);
}

static void extrair_texto(const Imagem *img)
{
    StatusExtracao st;
    Pacote *p = stego_extrair(img, &st);

    if (p == NULL) {
        switch (st) {
        case EXTRACAO_SEM_MENSAGEM:
            printf("Nenhuma mensagem encontrada nesta imagem.\n");
            break;
        case EXTRACAO_TAMANHO_INVALIDO:
            printf("Cabecalho invalido: o tamanho informado nao cabe na imagem.\n");
            break;
        case EXTRACAO_CORROMPIDO:
            printf("Mensagem encontrada, mas os dados estao corrompidos (CRC nao confere).\n");
            break;
        default:
            printf("Erro de memoria ao extrair.\n");
            break;
        }
        return;
    }

    printf("Mensagem encontrada:\n");
    imprimir_cabecalho(p->cab);               /* struct por valor */
    if (p->cab.tipo == TIPO_TEXTO)
        printf("  Texto .......: %s\n", (const char *)p->dados);
    else
        printf("  (conteudo nao textual; sera tratado na semana 2)\n");
    liberar_pacote(p);
}

static void salvar_imagem(const Imagem *img)
{
    char *caminho = ler_linha("Salvar como (ex.: saida.bmp): ");
    if (caminho == NULL)
        return;
    if (caminho[0] == '\0') {
        printf("Nenhum caminho informado.\n");
    } else if (strcmp(caminho, img->meta.nome) == 0) {
        /* Nunca sobrescreva o original: ele e a sua prova de comparacao. */
        printf("Por seguranca, nao sobrescrevo o arquivo original. Use outro nome.\n");
    } else if (salvar_bmp(img, caminho) == 0) {
        printf("Imagem salva em '%s'.\n", caminho);
    }
    free(caminho);
}

void executar_menu(void)
{
    Imagem *atual = NULL;
    int opcao;

    do {
        mostrar_menu(atual);

        char *entrada = ler_linha("Opcao: ");
        if (entrada == NULL) {                /* fim da entrada (Ctrl+D / Ctrl+Z) */
            opcao = 0;
        } else {
            char *fim;
            long valor = strtol(entrada, &fim, 10);
            opcao = (fim != entrada && *fim == '\0') ? (int)valor : -1;
            free(entrada);
        }

        switch (opcao) {
        case 0:
            break;
        case 1:
            abrir_imagem(&atual);
            break;
        case 2: case 3: case 4: case 5:
            if (atual == NULL) {
                printf("Abra uma imagem primeiro (opcao 1).\n");
            } else if (opcao == 2) {
                mostrar_info(atual);
            } else if (opcao == 3) {
                esconder_texto(atual);
            } else if (opcao == 4) {
                extrair_texto(atual);
            } else {
                salvar_imagem(atual);
            }
            break;
        default:
            printf("Opcao invalida.\n");
            break;
        }
    } while (opcao != 0);

    liberar_imagem(atual);
    printf("Ate logo.\n");
}
