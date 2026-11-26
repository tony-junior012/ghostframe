#include "imagem.h"
#include "arquivo.h"
#include "bits.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAM_CABECALHO_BMP 54   /* 14 (arquivo) + 40 (informacoes) */
#define TAM_DIB_MINIMO    40

/* Cada linha do BMP ocupa um multiplo de 4 bytes. Ex.: largura 5 -> 15
 * bytes de pixels + 1 de preenchimento = 16. */
static size_t bytes_por_linha(int largura)
{
    return (((size_t)largura * 3 + 3) / 4) * 4;
}

/* ======================= Memoria ======================================= */

Imagem *criar_imagem(int largura, int altura)
{
    if (largura <= 0 || altura <= 0) {
        fprintf(stderr, "Erro: dimensoes invalidas (%d x %d).\n", largura, altura);
        return NULL;
    }

    /* calloc zera tudo: o vetor de linhas comeca todo NULL, o que deixa
     * liberar_imagem() segura mesmo se uma alocacao falhar no meio. */
    Imagem *img = calloc(1, sizeof *img);
    if (img == NULL) {
        fprintf(stderr, "Erro: sem memoria para a imagem.\n");
        return NULL;
    }
    img->largura = largura;
    img->altura = altura;
    img->meta.bits_por_pixel = 24;

    img->pixels = calloc((size_t)altura, sizeof *img->pixels);
    if (img->pixels == NULL) {
        fprintf(stderr, "Erro: sem memoria para as linhas da imagem.\n");
        free(img);
        return NULL;
    }

    for (int y = 0; y < altura; y++) {
        img->pixels[y] = calloc((size_t)largura, sizeof **img->pixels);
        if (img->pixels[y] == NULL) {
            fprintf(stderr, "Erro: sem memoria na linha %d da imagem.\n", y);
            liberar_imagem(img);  /* libera as linhas ja criadas */
            return NULL;
        }
    }
    return img;
}

void liberar_imagem(Imagem *img)
{
    if (img == NULL)
        return;

    if (img->pixels != NULL) {
        for (int y = 0; y < img->altura; y++)
            free(img->pixels[y]);   /* free(NULL) e permitido */
        free(img->pixels);          /* depois o vetor de ponteiros */
    }
    free(img);                      /* por ultimo a struct */
}

Imagem *clonar_imagem(const Imagem *origem)
{
    if (origem == NULL)
        return NULL;

    Imagem *copia = criar_imagem(origem->largura, origem->altura);
    if (copia == NULL)
        return NULL;

    copia->meta = origem->meta;     /* struct por valor: copia os campos */
    for (int y = 0; y < origem->altura; y++)
        memcpy(copia->pixels[y], origem->pixels[y],
               (size_t)origem->largura * sizeof(Pixel));
    return copia;
}

/* ======================= Canais ======================================== */

size_t imagem_total_canais(const Imagem *img)
{
    return (size_t)img->largura * (size_t)img->altura * 3;
}

unsigned char *imagem_canal(const Imagem *img, size_t indice)
{
    size_t numero_pixel = indice / 3;
    size_t canal = indice % 3;
    size_t y = numero_pixel / (size_t)img->largura;
    size_t x = numero_pixel % (size_t)img->largura;

    /* "const Imagem *" protege os campos da struct, mas nao o que o
     * ponteiro "pixels" aponta; por isso devolver unsigned char * compila. */
    Pixel *p = &img->pixels[y][x];

    switch (canal) {
    case 0:  return &p->r;
    case 1:  return &p->g;
    default: return &p->b;
    }
}

size_t imagem_comparar(const Imagem *a, const Imagem *b, int *diferenca_max)
{
    if (diferenca_max != NULL)
        *diferenca_max = 0;
    if (a->largura != b->largura || a->altura != b->altura)
        return (size_t)-1;

    size_t diferentes = 0;
    size_t total = imagem_total_canais(a);
    for (size_t i = 0; i < total; i++) {
        int d = (int)*imagem_canal(a, i) - (int)*imagem_canal(b, i);
        if (d < 0)
            d = -d;
        if (d != 0) {
            diferentes++;
            if (diferenca_max != NULL && d > *diferenca_max)
                *diferenca_max = d;
        }
    }
    return diferentes;
}

