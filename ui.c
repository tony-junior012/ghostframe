#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ======================= escala ======================================== */

/* Tamanho de referencia: numa janela deste tamanho (em pixels), 1 unidade
 * logica = 1 pixel. Janela maior => escala maior => texto e botoes maiores. */
#define REF_L 1100.0f
#define REF_A  720.0f
/* Area logica minima: abaixo disso a escala diminui para tudo continuar cabendo. */
#define MIN_L  900.0f
#define MIN_A  620.0f

static float t_escala = 1.0f;        /* pixels por unidade logica */
static float zoom = 1.0f;            /* ajuste do usuario (Ctrl + / Ctrl -) */
static float area_l = REF_L, area_a = REF_A;

float ui_L(void) { return area_l; }
float ui_A(void) { return area_a; }
float ui_escala(void) { return t_escala; }

/* ======================= fontes ======================================== */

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
    [EST_TITULO] = { "C:/Windows/Fonts/seguisb.ttf",
                     "C:/Windows/Fonts/segoeuib.ttf",
                     "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                     "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", NULL },
    [EST_MONO] = { "C:/Windows/Fonts/consola.ttf",
                   "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
                   "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
                   "/System/Library/Fonts/Menlo.ttc", NULL },
    [EST_MONO_NEGRITO] = { "C:/Windows/Fonts/consolab.ttf",
                           "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
                           "/usr/share/fonts/TTF/DejaVuSansMono-Bold.ttf",
                           "C:/Windows/Fonts/consola.ttf", NULL },
};

static const char *arquivo_fonte[EST_QTD];   /* arquivo escolhido para cada estilo */
static int fontes_do_sistema = 0;
static int pontos[256 + 16], n_pontos = 0;  /* caracteres que entram em cada fonte */

/* Cache: cada (estilo, tamanho em pixels) e gerado uma vez e reaproveitado.
 * Gerar no tamanho exato evita texto borrado ao ampliar ou reduzir. */
#define MAX_CACHE 96
typedef struct {
    int  estilo, px;
    Font fonte;
} FonteCache;
static FonteCache cache[MAX_CACHE];
static int n_cache = 0;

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
    n_pontos = 0;
    for (int c = 32; c < 256; c++)
        pontos[n_pontos++] = c;
    static const int extras[] = { 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D,
                                  0x2022, 0x2026, 0x2192, 0x2039, 0x203A, 0x2190, 0x2212 };
    for (size_t i = 0; i < sizeof extras / sizeof *extras; i++)
        pontos[n_pontos++] = extras[i];

    const char *normal = primeiro_existente(CAMINHOS[EST_NORMAL]);
    fontes_do_sistema = normal != NULL;
    for (int e = 0; e < EST_QTD; e++) {
        arquivo_fonte[e] = primeiro_existente(CAMINHOS[e]);
        if (arquivo_fonte[e] == NULL)
            arquivo_fonte[e] = normal;               /* estilo ausente: usa o texto normal */
    }
}

static void esvaziar_cache(void)
{
    for (int i = 0; i < n_cache; i++)
        UnloadFont(cache[i].fonte);
    n_cache = 0;
}

void ui_fontes_descarregar(void)
{
    esvaziar_cache();
    fontes_do_sistema = 0;
}

/* Fonte para um texto de "tamanho" unidades logicas: o tamanho em pixels na
 * tela e tamanho x escala. Procura no cache; se nao houver, gera (enquanto
 * houver espaco) ou usa o tamanho mais proximo ja gerado. */
