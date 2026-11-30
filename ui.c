#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ======================= fontes ======================================== */

/* A raylib "rasteriza" cada fonte num tamanho fixo. Carregamos varios tamanhos
 * e, na hora de desenhar, usamos o mais proximo: o texto fica nitido. */
#define N_TAM 8
static const int TAMANHOS[N_TAM] = { 12, 14, 16, 18, 22, 28, 40, 64 };
static Font fonte[EST_QTD][N_TAM];
static int  carregada[EST_QTD];          /* 1 = veio de arquivo (precisa UnloadFont) */
static int  fontes_do_sistema = 0;

/* Para cada estilo, uma lista de arquivos candidatos (Windows, Linux, macOS). */
static const char *const CAMINHOS[EST_QTD][5] = {
    [EST_NORMAL] = { "C:/Windows/Fonts/segoeui.ttf",
                     "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                     "/usr/share/fonts/TTF/DejaVuSans.ttf",
                     "/System/Library/Fonts/Supplemental/Arial.ttf", NULL },
    [EST_NEGRITO] = { "C:/Windows/Fonts/seguisb.ttf",          /* Segoe UI Semibold */
                      "C:/Windows/Fonts/segoeuib.ttf",
                      "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                      "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", NULL },
    [EST_TITULO] = { "C:/Windows/Fonts/bahnschrift.ttf",
                     "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf",
                     "/usr/share/fonts/TTF/DejaVuSansCondensed-Bold.ttf",
                     "C:/Windows/Fonts/segoeuib.ttf", NULL },
    [EST_MONO] = { "C:/Windows/Fonts/consola.ttf",
                   "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
                   "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
                   "/System/Library/Fonts/Menlo.ttc", NULL },
    [EST_MONO_NEGRITO] = { "C:/Windows/Fonts/consolab.ttf",
                           "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
                           "/usr/share/fonts/TTF/DejaVuSansMono-Bold.ttf",
                           "C:/Windows/Fonts/consola.ttf", NULL },
};

static const char *primeiro_existente(const char *const *lista)
{
    for (int i = 0; lista[i] != NULL; i++)
        if (FileExists(lista[i]))
            return lista[i];
    return NULL;
}

void ui_fontes_carregar(void)
{
    /* Letras: ASCII + Latin-1 (acentos do portugues) + alguns sinais tipograficos. */
    static int pontos[256 + 16];
    int n = 0;
    for (int c = 32; c < 256; c++)
        pontos[n++] = c;
    static const int extras[] = { 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D,
                                  0x2022, 0x2026, 0x2192, 0x2039, 0x203A, 0x2190 };
    for (size_t i = 0; i < sizeof extras / sizeof *extras; i++)
        pontos[n++] = extras[i];

    const char *normal = primeiro_existente(CAMINHOS[EST_NORMAL]);
    fontes_do_sistema = normal != NULL;

    for (int e = 0; e < EST_QTD; e++) {
        const char *arq = primeiro_existente(CAMINHOS[e]);
        if (arq == NULL)
            arq = normal;                         /* estilo ausente: usa o texto normal */
        carregada[e] = arq != NULL;
        for (int i = 0; i < N_TAM; i++) {
            if (arq != NULL) {
                fonte[e][i] = LoadFontEx(arq, TAMANHOS[i], pontos, n);
                SetTextureFilter(fonte[e][i].texture, TEXTURE_FILTER_BILINEAR);
            } else {
                fonte[e][i] = GetFontDefault();
            }
        }
    }
}

void ui_fontes_descarregar(void)
{
    for (int e = 0; e < EST_QTD; e++) {
        if (!carregada[e])
            continue;
        for (int i = 0; i < N_TAM; i++)
            UnloadFont(fonte[e][i]);
        carregada[e] = 0;
    }
    fontes_do_sistema = 0;
}

static Font escolher_fonte(int tamanho, int estilo)
{
    if (estilo < 0 || estilo >= EST_QTD)
        estilo = EST_NORMAL;
    int melhor = 0;
    for (int i = 0; i < N_TAM; i++)
        if (abs(TAMANHOS[i] - tamanho) < abs(TAMANHOS[melhor] - tamanho))
            melhor = i;
    return fonte[estilo][melhor];
}

static float espacamento(int tamanho)
{
    return fontes_do_sistema ? 0.0f : (float)tamanho / 10.0f;   /* a fonte pixelada pede espaco extra */
}

void ui_texto(float x, float y, const char *texto, int tamanho, Color cor, int estilo)
{
    DrawTextEx(escolher_fonte(tamanho, estilo), texto, (Vector2){ x, y }, (float)tamanho, espacamento(tamanho), cor);
}

float ui_largura(const char *texto, int tamanho, int estilo)
{
    return MeasureTextEx(escolher_fonte(tamanho, estilo), texto, (float)tamanho, espacamento(tamanho)).x;
}

void ui_texto_girado(float cx, float cy, const char *texto, int tamanho, Color cor, int estilo, float graus)
{
    Font f = escolher_fonte(tamanho, estilo);
    Vector2 med = MeasureTextEx(f, texto, (float)tamanho, espacamento(tamanho));
    DrawTextPro(f, texto, (Vector2){ cx, cy }, (Vector2){ med.x / 2, med.y / 2 }, graus,
                (float)tamanho, espacamento(tamanho), cor);
}

/* Desenha texto centralizado dentro de um retangulo. */
static void texto_centro(Rectangle r, const char *texto, int tamanho, Color cor, int estilo)
{
    float w = ui_largura(texto, tamanho, estilo);
    ui_texto(r.x + (r.width - w) / 2, r.y + (r.height - (float)tamanho) / 2 - 1, texto, tamanho, cor, estilo);
}

/* ======================= estado do quadro ============================== */

static int foco_atual = 0;          /* id do campo que recebe o teclado (0 = nenhum) */
static int clique = 0;              /* o botao esquerdo foi pressionado neste quadro? */
static int clique_usado = 0;        /* algum campo "pegou" esse clique? */
static int mao = 0;                 /* o mouse esta sobre algo clicavel? */
static int sobre_campo = 0;         /* o mouse esta sobre um campo de texto? */
static Vector2 mouse;

void campo_definir(CampoTexto *c, const char *texto)
{
    snprintf(c->texto, sizeof c->texto, "%s", texto);
}

static float t_escala = 1.0f, t_dx = 0.0f, t_dy = 0.0f;

void ui_definir_transformacao(float escala, float dx, float dy)
{
    t_escala = escala;
    t_dx = dx;
    t_dy = dy;
}

/* O recorte (scissor) trabalha em pixels da JANELA; convertemos do quadro logico. */
void ui_recorte_iniciar(float x, float y, float w, float h)
{
    BeginScissorMode((int)(x * t_escala + t_dx), (int)(y * t_escala + t_dy),
                     (int)(w * t_escala + 1), (int)(h * t_escala + 1));
}

void ui_recorte_terminar(void)
{
    EndScissorMode();
}

void ui_janela_abrir(const char *titulo)
{
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(UI_L, UI_A, titulo);
    int monitor_a = GetMonitorHeight(GetCurrentMonitor());
    if (monitor_a > 0 && monitor_a < UI_A + 120) {          /* notebook pequeno: reduz a janela */
        int a = monitor_a - 120;
        SetWindowSize(a * UI_L / UI_A, a);
        SetWindowPosition(40, 40);
    }
    SetWindowMinSize(640, 400);
}

/* Calcula a escala que faz o quadro 1280x800 caber na janela (sem distorcer),
 * centraliza, e ajusta o mouse para ele "falar" em coordenadas do quadro. */
void ui_escala_comecar(void)
{
    if (IsKeyPressed(KEY_F11))
        ToggleBorderlessWindowed();
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();
    float s = w / UI_L < h / UI_A ? w / UI_L : h / UI_A;
    float dx = (w - UI_L * s) / 2, dy = (h - UI_A * s) / 2;
    SetMouseOffset((int)-dx, (int)-dy);
    SetMouseScale(1.0f / s, 1.0f / s);
    ui_definir_transformacao(s, dx, dy);
    ClearBackground(COR_FUNDO);
    Camera2D cam = { { dx, dy }, { 0, 0 }, 0.0f, s };
    BeginMode2D(cam);
}

void ui_escala_terminar(void)
{
    EndMode2D();
}

void ui_inicio_quadro(void)
{
    mouse = GetMousePosition();
    clique = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    clique_usado = 0;
    mao = 0;
    sobre_campo = 0;
}

void ui_fim_quadro(void)
{
    if (clique && !clique_usado)
        foco_atual = 0;             /* clicou fora de qualquer campo: perde o foco */
    SetMouseCursor(sobre_campo ? MOUSE_CURSOR_IBEAM
                               : mao ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT);
}

static int mouse_em(Rectangle r)
{
    return CheckCollisionPointRec(mouse, r);
}

/* ======================= formas ======================================== */

void ui_caixa(Rectangle r, Color fundo, Color borda)
{
    DrawRectangleRec(r, fundo);
    DrawRectangleLinesEx(r, 1, borda);
}

void ui_cartao(Rectangle r)
{
    ui_caixa(r, COR_SUPERF, COR_BORDA);
}

void ui_regua(float x1, float y1, float x2, float y2)
{
    DrawLineEx((Vector2){ x1, y1 }, (Vector2){ x2, y2 }, 1.0f, COR_BORDA);
}

void ui_etiqueta(float x, float y, const char *texto)
{
    ui_texto(x, y, texto, 12, COR_SUAVE, EST_MONO_NEGRITO);
}

void ui_marcas_de_corte(Rectangle r, float t, Color cor)
{
    float g = 6;                                  /* folga entre a marca e a imagem */
    float x1 = r.x - g, y1 = r.y - g, x2 = r.x + r.width + g, y2 = r.y + r.height + g;
    DrawLineEx((Vector2){ x1 - t, r.y }, (Vector2){ x1, r.y }, 1.5f, cor);
    DrawLineEx((Vector2){ r.x, y1 - t }, (Vector2){ r.x, y1 }, 1.5f, cor);
    DrawLineEx((Vector2){ x2, r.y }, (Vector2){ x2 + t, r.y }, 1.5f, cor);
    DrawLineEx((Vector2){ r.x + r.width, y1 - t }, (Vector2){ r.x + r.width, y1 }, 1.5f, cor);
    DrawLineEx((Vector2){ x1 - t, r.y + r.height }, (Vector2){ x1, r.y + r.height }, 1.5f, cor);
    DrawLineEx((Vector2){ r.x, y2 }, (Vector2){ r.x, y2 + t }, 1.5f, cor);
    DrawLineEx((Vector2){ x2, r.y + r.height }, (Vector2){ x2 + t, r.y + r.height }, 1.5f, cor);
    DrawLineEx((Vector2){ r.x + r.width, y2 }, (Vector2){ r.x + r.width, y2 + t }, 1.5f, cor);
}

/* ======================= widgets ======================================= */

int ui_botao(Rectangle r, const char *rotulo, int estilo)
{
    int ativo = estilo != BTN_DESATIVADO;
    int sobre = ativo && mouse_em(r);
    if (sobre)
        mao = 1;

    if (estilo == BTN_PRIMARIO) {
        /* tinta cheia; ao passar o mouse, vira vermelho de carimbo */
        DrawRectangleRec(r, sobre ? COR_DESTAQUE : COR_TEXTO);
        texto_centro(r, rotulo, 16, COR_SUPERF, EST_NEGRITO);
    } else if (estilo == BTN_SECUNDARIO) {
        ui_caixa(r, sobre ? COR_SUPERF2 : COR_SUPERF, COR_TEXTO);
        texto_centro(r, rotulo, 16, COR_TEXTO, EST_NEGRITO);
    } else {
        ui_caixa(r, COR_FUNDO, COR_BORDA);
        texto_centro(r, rotulo, 16, COR_BORDA, EST_NEGRITO);
    }
    return sobre && clique;
}

int ui_segmento(Rectangle r, const char *const *rotulos, int n, int *selecionado)
{
    int mudou = 0;
    ui_regua(r.x, r.y + r.height, r.x + r.width, r.y + r.height);
    float x = r.x;
    for (int i = 0; i < n; i++) {
        float w = ui_largura(rotulos[i], 16, EST_NEGRITO) + 28;
        Rectangle item = { x, r.y, w, r.height };
        int sobre = mouse_em(item);
        int sel = *selecionado == i;
        if (sobre && !sel)
            mao = 1;
        Color cor = sel ? COR_TEXTO : (sobre ? COR_TEXTO : COR_SUAVE);
        texto_centro(item, rotulos[i], 16, cor, EST_NEGRITO);
        if (sel)
            DrawRectangle((int)(item.x + 8), (int)(r.y + r.height - 2), (int)(w - 16), 3, COR_DESTAQUE);
        if (sobre && clique && !sel) {
            *selecionado = i;
            mudou = 1;
        }
        x += w + 4;
    }
    return mudou;
}

int ui_item_menu(Rectangle r, const char *numero, const char *titulo, int selecionado)
{
    int sobre = mouse_em(r);
    if (sobre && !selecionado)
        mao = 1;
    if (selecionado) {
        DrawRectangleRec(r, COR_SUPERF);
        DrawRectangle((int)r.x, (int)r.y, 3, (int)r.height, COR_DESTAQUE);
    }
    float ty = r.y + (r.height - 22) / 2;
    ui_texto(r.x + 16, ty + 5, numero, 14, selecionado ? COR_DESTAQUE : COR_SUAVE, EST_MONO);
    ui_texto(r.x + 46, ty, titulo, 22, selecionado || sobre ? COR_TEXTO : COR_SUAVE, EST_TITULO);
    return sobre && clique;
}

void ui_chave(Rectangle r, const char *rotulo, const char *subtitulo, int *valor)
{
    int sobre = mouse_em(r);
    if (sobre) {
        mao = 1;
        if (clique)
            *valor = !*valor;
    }
    /* caixa de marcar: quadrado com um "v" desenhado com duas linhas */
    Rectangle q = { r.x, r.y + 3, 18, 18 };
    if (*valor) {
        DrawRectangleRec(q, COR_TEXTO);
        DrawLineEx((Vector2){ q.x + 4, q.y + 9 }, (Vector2){ q.x + 8, q.y + 13 }, 2.2f, COR_SUPERF);
        DrawLineEx((Vector2){ q.x + 8, q.y + 13 }, (Vector2){ q.x + 14, q.y + 5 }, 2.2f, COR_SUPERF);
    } else {
        ui_caixa(q, COR_SUPERF, sobre ? COR_TEXTO : COR_SUAVE);
    }
    ui_texto(r.x + 30, r.y + 2, rotulo, 16, COR_TEXTO, EST_NEGRITO);
    if (subtitulo != NULL)
        ui_texto(r.x + 30, r.y + 24, subtitulo, 14, COR_SUAVE, 0);
}

float ui_ficha(float x, float y, const char *texto, Color cor)
{
    float w = ui_largura(texto, 14, EST_MONO) + 16;
    Rectangle r = { x, y, w, 24 };
    DrawRectangleLinesEx(r, 1, cor);
    texto_centro(r, texto, 14, cor, EST_MONO);
    return w;
}

/* ---- campo de texto --------------------------------------------------- */

/* Tamanho em bytes do ultimo caractere UTF-8 do texto (1 a 4). */
static size_t tamanho_ultimo_caractere(const char *t, size_t n)
{
    size_t k = 1;
    while (k < n && ((unsigned char)t[n - k] & 0xC0) == 0x80)   /* byte de continuacao: 10xxxxxx */
        k++;
    return k;
}

static void acrescentar(CampoTexto *c, const char *bytes, size_t n)
{
    size_t len = strlen(c->texto);
    if (len + n < sizeof c->texto) {
        memcpy(c->texto + len, bytes, n);
        c->texto[len + n] = '\0';
    }
}

static void editar(CampoTexto *c)
{
    int cp;
    while ((cp = GetCharPressed()) > 0) {          /* fila de caracteres digitados (ja com acento) */
        if (cp < 32 || cp == 127)
            continue;
        int n = 0;
        const char *utf8 = CodepointToUTF8(cp, &n);
        acrescentar(c, utf8, (size_t)n);
    }

    int ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) {
        size_t len = strlen(c->texto);
        if (ctrl)
            c->texto[0] = '\0';                             /* Ctrl+Backspace limpa o campo */
        else if (len > 0)
            c->texto[len - tamanho_ultimo_caractere(c->texto, len)] = '\0';
    }
    if (ctrl && IsKeyPressed(KEY_V)) {
        const char *clip = GetClipboardText();
        if (clip != NULL) {
            for (const char *p = clip; *p != '\0'; p++) {
                char ch = (*p == '\n' || *p == '\r' || *p == '\t') ? ' ' : *p;
                acrescentar(c, &ch, 1);
            }
        }
    }
}