/* ======================= BMP: leitura ================================== */

/* Trabalha com o arquivo ja aberto. Quem abre (carregar_bmp) tambem fecha,
 * entao o fclose acontece em TODOS os caminhos, inclusive nos de erro. */
static Imagem *ler_bmp_aberto(FILE *f, const char *caminho)
{
    unsigned char cab[TAM_CABECALHO_BMP];

    if (fread(cab, 1, sizeof cab, f) != sizeof cab) {
        fprintf(stderr, "Erro: '%s' e pequeno demais para ser um BMP.\n", caminho);
        return NULL;
    }
    if (cab[0] != 'B' || cab[1] != 'M') {
        fprintf(stderr, "Erro: '%s' nao e um BMP (falta a assinatura 'BM').\n", caminho);
        return NULL;
    }

    uint32_t offset_pixels = ler_u32_le(cab + 10);
    uint32_t tam_dib       = ler_u32_le(cab + 14);
    int32_t  largura       = ler_i32_le(cab + 18);
    int32_t  altura_bruta  = ler_i32_le(cab + 22);
    uint16_t bpp           = ler_u16_le(cab + 28);
    uint32_t compressao    = ler_u32_le(cab + 30);

    if (tam_dib < TAM_DIB_MINIMO) {
        fprintf(stderr, "Erro: cabecalho BMP antigo ou invalido em '%s'.\n", caminho);
        return NULL;
    }
    if (bpp != 24) {
        fprintf(stderr, "Erro: '%s' tem %u bits por pixel; so aceito 24.\n", caminho, (unsigned)bpp);
        return NULL;
    }
    if (compressao != 0) {
        fprintf(stderr, "Erro: '%s' usa compressao; so aceito BMP sem compressao.\n", caminho);
        return NULL;
    }
    if (largura <= 0 || altura_bruta == 0 || altura_bruta == INT32_MIN) {
        fprintf(stderr, "Erro: dimensoes invalidas no cabecalho de '%s'.\n", caminho);
        return NULL;
    }

    /* Altura positiva = linhas gravadas de baixo para cima (o normal).
     * Altura negativa = de cima para baixo (raro, mas permitido). */
    int de_cima_para_baixo = altura_bruta < 0;
    int32_t altura = de_cima_para_baixo ? -altura_bruta : altura_bruta;
    size_t linha = bytes_por_linha((int)largura);

    /* O arquivo precisa ter bytes suficientes: isso impede que um
     * cabecalho mentiroso nos faca alocar gigabytes. */
    unsigned long long necessario =
        (unsigned long long)offset_pixels + (unsigned long long)linha * (unsigned long long)altura;
    if (fseek(f, 0, SEEK_END) != 0) {
        fprintf(stderr, "Erro: nao foi possivel medir '%s'.\n", caminho);
        return NULL;
    }
    long tam_arquivo = ftell(f);
    if (tam_arquivo < 0 || (unsigned long long)tam_arquivo < necessario) {
        fprintf(stderr, "Erro: '%s' esta truncado ou o cabecalho e inconsistente.\n", caminho);
        return NULL;
    }
    if (fseek(f, (long)offset_pixels, SEEK_SET) != 0) {
        fprintf(stderr, "Erro: nao foi possivel chegar aos pixels de '%s'.\n", caminho);
        return NULL;
    }

    Imagem *img = criar_imagem((int)largura, (int)altura);
    if (img == NULL)
        return NULL;
    snprintf(img->meta.nome, sizeof img->meta.nome, "%s", caminho);

    unsigned char *buf = malloc(linha);
    if (buf == NULL) {
        fprintf(stderr, "Erro: sem memoria para ler '%s'.\n", caminho);
        liberar_imagem(img);
        return NULL;
    }

    for (int i = 0; i < (int)altura; i++) {
        if (fread(buf, 1, linha, f) != linha) {
            fprintf(stderr, "Erro: falha ao ler a linha %d de '%s'.\n", i, caminho);
            free(buf);
            liberar_imagem(img);
            return NULL;
        }
        /* i-esima linha NO ARQUIVO -> linha visual y. */
        int y = de_cima_para_baixo ? i : (int)altura - 1 - i;
        Pixel *destino = img->pixels[y];
        for (int x = 0; x < (int)largura; x++) {
            const unsigned char *origem = buf + (size_t)x * 3;
            destino[x].b = origem[0];
            destino[x].g = origem[1];
            destino[x].r = origem[2];
        }
        /* Os bytes de preenchimento no fim de buf sao simplesmente ignorados. */
    }

    free(buf);
    return img;
}

