#include "arquivo.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#define ENTRAR_PASTA(p) entrar_pasta_utf8(p)
#define CRIAR_PASTA(p) criar_pasta_utf8(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define ENTRAR_PASTA(p) chdir(p)
#define CRIAR_PASTA(p) mkdir((p), 0777)
#endif

#ifdef _WIN32
/* Converte texto UTF-8 em UTF-16 (o que as funcoes "W" do Windows esperam).
 * Devolve um vetor alocado com malloc (o chamador faz free) ou NULL. */
static wchar_t *utf8_para_wide(const char *texto)
{
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, texto, -1, NULL, 0);  /* so mede */
    if (n <= 0)
        return NULL;
    wchar_t *w = malloc((size_t)n * sizeof *w);
    if (w != NULL && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, texto, -1, w, n) <= 0) {
        free(w);
        w = NULL;
    }
    return w;
}

/* O Windows recusa caminhos com 260 caracteres ou mais (o antigo MAX_PATH),
 * a nao ser no formato "estendido": \\?\C:\pasta\arquivo (ou \\?\UNC\servidor\...
 * para pastas de rede). Esse formato exige caminho COMPLETO e com '\', entao
 * primeiro GetFullPathNameW completa e normaliza o caminho, e so depois, se ele
 * for longo, acrescentamos o prefixo. Devolve vetor alocado (free) ou NULL. */
static wchar_t *caminho_windows(const char *caminho_utf8)
{
    wchar_t *w = utf8_para_wide(caminho_utf8);
    if (w == NULL)
        return NULL;
    if (wcsncmp(w, L"\\\\?\\", 4) == 0)                 /* ja esta no formato estendido */
        return w;

    DWORD n = GetFullPathNameW(w, 0, NULL, NULL);       /* tamanho necessario, com o '\0' */
    wchar_t *completo = n > 0 ? malloc(((size_t)n + 8) * sizeof *completo) : NULL;
    if (completo == NULL || GetFullPathNameW(w, n, completo + 8, NULL) == 0) {
        free(completo);
        return w;                                       /* nao deu: tenta como veio */
    }
    free(w);

    wchar_t *c = completo + 8;                          /* 8 casas livres para o prefixo */
    if (wcslen(c) < MAX_PATH - 12) {                    /* curto: nao precisa de prefixo */
        memmove(completo, c, (wcslen(c) + 1) * sizeof *c);
        return completo;
    }
    if (c[0] == L'\\' && c[1] == L'\\') {               /* rede: \\srv\x -> \\?\UNC\srv\x */
        c -= 6;
        memcpy(c, L"\\\\?\\UNC", 7 * sizeof *c);        /* sobrescreve 6 casas + 1 das barras */
    } else {                                            /* disco: C:\x -> \\?\C:\x */
        c -= 4;
        memcpy(c, L"\\\\?\\", 4 * sizeof *c);
    }
    memmove(completo, c, (wcslen(c) + 1) * sizeof *c);
    return completo;
}

static int criar_pasta_utf8(const char *caminho)
{
    wchar_t *w = caminho_windows(caminho);
    if (w == NULL)
        return _mkdir(caminho);
    int r = _wmkdir(w);
    int erro = errno;                  /* free pode mudar errno; quem chama olha EEXIST */
    free(w);
    errno = erro;
    return r;
}

static int entrar_pasta_utf8(const char *caminho)
{
    wchar_t *w = utf8_para_wide(caminho);   /* a pasta atual nao aceita o formato \\?\ */
    if (w == NULL)
        return _chdir(caminho);
    int r = _wchdir(w);
    free(w);
    return r;
}

FILE *arquivo_abrir(const char *caminho, const char *modo)
{
    wchar_t *wcaminho = caminho_windows(caminho);
    wchar_t *wmodo = utf8_para_wide(modo);
    FILE *f;
    if (wcaminho != NULL && wmodo != NULL)
        f = _wfopen(wcaminho, wmodo);
    else
        f = fopen(caminho, modo);
    int erro = errno;                  /* preserva o motivo da falha para strerror(errno) */
    free(wcaminho);
    free(wmodo);
    errno = erro;
    return f;
}
#else
FILE *arquivo_abrir(const char *caminho, const char *modo)
{
    return fopen(caminho, modo);
}
#endif