void ui_campo(int id, Rectangle r, CampoTexto *c, const char *dica)
{
    if (mouse_em(r)) {
        sobre_campo = 1;
        if (clique) {
            foco_atual = id;
            clique_usado = 1;
        }
    }
    int foco = foco_atual == id;
    if (foco)
        editar(c);

    DrawRectangleRec(r, COR_SUPERF);
    DrawRectangleLinesEx(r, foco ? 2.0f : 1.0f, foco ? COR_TEXTO : COR_BORDA);

    /* Texto exibido: bolinhas se for senha; mostra o FIM se nao couber. */
    char mostrado[UI_TAM_CAMPO * 2];
    if (c->mascarar) {
        size_t k = 0;
        for (const char *p = c->texto; *p != '\0' && k + 4 < sizeof mostrado; p++)
            if (((unsigned char)*p & 0xC0) != 0x80) {       /* conta so o 1o byte de cada caractere */
                mostrado[k++] = (char)0xE2;                 /* U+2022 (bolinha) em UTF-8 */
                mostrado[k++] = (char)0x80;
                mostrado[k++] = (char)0xA2;
            }
        mostrado[k] = '\0';
    } else {
        snprintf(mostrado, sizeof mostrado, "%s", c->texto);
    }
    const char *ini = mostrado;
    float largura_max = r.width - 28;
    while (*ini != '\0' && ui_largura(ini, 16, 0) > largura_max) {
        ini++;
        while (((unsigned char)*ini & 0xC0) == 0x80)
            ini++;
    }

    float ty = r.y + (r.height - 16) / 2 - 1;
    if (c->texto[0] == '\0' && !foco && dica != NULL) {
        ui_texto(r.x + 12, ty, dica, 16, COR_SUAVE, 0);
    } else {
        ui_texto(r.x + 12, ty, ini, 16, COR_TEXTO, 0);
        if (foco && ((int)(GetTime() * 2) % 2 == 0))
            DrawRectangle((int)(r.x + 12 + ui_largura(ini, 16, 0) + 2), (int)ty, 2, 18, COR_TEXTO);
    }
}