Imagem *carregar_bmp(const char *caminho)
{
    FILE *f = arquivo_abrir(caminho, "rb");   /* "rb": binario, sem traducao de \n */
    if (f == NULL) {
        fprintf(stderr, "Erro: nao foi possivel abrir '%s' (%s).\n", caminho, strerror(errno));
        return NULL;
    }
    Imagem *img = ler_bmp_aberto(f, caminho);
    fclose(f);
    return img;
}

/* ======================= BMP: escrita ================================== */

static int escrever_bmp_aberto(FILE *f, const Imagem *img)
{
    size_t linha = bytes_por_linha(img->largura);
    uint32_t tam_dados = (uint32_t)(linha * (size_t)img->altura);

    unsigned char cab[TAM_CABECALHO_BMP];
    memset(cab, 0, sizeof cab);
    cab[0] = 'B';
    cab[1] = 'M';
    escrever_u32_le(cab + 2, TAM_CABECALHO_BMP + tam_dados);  /* tamanho do arquivo */
    escrever_u32_le(cab + 10, TAM_CABECALHO_BMP);             /* onde comecam os pixels */
    escrever_u32_le(cab + 14, TAM_DIB_MINIMO);                /* tamanho do 2o cabecalho */
    escrever_u32_le(cab + 18, (uint32_t)img->largura);
    escrever_u32_le(cab + 22, (uint32_t)img->altura);         /* positivo: de baixo p/ cima */
    escrever_u16_le(cab + 26, 1);                             /* planos */
    escrever_u16_le(cab + 28, 24);                            /* bits por pixel */
    escrever_u32_le(cab + 34, tam_dados);
    escrever_u32_le(cab + 38, 2835);                          /* ~72 DPI */
    escrever_u32_le(cab + 42, 2835);

    if (fwrite(cab, 1, sizeof cab, f) != sizeof cab)
        return 0;

    /* calloc: os bytes de preenchimento ja ficam zerados e nunca sao
     * sobrescritos (so mexemos nos primeiros largura*3 bytes). */
    unsigned char *buf = calloc(linha, 1);
    if (buf == NULL) {
        fprintf(stderr, "Erro: sem memoria para gravar a imagem.\n");
        return 0;
    }

    int ok = 1;
    for (int i = 0; i < img->altura && ok; i++) {
        const Pixel *origem = img->pixels[img->altura - 1 - i];  /* ultima linha primeiro */
        for (int x = 0; x < img->largura; x++) {
            unsigned char *destino = buf + (size_t)x * 3;
            destino[0] = origem[x].b;
            destino[1] = origem[x].g;
            destino[2] = origem[x].r;
        }
        ok = fwrite(buf, 1, linha, f) == linha;
    }
    free(buf);
    return ok;
}

int salvar_bmp(const Imagem *img, const char *caminho)
{
    if (img == NULL || img->pixels == NULL) {
        fprintf(stderr, "Erro: nao ha imagem para salvar.\n");
        return -1;
    }
    FILE *f = arquivo_abrir(caminho, "wb");
    if (f == NULL) {
        fprintf(stderr, "Erro: nao foi possivel criar '%s' (%s).\n", caminho, strerror(errno));
        return -1;
    }
    int ok = escrever_bmp_aberto(f, img);
    /* fclose tambem pode falhar (descarrega o buffer): confira o retorno. */
    if (fclose(f) != 0)
        ok = 0;
    if (!ok) {
        fprintf(stderr, "Erro: falha ao gravar '%s'.\n", caminho);
        return -1;
    }
    return 0;
}
