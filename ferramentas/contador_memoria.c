/* Implementacao do contador. Este arquivo NAO inclui contador_memoria.h:
 * ele precisa chamar o malloc, o free e o fopen de verdade. */
#include <stdlib.h>
#include <stdio.h>
#ifdef _WIN32
#include <wchar.h>
#endif

static long alocacoes, liberacoes;        /* malloc/calloc/realloc bem-sucedidos, e free de ponteiro nao nulo */
static long redimensionadas;              /* realloc que aumentou um bloco que ja existia */
static long abertos, fechados;            /* fopen bem-sucedidos e fclose */

static void relatorio(void)
{
    fprintf(stderr, "\n[contador] pedidos de memoria: %ld | devolvidos (free): %ld | sem devolver: %ld"
                    " (mais %ld realloc de blocos ja existentes)\n",
            alocacoes, liberacoes, alocacoes - liberacoes, redimensionadas);
    fprintf(stderr, "[contador] arquivos abertos: %ld | fechados: %ld | sem fechar: %ld\n",
            abertos, fechados, abertos - fechados);
}

static void iniciar(void)
{
    static int feito;
    if (!feito) {
        feito = 1;
        atexit(relatorio);
    }
}

void *cm_malloc(size_t n)
{
    iniciar();
    void *p = malloc(n);
    if (p != NULL)
        alocacoes++;
    return p;
}

void *cm_calloc(size_t quantidade, size_t tamanho)
{
    iniciar();
    void *p = calloc(quantidade, tamanho);
    if (p != NULL)
        alocacoes++;
    return p;
}

void *cm_realloc(void *antigo, size_t n)
{
    iniciar();
    void *p = realloc(antigo, n);
    if (p != NULL) {
        if (antigo == NULL)
            alocacoes++;                 /* realloc(NULL, n) equivale a malloc */
        else
            redimensionadas++;           /* o bloco continua sendo um so: um free devolve */
    }
    return p;
}

void cm_free(void *p)
{
    if (p != NULL)
        liberacoes++;
    free(p);
}

FILE *cm_fopen(const char *caminho, const char *modo)
{
    iniciar();
    FILE *f = fopen(caminho, modo);
    if (f != NULL)
        abertos++;
    return f;
}

#ifdef _WIN32
FILE *cm_wfopen(const wchar_t *caminho, const wchar_t *modo)
{
    iniciar();
    FILE *f = _wfopen(caminho, modo);
    if (f != NULL)
        abertos++;
    return f;
}
#endif

int cm_fclose(FILE *f)
{
    if (f != NULL)
        fechados++;
    return fclose(f);
}