unsigned char *arquivo_ler_tudo(const char *caminho, size_t limite, size_t *tamanho)
{
    FILE *f = arquivo_abrir(caminho, "rb");
    if (f == NULL) {
        fprintf(stderr, "Erro: nao foi possivel abrir '%s' (%s).\n", caminho, strerror(errno));
        return NULL;
    }

    unsigned char *dados = NULL;
    long tam = -1;

    if (fseek(f, 0, SEEK_END) == 0)
        tam = ftell(f);
    if (tam < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fprintf(stderr, "Erro: nao foi possivel medir '%s'.\n", caminho);
        fclose(f);
        return NULL;
    }
    if ((size_t)tam > limite) {
        fprintf(stderr, "Erro: '%s' tem %ld bytes; o maximo permitido e %zu.\n",
                caminho, tam, limite);
        fclose(f);
        return NULL;
    }

    dados = malloc((size_t)tam + 1);
    if (dados == NULL) {
        fprintf(stderr, "Erro: sem memoria para ler '%s'.\n", caminho);
        fclose(f);
        return NULL;
    }
    if (fread(dados, 1, (size_t)tam, f) != (size_t)tam) {
        fprintf(stderr, "Erro: falha ao ler '%s'.\n", caminho);
        free(dados);
        fclose(f);
        return NULL;
    }
    fclose(f);

    dados[tam] = '\0';
    if (tamanho != NULL)
        *tamanho = (size_t)tam;
    return dados;
}

int arquivo_gravar(const char *caminho, const unsigned char *dados, size_t n)
{
    FILE *f = arquivo_abrir(caminho, "wb");
    if (f == NULL) {
        fprintf(stderr, "Erro: nao foi possivel criar '%s' (%s).\n", caminho, strerror(errno));
        return -1;
    }
    size_t escrito = n > 0 ? fwrite(dados, 1, n, f) : 0;
    int fechou = fclose(f);          /* o fclose descarrega o buffer: confira o retorno */
    if (escrito != n || fechou != 0) {
        fprintf(stderr, "Erro: falha ao gravar '%s'.\n", caminho);
        return -1;
    }
    return 0;
}

int arquivo_existe(const char *caminho)
{
    FILE *f = arquivo_abrir(caminho, "rb");
    if (f == NULL)
        return 0;
    fclose(f);
    return 1;
}

const char *arquivo_nome_base(const char *caminho)
{
    const char *base = caminho;
    for (const char *p = caminho; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\')
            base = p + 1;
    }
    return base;
}

/* Compara sem diferenciar maiusculas de minusculas (so ASCII). */
static int igual_sem_caixa(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        char x = (*a >= 'a' && *a <= 'z') ? (char)(*a - 32) : *a;
        char y = (*b >= 'a' && *b <= 'z') ? (char)(*b - 32) : *b;
        if (x != y)
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static int nome_reservado_windows(const char *nome)
{
    static const char *fixos[] = { "CON", "PRN", "AUX", "NUL" };
    char raiz[16];
    size_t n = 0;

    while (nome[n] != '\0' && nome[n] != '.' && n < sizeof raiz - 1) {
        raiz[n] = nome[n];
        n++;
    }
    raiz[n] = '\0';
    if (nome[n] != '\0' && nome[n] != '.')
        return 0;                                   /* raiz mais longa que qualquer reservado */

    for (size_t i = 0; i < sizeof fixos / sizeof *fixos; i++)
        if (igual_sem_caixa(raiz, fixos[i]))
            return 1;
    if (n == 4 && raiz[3] >= '1' && raiz[3] <= '9' &&
        (igual_sem_caixa(raiz, "COM1") || igual_sem_caixa(raiz, "COM2") ||
         igual_sem_caixa(raiz, "COM3") || igual_sem_caixa(raiz, "COM4") ||
         igual_sem_caixa(raiz, "COM5") || igual_sem_caixa(raiz, "COM6") ||
         igual_sem_caixa(raiz, "COM7") || igual_sem_caixa(raiz, "COM8") ||
         igual_sem_caixa(raiz, "COM9") || igual_sem_caixa(raiz, "LPT1") ||
         igual_sem_caixa(raiz, "LPT2") || igual_sem_caixa(raiz, "LPT3") ||
         igual_sem_caixa(raiz, "LPT4") || igual_sem_caixa(raiz, "LPT5") ||
         igual_sem_caixa(raiz, "LPT6") || igual_sem_caixa(raiz, "LPT7") ||
         igual_sem_caixa(raiz, "LPT8") || igual_sem_caixa(raiz, "LPT9")))
        return 1;
    return 0;
}

void arquivo_sanitizar_nome(const char *entrada, char *saida, size_t capacidade)
{
    /* Letras sem acento para U+00C0..U+00FF (UTF-8: 0xC3 seguido de 0x80..0xBF).
     * Cada linha tem 16 letras. '_' marca simbolos que nao viram letra. */
    static const char mapa[] =
        "AAAAAAACEEEEIIII"
        "DNOOOOO_OUUUUY_s"
        "aaaaaaaceeeeiiii"
        "dnooooo_ouuuuy_y";
    size_t n = 0;

    if (capacidade == 0)
        return;
    if (entrada == NULL)
        entrada = "";

    for (const unsigned char *p = (const unsigned char *)entrada; *p != '\0' && n + 1 < capacidade; p++) {
        char c;
        if (*p == 0xC3 && p[1] >= 0x80 && p[1] <= 0xBF) {
            c = mapa[p[1] - 0x80];
            p++;                                    /* consumiu os 2 bytes do caractere */
        } else if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
                   (*p >= '0' && *p <= '9') || *p == '.' || *p == '-' || *p == '_') {
            c = (char)*p;
        } else {
            c = '_';
        }
        if ((c == '_' || c == '.') && n > 0 && saida[n - 1] == c)
            continue;                               /* nao repete "_" nem "." */
        saida[n++] = c;
    }
    saida[n] = '\0';

    /* Tira pontos do inicio (evita ".." e arquivos ocultos) e '.'/'_' do fim. */
    size_t ini = 0;
    while (saida[ini] == '.')
        ini++;
    if (ini > 0)
        memmove(saida, saida + ini, strlen(saida + ini) + 1);
    n = strlen(saida);
    while (n > 0 && (saida[n - 1] == '.' || saida[n - 1] == '_'))
        saida[--n] = '\0';

    if (n == 0) {
        snprintf(saida, capacidade, "%s", "arquivo");
        return;
    }
    if (nome_reservado_windows(saida) && n + 2 <= capacidade) {
        memmove(saida + 1, saida, n + 1);
        saida[0] = '_';
    }
}