static Font escolher_fonte(int tamanho, int estilo)
{
    if (!fontes_do_sistema)
        return GetFontDefault();
    if (estilo < 0 || estilo >= EST_QTD)
        estilo = EST_NORMAL;
    int px = (int)lroundf((float)tamanho * t_escala);
    if (px < 8)
        px = 8;
    if (px > 160)
        px = 160;

    int melhor = -1;
    for (int i = 0; i < n_cache; i++) {
        if (cache[i].estilo != estilo)
            continue;
        if (cache[i].px == px)
            return cache[i].fonte;
        if (melhor < 0 || abs(cache[i].px - px) < abs(cache[melhor].px - px))
            melhor = i;
    }
    if (n_cache < MAX_CACHE) {
        Font f = LoadFontEx(arquivo_fonte[estilo], px, pontos, n_pontos);
        if (f.texture.id != 0) {
            SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
            cache[n_cache].estilo = estilo;
            cache[n_cache].px = px;
            cache[n_cache].fonte = f;
            return cache[n_cache++].fonte;
        }
    }
    return melhor >= 0 ? cache[melhor].fonte : GetFontDefault();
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

/* Desenha texto centralizado dentro de um retangulo. */
static void texto_centro(Rectangle r, const char *texto, int tamanho, Color cor, int estilo)
{
    float w = ui_largura(texto, tamanho, estilo);
    ui_texto(r.x + (r.width - w) / 2, r.y + (r.height - (float)tamanho * 1.33f) / 2, texto, tamanho, cor, estilo);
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

/* O recorte (scissor) trabalha em pixels da JANELA; convertemos do quadro logico. */
void ui_recorte_iniciar(float x, float y, float w, float h)
{
    BeginScissorMode((int)(x * t_escala), (int)(y * t_escala),
                     (int)(w * t_escala + 1), (int)(h * t_escala + 1));
}

void ui_recorte_terminar(void)
{
    EndScissorMode();
}

void ui_janela_abrir(const char *titulo)
{
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow((int)REF_L, (int)REF_A, titulo);

    /* Comeca ocupando boa parte da tela, centralizada (a escala acompanha). */
    int m = GetCurrentMonitor();
    int mw = GetMonitorWidth(m), mh = GetMonitorHeight(m);
    if (mw > 0 && mh > 0) {
        int w = (int)((float)mw * 0.86f), h = (int)((float)mh * 0.82f);
        SetWindowSize(w, h);
        SetWindowPosition((mw - w) / 2, (mh - h) / 2);
    }
    SetWindowMinSize(800, 520);
}

/* Teclas de zoom: Ctrl + aumenta, Ctrl - diminui, Ctrl 0 volta ao normal. */
static void tratar_zoom(void)
{
    int ctrl = (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) &&
               !IsKeyDown(KEY_RIGHT_ALT);          /* AltGr nao e Ctrl */
    if (!ctrl)
        return;
    if (IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD))
        zoom *= 1.1f;
    if (IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT))
        zoom /= 1.1f;
    if (IsKeyPressed(KEY_ZERO) || IsKeyPressed(KEY_KP_0))
        zoom = 1.0f;
    if (zoom < 0.7f)
        zoom = 0.7f;
    if (zoom > 1.8f)
        zoom = 1.8f;
}

/* Calcula a escala do quadro e prepara a camera. A escala nasce do tamanho da
 * janela (comparado com REF_L x REF_A), recebe o zoom do usuario e, por fim,
 * e limitada para que a area logica nunca fique menor que MIN_L x MIN_A. */
