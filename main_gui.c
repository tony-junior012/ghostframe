#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arquivo.h"
#include "gui.h"
#include "raiz.h"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>   /* CommandLineToArgvW */

/* No Windows, o argv do main chega na codificacao antiga do sistema (CP1252),
 * nao em UTF-8: um caminho com "periodo" acentuado chegaria "estragado" para
 * o resto do programa, que trabalha em UTF-8. Pedimos ao Windows a linha de
 * comando em UTF-16 e convertemos o argumento i para UTF-8 (malloc; free). */
static char *argumento_utf8(int i)
{
    int n = 0;
    wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &n);
    char *texto = NULL;
    if (wargv != NULL && i < n) {
        int tam = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, NULL, 0, NULL, NULL);
        texto = tam > 0 ? malloc((size_t)tam) : NULL;
        if (texto != NULL)
            WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, texto, tam, NULL, NULL);
    }
    LocalFree(wargv);
    return texto;
}
#endif

/* Uso:  ghostframe_gui [imagem.bmp] */
int main(int argc, char **argv)
{
    int indice_imagem = 0;
    for (int i = 1; i < argc; i++) {
        indice_imagem = i;              /* o ultimo argumento e a imagem a abrir */
    }

    char *imagem = NULL;
    if (indice_imagem > 0) {
#ifdef _WIN32
        imagem = argumento_utf8(indice_imagem);
#endif
        if (imagem == NULL) {                     /* Linux/macOS: argv ja e UTF-8 */
            size_t n = strlen(argv[indice_imagem]) + 1;
            imagem = malloc(n);
            if (imagem != NULL)
                memcpy(imagem, argv[indice_imagem], n);
            else
                fprintf(stderr, "Erro: sem memoria para o caminho da imagem.\n");
        }
    }
    /* O caminho recebido pode ser relativo: guardamos o caminho completo e so
     * entao entramos na pasta do projeto. Assim "saida/" fica sempre no mesmo
     * lugar, mesmo abrindo uma imagem arrastada sobre o .exe. */
    static char completa[4096];
    if (imagem != NULL)
        arquivo_caminho_absoluto(imagem, completa, sizeof completa);
    raiz_ajustar();
    int r = gui_executar(imagem != NULL ? completa : NULL);
    free(imagem);
    return r;
}