int arquivo_remover(const char *caminho)
{
#ifdef _WIN32
    wchar_t *w = caminho_windows(caminho);
    if (w == NULL)
        return remove(caminho) == 0 ? 0 : -1;
    int ok = DeleteFileW(w) || RemoveDirectoryW(w);   /* arquivo ou pasta vazia */
    free(w);
    return ok ? 0 : -1;
#else
    return remove(caminho) == 0 ? 0 : -1;             /* remove() aceita os dois no POSIX */
#endif
}

int arquivo_criar_pasta(const char *caminho)
{
    if (caminho == NULL || caminho[0] == '\0')
        return -1;
    if (CRIAR_PASTA(caminho) == 0 || errno == EEXIST)
        return 0;
    fprintf(stderr, "Erro: nao foi possivel criar a pasta '%s' (%s).\n", caminho, strerror(errno));
    return -1;
}

void arquivo_caminho_livre(const char *pasta, const char *nome, char *destino, size_t capacidade)
{
    snprintf(destino, capacidade, "%s/%s", pasta, nome);
    for (int i = 1; i < 10000 && arquivo_existe(destino); i++)
        snprintf(destino, capacidade, "%s/%d_%s", pasta, i, nome);
}

int arquivo_entrar_pasta(const char *caminho)
{
    if (caminho == NULL || caminho[0] == '\0')
        return -1;
    return ENTRAR_PASTA(caminho) == 0 ? 0 : -1;
}

/* Pasta atual em UTF-8 (no Windows, via _wgetcwd, para acentos sairem certos). */
void arquivo_pasta_atual(char *destino, size_t capacidade)
{
    destino[0] = '\0';
#ifdef _WIN32
    wchar_t wide[1024];
    if (_wgetcwd(wide, 1024) != NULL)
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, destino, (int)capacidade, NULL, NULL);
#else
    if (getcwd(destino, capacidade) == NULL)
        destino[0] = '\0';
#endif
}

void arquivo_caminho_absoluto(const char *caminho, char *destino, size_t capacidade)
{
    snprintf(destino, capacidade, "%s", caminho);
#ifdef _WIN32
    wchar_t *w = utf8_para_wide(caminho);
    if (w == NULL)
        return;
    DWORD n = GetFullPathNameW(w, 0, NULL, NULL);          /* tamanho necessario */
    wchar_t *completo = n > 0 ? malloc((size_t)n * sizeof *completo) : NULL;
    if (completo != NULL && GetFullPathNameW(w, n, completo, NULL) > 0 &&
        WideCharToMultiByte(CP_UTF8, 0, completo, -1, destino, (int)capacidade, NULL, NULL) == 0)
        snprintf(destino, capacidade, "%s", caminho);       /* nao coube: fica como veio */
    free(completo);
    free(w);
#else
    if (caminho[0] != '/') {
        char atual[1024];
        arquivo_pasta_atual(atual, sizeof atual);
        while (caminho[0] == '.' && caminho[1] == '/')
            caminho += 2;
        snprintf(destino, capacidade, "%s/%s", atual, caminho);
    }
#endif
}

int arquivo_mesmo(const char *a, const char *b)
{
    char x[2048], y[2048];
    arquivo_caminho_absoluto(a, x, sizeof x);
    arquivo_caminho_absoluto(b, y, sizeof y);
#ifdef _WIN32
    wchar_t *wx = utf8_para_wide(x), *wy = utf8_para_wide(y);
    int igual = wx != NULL && wy != NULL ? CompareStringOrdinal(wx, -1, wy, -1, TRUE) == CSTR_EQUAL
                                         : strcmp(x, y) == 0;
    free(wx);
    free(wy);
    return igual;
#else
    return strcmp(x, y) == 0;
#endif
}