void ui_escala_comecar(void)
{
    if (IsKeyPressed(KEY_F11))
        ToggleBorderlessWindowed();
    tratar_zoom();

    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();
    if (w <= 0 || h <= 0) {                    /* janela minimizada */
        w = REF_L;
        h = REF_A;
    }
    float s = fminf(w / REF_L, h / REF_A);
    if (s < 0.75f)
        s = 0.75f;                                      /* nunca encolhe demais o texto */
    s *= zoom;
    s = fminf(s, fminf(w / MIN_L, h / MIN_A));          /* mas o layout precisa caber */

    if (fabsf(s - t_escala) > 0.001f)
        esvaziar_cache();          /* feito antes de desenhar: nada em uso */
    t_escala = s;
    area_l = w / s;
    area_a = h / s;
    SetMouseOffset(0, 0);
    SetMouseScale(1.0f / s, 1.0f / s);                  /* mouse em unidades logicas */
    ClearBackground(COR_FUNDO);
    Camera2D cam = { { 0, 0 }, { 0, 0 }, 0.0f, s };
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

/* A raylib quer o arredondamento como fracao do menor lado; aqui o passamos
 * em unidades (ex.: raio 8). */
static float arredondamento(Rectangle r, float raio)
{
    float menor = r.width < r.height ? r.width : r.height;
    if (menor <= 0)
        return 0;
    float k = 2 * raio / menor;
    return k > 1 ? 1 : k;
}

void ui_caixa(Rectangle r, float raio, Color fundo, Color borda)
{
    float k = arredondamento(r, raio);
    DrawRectangleRounded(r, k, 8, fundo);
    if (borda.a > 0)
        DrawRectangleRoundedLinesEx(r, k, 8, 1.0f, borda);
}

void ui_cartao(Rectangle r)
{
    ui_caixa(r, 10, COR_SUPERF, COR_BORDA);
}

void ui_regua(float x1, float y1, float x2, float y2)
{
    DrawLineEx((Vector2){ x1, y1 }, (Vector2){ x2, y2 }, 1.0f, COR_BORDA);
}

void ui_etiqueta(float x, float y, const char *texto)
{
    ui_texto(x, y, texto, 15, COR_SUAVE, EST_NEGRITO);
}

/* ======================= widgets ======================================= */

int ui_botao(Rectangle r, const char *rotulo, int estilo)
{
    int ativo = estilo != BTN_DESATIVADO;
    int sobre = ativo && mouse_em(r);
    if (sobre)
        mao = 1;

    if (estilo == BTN_PRIMARIO) {
        ui_caixa(r, 8, sobre ? COR_DESTAQUE2 : COR_DESTAQUE, BLANK);
        texto_centro(r, rotulo, 16, WHITE, EST_NEGRITO);
    } else if (estilo == BTN_SECUNDARIO) {
        ui_caixa(r, 8, sobre ? COR_SUPERF2 : COR_SUPERF, sobre ? COR_SUAVE : COR_BORDA);
        texto_centro(r, rotulo, 16, COR_TEXTO, EST_NEGRITO);
    } else {
        ui_caixa(r, 8, COR_SUPERF2, BLANK);
        texto_centro(r, rotulo, 16, COR_APAGADO, EST_NEGRITO);
    }
    return sobre && clique;
}

int ui_segmento(Rectangle r, const char *const *rotulos, int n, int *selecionado)
{
    int mudou = 0;
    ui_caixa(r, 9, COR_SUPERF2, BLANK);                   /* trilho */
    float w = r.width / (float)n;
    for (int i = 0; i < n; i++) {
        Rectangle item = { r.x + w * (float)i + 3, r.y + 3, w - 6, r.height - 6 };
        int sobre = mouse_em(item);
        int sel = *selecionado == i;
        if (sobre && !sel)
            mao = 1;
        if (sel)
            ui_caixa(item, 7, COR_SUPERF, COR_BORDA);       /* "botao" levantado */
        texto_centro(item, rotulos[i], 15, sel || sobre ? COR_TEXTO : COR_SUAVE,
                     sel ? EST_NEGRITO : EST_NORMAL);
        if (sobre && clique && !sel) {
            *selecionado = i;
            mudou = 1;
        }
    }
    return mudou;
}

/* Icones desenhados com formas simples (cabem num quadrado de 20x20 centrado em cx, cy). */
static void desenhar_icone(Icone qual, float cx, float cy, Color cor)
{
    Vector2 o = { cx, cy };
    switch (qual) {
    case ICONE_CADEADO:
        DrawRing((Vector2){ cx, cy - 3 }, 3.5f, 5.5f, 180, 360, 16, cor);          /* argola */
        DrawRectangle((int)(cx - 5.5f), (int)(cy - 3), 2, 3, cor);
        DrawRectangle((int)(cx + 3.5f), (int)(cy - 3), 2, 3, cor);
        ui_caixa((Rectangle){ cx - 8, cy - 1, 16, 11 }, 3, cor, BLANK);             /* corpo */
        break;
    case ICONE_ALVO:
        DrawRing(o, 5.5f, 7.5f, 0, 360, 28, cor);
        DrawCircleV(o, 2.2f, cor);
        DrawLineEx((Vector2){ cx, cy - 10 }, (Vector2){ cx, cy - 6 }, 2, cor);
        DrawLineEx((Vector2){ cx, cy + 6 }, (Vector2){ cx, cy + 10 }, 2, cor);
        DrawLineEx((Vector2){ cx - 10, cy }, (Vector2){ cx - 6, cy }, 2, cor);
        DrawLineEx((Vector2){ cx + 6, cy }, (Vector2){ cx + 10, cy }, 2, cor);
        break;
    case ICONE_ESCUDO: {
        Vector2 p[6] = { { cx, cy - 10 }, { cx + 8, cy - 7 }, { cx + 7, cy + 3 },
                         { cx, cy + 10 }, { cx - 7, cy + 3 }, { cx - 8, cy - 7 } };
        for (int i = 0; i < 6; i++) {
            DrawLineEx(p[i], p[(i + 1) % 6], 2, cor);
            DrawCircleV(p[i], 1, cor);
        }
        DrawLineEx((Vector2){ cx - 3.5f, cy - 0.5f }, (Vector2){ cx - 1, cy + 2.5f }, 2, cor);
        DrawLineEx((Vector2){ cx - 1, cy + 2.5f }, (Vector2){ cx + 4, cy - 3 }, 2, cor);
        break;
    }
    case ICONE_BARRAS:
        DrawRectangle((int)(cx - 8), (int)(cy + 1), 4, 8, cor);
        DrawRectangle((int)(cx - 2), (int)(cy - 8), 4, 17, cor);
        DrawRectangle((int)(cx + 4), (int)(cy - 3), 4, 12, cor);
        break;
    case ICONE_RELOGIO:
        DrawRing(o, 7, 9, 0, 360, 28, cor);
        DrawLineEx(o, (Vector2){ cx, cy - 5 }, 2, cor);
        DrawLineEx(o, (Vector2){ cx + 4, cy + 1.5f }, 2, cor);
        break;
    case ICONE_INFO:
        DrawRing(o, 7, 9, 0, 360, 28, cor);
        DrawCircleV((Vector2){ cx, cy - 3.8f }, 1.5f, cor);
        DrawRectangle((int)(cx - 1), (int)(cy - 1), 2, 6, cor);
        break;
    }
}

int ui_item_menu(Rectangle r, const char *titulo, Icone icone, int selecionado)
{
    int sobre = mouse_em(r);
    if (sobre && !selecionado)
        mao = 1;
    if (selecionado) {
        ui_caixa(r, 8, (Color){ 20, 54, 94, 255 }, BLANK);
        ui_caixa((Rectangle){ r.x, r.y + 9, 4, r.height - 18 }, 2, COR_CIANO, BLANK);   /* marcador */
    } else if (sobre) {
        ui_caixa(r, 8, (Color){ 13, 36, 72, 255 }, BLANK);
    }
    Color texto = selecionado || sobre ? WHITE : COR_CINZA_AZUL;
    desenhar_icone(icone, r.x + 24, r.y + r.height / 2, selecionado ? COR_CIANO : texto);
    ui_texto(r.x + 46, r.y + (r.height - 17 * 1.33f) / 2, titulo, 17, texto,
             selecionado ? EST_NEGRITO : EST_NORMAL);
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
    /* caixa de marcar arredondada, com um "v" desenhado com duas linhas */
    Rectangle q = { r.x, r.y + 2, 20, 20 };
    if (*valor) {
        ui_caixa(q, 5, COR_DESTAQUE, BLANK);
        DrawLineEx((Vector2){ q.x + 5, q.y + 10 }, (Vector2){ q.x + 9, q.y + 14 }, 2.2f, WHITE);
        DrawLineEx((Vector2){ q.x + 9, q.y + 14 }, (Vector2){ q.x + 15, q.y + 6 }, 2.2f, WHITE);
    } else {
        ui_caixa(q, 5, COR_SUPERF, sobre ? COR_SUAVE : COR_BORDA2);
    }
    ui_texto(r.x + 32, r.y, rotulo, 16, COR_TEXTO, EST_NEGRITO);
    if (subtitulo != NULL)
        ui_texto(r.x + 32, r.y + 23, subtitulo, 14, COR_SUAVE, 0);
}

float ui_ficha(float x, float y, const char *texto, Color cor)
{
    float w = ui_largura(texto, 14, EST_NORMAL) + 20;
    Rectangle r = { x, y, w, 26 };
    ui_caixa(r, 13, (Color){ cor.r, cor.g, cor.b, 26 }, BLANK);
    texto_centro(r, texto, 14, cor, EST_NORMAL);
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

    int ctrl = (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) &&
               !IsKeyDown(KEY_RIGHT_ALT);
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
            for (const char *p = clip; *p != '\0';) {
                size_t n = 1;                      /* bytes deste caractere UTF-8 */
                while (((unsigned char)p[n] & 0xC0) == 0x80)
                    n++;
                if (strlen(c->texto) + n >= sizeof c->texto)
                    break;                         /* campo cheio */
                if (*p == '\n' || *p == '\r' || *p == '\t')
                    acrescentar(c, " ", 1);
                else
                    acrescentar(c, p, n);
                p += n;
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

    ui_caixa(r, 8, COR_SUPERF, foco ? COR_DESTAQUE : COR_BORDA2);
    if (foco)                                           /* anel de foco mais grosso */
        DrawRectangleRoundedLinesEx(r, arredondamento(r, 8), 8, 2.0f, COR_DESTAQUE);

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
    float largura_max = r.width - 30;
    while (*ini != '\0' && ui_largura(ini, 16, 0) > largura_max) {
        ini++;
        while (((unsigned char)*ini & 0xC0) == 0x80)
            ini++;
    }

    float ty = r.y + (r.height - 16 * 1.33f) / 2;
    if (c->texto[0] == '\0' && !foco && dica != NULL) {
        ui_texto(r.x + 14, ty, dica, 16, COR_APAGADO, 0);
    } else {
        ui_texto(r.x + 14, ty, ini, 16, COR_TEXTO, 0);
        if (foco && ((int)(GetTime() * 2) % 2 == 0))
            DrawRectangle((int)(r.x + 14 + ui_largura(ini, 16, 0) + 2), (int)ty + 1, 2, 20, COR_DESTAQUE);
    }
}

/* ---- texto com quebra de linha ---------------------------------------- */

/* Largura em unidades dos primeiros n bytes de um texto. */
static float largura_trecho(const char *texto, size_t n, int tamanho)
{
    char buf[UI_TAM_CAMPO * 2];
    if (n >= sizeof buf)
        n = sizeof buf - 1;
    memcpy(buf, texto, n);
    buf[n] = '\0';
    return ui_largura(buf, tamanho, 0);
}

/* Quantos bytes cabem em UMA linha de largura "max": acumula palavra por
 * palavra e para na quebra de linha ou quando a proxima palavra nao cabe. */
static size_t tamanho_linha(const char *ini, float max, int tamanho)
{
    size_t fim = 0, i = 0;
    for (;;) {
        size_t j = i;
        while (ini[j] != '\0' && ini[j] != '\n' && ini[j] != ' ')
            j++;
        if (largura_trecho(ini, j, tamanho) > max)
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
            if (k > 0 && largura_trecho(ini, k + m, tamanho) > max)
                break;
            k += m;
        }
        return k;
    }
    return fim;
}

#define MAX_LINHAS 1024

/* Divide o texto em linhas que cabem em "largura". Devolve quantas linhas. */
static int quebrar(const char *texto, int tamanho, float largura,
                   const char **inicio, size_t *tam)
{
    int linhas = 0;
    const char *p = texto;
    while (*p != '\0' && linhas < MAX_LINHAS) {
        size_t n = tamanho_linha(p, largura, tamanho);
        inicio[linhas] = p;
        tam[linhas] = n;
        linhas++;
        p += n;
        if (*p == ' ' || *p == '\n')
            p++;                                            /* consome o separador */
    }
    return linhas;
}

float ui_altura_texto(const char *texto, int tamanho, float largura)
{
    static const char *inicio[MAX_LINHAS];
    static size_t tam[MAX_LINHAS];
    return (float)quebrar(texto, tamanho, largura - 8, inicio, tam) * (float)tamanho * 1.5f;
}

void ui_texto_quebrado(Rectangle r, const char *texto, int tamanho, float *rolagem, Color cor)
{
    /* 1) Descobre onde cada linha comeca e quantos bytes ela tem. */
    static const char *inicio[MAX_LINHAS];
    static size_t tam[MAX_LINHAS];
    int linhas = quebrar(texto, tamanho, r.width - 8, inicio, tam);

    /* 2) Rolagem com a roda do mouse. */
    float altura_linha = (float)tamanho * 1.5f;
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
        ui_texto(r.x, y, linha, tamanho, cor, 0);
    }
    ui_recorte_terminar();

    if (max_rolagem > 0) {                                  /* barra de rolagem */
        float h = r.height * r.height / total;
        float y = r.y + (r.height - h) * (*rolagem / max_rolagem);
        ui_caixa((Rectangle){ r.x + r.width + 4, y, 4, h }, 2, COR_BORDA2, BLANK);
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