/* ---- texto com quebra de linha ---------------------------------------- */

/* Largura em pixels dos primeiros n bytes de um texto. */
static float largura_trecho(const char *texto, size_t n)
{
    char buf[UI_TAM_CAMPO * 2];
    if (n >= sizeof buf)
        n = sizeof buf - 1;
    memcpy(buf, texto, n);
    buf[n] = '\0';
    return ui_largura(buf, 16, 0);
}

/* Quantos bytes cabem em UMA linha de largura "max": acumula palavra por
 * palavra e para na quebra de linha ou quando a proxima palavra nao cabe. */
static size_t tamanho_linha(const char *ini, float max)
{
    size_t fim = 0, i = 0;
    for (;;) {
        size_t j = i;
        while (ini[j] != '\0' && ini[j] != '\n' && ini[j] != ' ')
            j++;
        if (largura_trecho(ini, j) > max)
            break;
        fim = j;
        if (ini[j] == '\0' || ini[j] == '\n')
            return fim;
        i = j + 1;
        if (ini[i] == '\0')
            return fim;
    }
    if (fim == 0) {                                         /* uma palavra maior que a linha: corta */
        size_t k = 0;
        while (ini[k] != '\0' && ini[k] != '\n') {
            size_t m = 1;
            while (((unsigned char)ini[k + m] & 0xC0) == 0x80)
                m++;
            if (k > 0 && largura_trecho(ini, k + m) > max)
                break;
            k += m;
        }
        return k;
    }
    return fim;
}

