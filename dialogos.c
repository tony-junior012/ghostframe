#include "dialogos.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
/* Este arquivo nao inclui raylib.h de proposito: windows.h e raylib declaram
 * nomes iguais (Rectangle, CloseWindow...) e nao podem ficar juntos. */
#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#include <wchar.h>

#define MAX_CAMINHO_W 32768     /* maior caminho que o Windows aceita, em UTF-16 */

/* Em pastas muito fundas o Windows devolve o nome abreviado, no estilo antigo
 * "FOTOGR~1.BMP". GetLongPathNameW traz o nome completo de volta; o prefixo
 * \\?\ e necessario porque o resultado pode passar de 260 caracteres. */
static void expandir_nome_curto(wchar_t *caminho)
{
    static wchar_t com_prefixo[MAX_CAMINHO_W + 4], completo[MAX_CAMINHO_W];
    if (wcschr(caminho, L'~') == NULL || caminho[1] != L':')
        return;                          /* nada abreviado, ou pasta de rede */
    wcscpy(com_prefixo, L"\\\\?\\");
    wcsncat(com_prefixo, caminho, MAX_CAMINHO_W - 1);
    DWORD n = GetLongPathNameW(com_prefixo, completo, MAX_CAMINHO_W);
    if (n > 4 && n < MAX_CAMINHO_W)      /* copia sem os 4 caracteres do prefixo */
        memcpy(caminho, completo + 4, ((size_t)n - 3) * sizeof *caminho);
}

/* Mostra a janela (abrir ou salvar) e converte a escolha para UTF-8. */
static ResultadoDialogo mostrar(void *janela, const char *titulo, const wchar_t *filtros,
                                const char *nome_sugerido, int salvar,
                                char *caminho, size_t capacidade)
{
    static wchar_t escolhido[MAX_CAMINHO_W];     /* static: grande demais para a pilha */
    wchar_t titulo_w[128] = L"";
    OPENFILENAMEW ofn;

    escolhido[0] = L'\0';
    MultiByteToWideChar(CP_UTF8, 0, titulo, -1, titulo_w, 127);
    if (nome_sugerido != NULL &&
        MultiByteToWideChar(CP_UTF8, 0, nome_sugerido, -1, escolhido, MAX_CAMINHO_W) == 0)
        escolhido[0] = L'\0';

    memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = (HWND)janela;
    ofn.lpstrFilter = filtros;
    ofn.lpstrFile = escolhido;
    ofn.nMaxFile = MAX_CAMINHO_W;
    ofn.lpstrTitle = titulo_w;
    /* NOCHANGEDIR: a janela nao pode trocar a pasta atual do programa, senao
     * "saida/" passaria a ser criada dentro da pasta visitada. */
    ofn.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY |
                (salvar ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (salvar)
        ofn.lpstrDefExt = L"bmp";                /* completa a extensao se faltar */

    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    BOOL ok = salvar ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    DWORD erro = ok ? 0 : CommDlgExtendedError();   /* 0 = o usuario cancelou */
    if (SUCCEEDED(com))
        CoUninitialize();

    if (!ok) {
        if (erro == 0)
            return DIALOGO_CANCELADO;
        fprintf(stderr, "Erro: a janela de arquivos do Windows falhou (codigo %lu). "
                        "Arraste o arquivo para a janela do programa.\n", (unsigned long)erro);
        return DIALOGO_ERRO;
    }
    expandir_nome_curto(escolhido);
    if (WideCharToMultiByte(CP_UTF8, 0, escolhido, -1, caminho, (int)capacidade, NULL, NULL) == 0) {
        fprintf(stderr, "Erro: o caminho do arquivo escolhido e longo demais.\n");
        return DIALOGO_ERRO;
    }
    return DIALOGO_OK;
}

ResultadoDialogo dialogo_abrir_arquivo(void *janela, const char *titulo, FiltroDialogo filtro,
                                       char *caminho, size_t capacidade)
{
    /* Pares "descricao\0padrao\0"; o texto termina com dois '\0'. */
    const wchar_t *filtros =
        filtro == FILTRO_BMP ? L"Imagens BMP (24 bits)\0*.bmp\0Todos os arquivos\0*.*\0"
      : filtro == FILTRO_CSV ? L"CSV: nome;email\0*.csv\0Todos os arquivos\0*.*\0"
                             : L"Todos os arquivos\0*.*\0";
    return mostrar(janela, titulo, filtros, NULL, 0, caminho, capacidade);
}

ResultadoDialogo dialogo_salvar_bmp(void *janela, const char *titulo, const char *nome_sugerido,
                                    char *caminho, size_t capacidade)
{
    return mostrar(janela, titulo, L"Imagens BMP\0*.bmp\0", nome_sugerido, 1, caminho, capacidade);
}

#else /* Linux e macOS: usa a biblioteca tinyfiledialogs (la os caminhos ja sao UTF-8) */
#include "externo/tinyfiledialogs.h"

static ResultadoDialogo guardar(const char *c, char *caminho, size_t capacidade)
{
    if (c == NULL)
        return DIALOGO_CANCELADO;
    if (strlen(c) >= capacidade) {
        fprintf(stderr, "Erro: o caminho do arquivo escolhido e longo demais.\n");
        return DIALOGO_ERRO;
    }
    snprintf(caminho, capacidade, "%s", c);
    return DIALOGO_OK;
}

ResultadoDialogo dialogo_abrir_arquivo(void *janela, const char *titulo, FiltroDialogo filtro,
                                       char *caminho, size_t capacidade)
{
    (void)janela;
    const char *padrao[1] = { filtro == FILTRO_CSV ? "*.csv" : "*.bmp" };
    int n = filtro == FILTRO_TODOS ? 0 : 1;
    return guardar(tinyfd_openFileDialog(titulo, "", n, n ? padrao : NULL, NULL, 0),
                   caminho, capacidade);
}

ResultadoDialogo dialogo_salvar_bmp(void *janela, const char *titulo, const char *nome_sugerido,
                                    char *caminho, size_t capacidade)
{
    (void)janela;
    const char *padrao[1] = { "*.bmp" };
    return guardar(tinyfd_saveFileDialog(titulo, nome_sugerido, 1, padrao, "Imagens BMP"),
                   caminho, capacidade);
}
#endif
