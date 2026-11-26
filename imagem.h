#ifndef IMAGEM_H
#define IMAGEM_H

#include <stddef.h>

/* BMP guarda cada pixel na ordem Azul, Verde, Vermelho. Mantemos a mesma
 * ordem na struct para copiar sem trocar nada. */
typedef struct {
    unsigned char b, g, r;
} Pixel;

typedef struct {
    char nome[1024];      /* caminho de onde a imagem foi carregada (o Windows aceita
                           * caminhos longos; 1024 bytes cobre o uso normal) */
    int  bits_por_pixel;  /* 24 neste projeto */
} Metadados;

typedef struct {
    int        largura, altura;
    Metadados  meta;      /* struct aninhada */
    Pixel    **pixels;    /* matriz dinamica: pixels[y][x], y = 0 e o topo */
} Imagem;

/* ---- Memoria ---------------------------------------------------------- */
Imagem *criar_imagem(int largura, int altura);    /* NULL em caso de erro */
void    liberar_imagem(Imagem *img);              /* aceita NULL */
Imagem *clonar_imagem(const Imagem *origem);      /* copia profunda */

/* ---- Arquivos BMP 24 bits sem compressao ------------------------------ */
Imagem *carregar_bmp(const char *caminho);        /* NULL em caso de erro */
int     salvar_bmp(const Imagem *img, const char *caminho);  /* 0 ok, -1 erro */

/* ---- Acesso aos canais de cor -----------------------------------------
 * Os canais sao numerados na ORDEM VISUAL: de cima para baixo, da esquerda
 * para a direita, e dentro de cada pixel R, G, B. O indice vai de 0 ate
 * imagem_total_canais(img) - 1; o chamador garante que esta dentro. */
size_t         imagem_total_canais(const Imagem *img);
unsigned char *imagem_canal(const Imagem *img, size_t indice);

/* Compara duas imagens canal a canal. Devolve quantos canais diferem e
 * grava em *diferenca_max a maior diferenca absoluta. Devolve (size_t)-1
 * se as dimensoes forem diferentes. */
size_t imagem_comparar(const Imagem *a, const Imagem *b, int *diferenca_max);

#endif /* IMAGEM_H */
