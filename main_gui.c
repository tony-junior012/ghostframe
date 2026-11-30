#include <stdlib.h>
#include <string.h>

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

/* Uso:  ghostframe_gui [--sem-abertura] [imagem.bmp] */
int main(int argc, char **argv)
{
    int abertura = 1;
    int indice_imagem = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--sem-abertura") == 0)
            abertura = 0;
        else
            indice_imagem = i;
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
        }
    }
    if (imagem == NULL)
        raiz_ajustar();          /* trabalha na pasta do projeto, nao em cmake-build-debug */
    int r = gui_executar(abertura, imagem);
    free(imagem);
    return r;
}