#define MAX_LINHAS 1024

void ui_texto_quebrado(Rectangle r, const char *texto, float *rolagem, Color cor)
{
    /* 1) Descobre onde cada linha comeca e quantos bytes ela tem. */
    static const char *inicio[MAX_LINHAS];
    static size_t tam[MAX_LINHAS];
    int linhas = 0;
    const char *p = texto;

    while (*p != '\0' && linhas < MAX_LINHAS) {
        size_t n = tamanho_linha(p, r.width - 8);
        inicio[linhas] = p;
        tam[linhas] = n;
        linhas++;
        p += n;
        if (*p == ' ' || *p == '\n')
            p++;                                            /* consome o separador */
    }

    /* 2) Rolagem com a roda do mouse. */
    float altura_linha = 23;
    float total = (float)linhas * altura_linha;
    float max_rolagem = total > r.height ? total - r.height : 0;
    if (CheckCollisionPointRec(mouse, r))
        *rolagem -= GetMouseWheelMove() * altura_linha * 2;
    if (*rolagem < 0)
        *rolagem = 0;
    if (*rolagem > max_rolagem)
        *rolagem = max_rolagem;

    /* 3) Desenha so o que cabe na caixa. */
    ui_recorte_iniciar(r.x, r.y, r.width, r.height);
    for (int i = 0; i < linhas; i++) {
        float y = r.y + (float)i * altura_linha - *rolagem;
        if (y + altura_linha < r.y || y > r.y + r.height)
            continue;
        char linha[UI_TAM_CAMPO * 2];
        size_t n = tam[i] < sizeof linha - 1 ? tam[i] : sizeof linha - 1;
        memcpy(linha, inicio[i], n);
        linha[n] = '\0';
        ui_texto(r.x, y, linha, 16, cor, 0);
    }
    ui_recorte_terminar();

    if (max_rolagem > 0) {                                  /* barra de rolagem */
        float h = r.height * r.height / total;
        float y = r.y + (r.height - h) * (*rolagem / max_rolagem);
        DrawRectangle((int)(r.x + r.width + 4), (int)y, 3, (int)h, COR_SUAVE);
    }
}

Texture2D ui_textura(const Imagem *img)
{
    Texture2D textura = { 0 };
    size_t n = imagem_total_canais(img);
    unsigned char *buf = malloc(n);
    if (buf == NULL)
        return textura;
    for (size_t i = 0; i < n; i++)
        buf[i] = *imagem_canal(img, i);

    Image im = { buf, img->largura, img->altura, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8 };
    textura = LoadTextureFromImage(im);
    free(buf);                                              /* a placa de video ja tem a copia */
    SetTextureFilter(textura, TEXTURE_FILTER_BILINEAR);
    return textura;
}
