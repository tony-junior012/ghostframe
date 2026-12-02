#ifndef CONTADOR_MEMORIA_H
#define CONTADOR_MEMORIA_H

/* Contador de memoria e de arquivos, usado SO na compilacao dos testes
 * (nao faz parte do ghostframe.exe nem do ghostframe_gui.exe).
 *
 * Como funciona: este arquivo e incluido a forca em todos os .c (gcc -include)
 * e troca, com macros, cada chamada de malloc, calloc, realloc, free, fopen e
 * fclose por uma versao que conta. No fim da execucao, contador_memoria.c
 * imprime quantas vezes cada uma foi chamada. Se alocacoes e free forem iguais,
 * e aberturas e fclose tambem, nada vazou.
 *
 * Existe porque o Valgrind, que faz isso no Linux, nao roda no Windows.
 * Uso: make contagem */

#include <stdlib.h>
#include <stdio.h>
#ifdef _WIN32
#include <wchar.h>
FILE *cm_wfopen(const wchar_t *caminho, const wchar_t *modo);
#define _wfopen cm_wfopen
#endif

void *cm_malloc(size_t n);
void *cm_calloc(size_t quantidade, size_t tamanho);
void *cm_realloc(void *p, size_t n);
void  cm_free(void *p);
FILE *cm_fopen(const char *caminho, const char *modo);
int   cm_fclose(FILE *f);

#define malloc  cm_malloc
#define calloc  cm_calloc
#define realloc cm_realloc
#define free    cm_free
#define fopen   cm_fopen
#define fclose  cm_fclose

#endif
