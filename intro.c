#include "intro.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "imagem.h"
#include "pacote.h"
#include "stego.h"
#include "ui.h"

#define LARG 640
#define ALT  400
#define SENHA_DEMO "ghost"
#define N_DEST 4
#define VAZOU 1      /* indice de quem vazou (Bruno) */
#define PONTO_RAIOX CLITERAL(Color){ 255, 96, 72, 255 }   /* vermelho claro: aparece sobre o escuro */

typedef struct { int x, y; } Ponto;

/* Foto de demonstracao desenhada por formulas: ceu, sol, montanhas e um
 * pouco de ruido (toda foto real tem ruido; e nele que os bits se escondem). */
static Imagem *foto_demo(void)
{
    Imagem *img = criar_imagem(LARG, ALT);
    if (img == NULL)
        return NULL;
    unsigned estado = 12345u;
    for (int y = 0; y < ALT; y++) {
        for (int x = 0; x < LARG; x++) {
            float t = (float)y / 260.0f;
            if (t > 1.0f)
                t = 1.0f;
            float r = 40 + 215 * t * t, g = 30 + 120 * t, b = 90 + 40 * (1 - t);

            float dx = (float)x - 440, dy = (float)y - 235;
            float d = sqrtf(dx * dx + dy * dy);
            if (d < 62) {                                   /* sol */
                r = 255; g = 214; b = 120;
            } else if (d < 100) {                           /* brilho */
                float k = (100 - d) / 38.0f;
                r += (255 - r) * k * 0.5f; g += (180 - g) * k * 0.4f;
            }
            float m1 = 285 + 30 * sinf((float)x * 0.011f) + 12 * sinf((float)x * 0.043f);
            float m2 = 330 + 20 * sinf((float)x * 0.017f + 2) + 8 * sinf((float)x * 0.07f);
            if ((float)y > m1) { r = 38; g = 26; b = 58; }
            if ((float)y > m2) { r = 14; g = 10; b = 24; }

            estado = estado * 1103515245u + 12345u;
            float ruido = (float)((estado >> 16) % 7) - 3;
            int ir = (int)(r + ruido), ig = (int)(g + ruido), ib = (int)(b + ruido);
            img->pixels[y][x].r = (unsigned char)(ir < 0 ? 0 : ir > 255 ? 255 : ir);
            img->pixels[y][x].g = (unsigned char)(ig < 0 ? 0 : ig > 255 ? 255 : ig);
            img->pixels[y][x].b = (unsigned char)(ib < 0 ? 0 : ib > 255 ? 255 : ib);
        }
    }
    return img;
}


/* ---- a historia ----------------------------------------------------------
 * Uma foto exclusiva e enviada a 4 pessoas; uma copia vaza; o programa descobre
 * quem foi. Tudo e feito de verdade: cada copia recebe um ID escondido
 * (stego_embutir_ex, com senha), os pontos do raio-X sao os pixels que de fato
 * mudaram e o nome no final sai de stego_extrair_ex. */

static const char *NOMES[N_DEST] = { "Ana", "Bruno", "Carla", "Diego" };
static const Color CORES_NOME[N_DEST] = {
    { 196, 84, 58, 255 }, { 180, 124, 14, 255 }, { 44, 106, 170, 255 }, { 122, 76, 168, 255 } };

typedef struct {
    Imagem   *original;
    Imagem   *copia[N_DEST];
    char      id[N_DEST][16];
    Texture2D tex[N_DEST];
    Ponto    *pontos;        /* pixels que mudaram na copia vazada */
    int       n_pontos;
    int       dif_entre_copias;
    char      id_lido[32];   /* o que stego_extrair_ex leu da copia vazada */
    int       leitura_ok;
} Historia;

static float limitar(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

/* 0 antes de 'ini', sobe ate 1 em 'dur' segundos. */
static float surge(double t, double ini, double dur) { return limitar((float)((t - ini) / dur)); }

static void centro(const char *t, float y, int tam, Color cor, int negrito)
{
    ui_texto(((float)UI_L - ui_largura(t, tam, negrito)) / 2, y, t, tam, cor, negrito);
}

static void tela_carregando(const char *msg, float progresso)
{
    BeginDrawing();
    ui_escala_comecar();
    centro("GHOST FRAME", 320, 40, COR_TEXTO, EST_TITULO);
    centro(msg, 390, 14, COR_SUAVE, EST_MONO);
    DrawRectangle(480, 430, 320, 4, COR_SUPERF2);
    DrawRectangle(480, 430, (int)(320 * limitar(progresso)), 4, COR_DESTAQUE);
    ui_escala_terminar();
    EndDrawing();
}

static void historia_liberar(Historia *h)
{
    for (int i = 0; i < N_DEST; i++) {
        if (h->tex[i].id != 0)
            UnloadTexture(h->tex[i]);
        liberar_imagem(h->copia[i]);
    }
    liberar_imagem(h->original);
    free(h->pontos);
}

static int historia_preparar(Historia *h)
{
    memset(h, 0, sizeof *h);
    tela_carregando("preparando a história…", 0.0f);
    h->original = foto_demo();
    if (h->original == NULL)
        return -1;

    unsigned estado = 20260203u;
    for (int i = 0; i < N_DEST; i++) {
        h->copia[i] = clonar_imagem(h->original);
        if (h->copia[i] == NULL)
            return -1;
        estado = estado * 1103515245u + 12345u;
        unsigned a = estado;
        estado = estado * 1103515245u + 12345u;
        snprintf(h->id[i], sizeof h->id[i], "GF-%08X%04X", a, (estado >> 8) & 0xFFFFu);

        Pacote *p = criar_pacote(TIPO_RASTREIO, NULL, (const unsigned char *)h->id[i], strlen(h->id[i]));
        if (p == NULL || stego_embutir_ex(h->copia[i], p, SENHA_DEMO, 1) != 0) {
            liberar_pacote(p);
            return -1;
        }
        liberar_pacote(p);
        h->tex[i] = ui_textura(h->copia[i]);
        tela_carregando("gerando as cópias rastreadas…", (float)(i + 1) / (N_DEST + 1));
    }

    /* Quanto as copias diferem entre si (quase nada: 1 ou 2 niveis de 255). */
    int dif = 0;
    imagem_comparar(h->copia[0], h->copia[VAZOU], &dif);
    h->dif_entre_copias = dif;

    /* Pixels que mudaram na copia que vazou: o "raio-X". */
    const Imagem *orig = h->original, *vaz = h->copia[VAZOU];
    h->pontos = malloc(imagem_total_canais(vaz) * sizeof *h->pontos / 2 + sizeof *h->pontos);
    if (h->pontos == NULL)
        return -1;
    for (size_t i = 0; i < imagem_total_canais(vaz); i++) {
        if (*imagem_canal(orig, i) != *imagem_canal(vaz, i)) {
            size_t px = i / 3;
            int x = (int)(px % LARG), y = (int)(px / LARG);
            if (h->n_pontos == 0 || h->pontos[h->n_pontos - 1].x != x || h->pontos[h->n_pontos - 1].y != y) {
                h->pontos[h->n_pontos].x = x;
                h->pontos[h->n_pontos].y = y;
                h->n_pontos++;
            }
        }
    }

    /* A "descoberta": le o ID de volta da copia vazada. */
    StatusExtracao st;
    Pacote *lido = stego_extrair_ex(vaz, SENHA_DEMO, &st);
    if (lido != NULL) {
        snprintf(h->id_lido, sizeof h->id_lido, "%.*s", (int)lido->cab.tamanho, (const char *)lido->dados);
        h->leitura_ok = strcmp(h->id_lido, h->id[VAZOU]) == 0;
        liberar_pacote(lido);
    }
    tela_carregando("pronto", 1.0f);
    return h->leitura_ok ? 0 : -1;
}

/* ---- cenas ---- */

static void foto(const Historia *h, int qual, Rectangle destino, float alfa)
{
    DrawTexturePro(h->tex[qual], (Rectangle){ 0, 0, LARG, ALT }, destino, (Vector2){ 0, 0 }, 0, Fade(WHITE, alfa));
    DrawRectangleLinesEx(destino, 1, Fade(COR_BORDA, alfa));
}

static void cena_envio(const Historia *h, double t, float a)
{
    (void)h;
    centro("SEXTA-FEIRA, 18H.", 250, 40, Fade(COR_TEXTO, a * surge(t, 0.3, 0.8)), EST_TITULO);
    centro("Você envia uma foto exclusiva do lançamento para quatro pessoas.", 318, 24,
           Fade(COR_SUAVE, a * surge(t, 1.4, 0.8)), 0);
    for (int i = 0; i < N_DEST; i++) {
        float k = a * surge(t, 2.4 + 0.35 * i, 0.5);
        float x = 304 + (float)i * 174, y = 430 - (1 - k) * 24;
        Rectangle chip = { x, y, 150, 56 };
        DrawRectangleRec(chip, Fade(COR_SUPERF, k));
        DrawRectangleLinesEx(chip, 1, Fade(COR_BORDA, k));
        DrawCircle((int)x + 28, (int)y + 28, 17, Fade(CORES_NOME[i], k));
        char ini[2] = { NOMES[i][0], '\0' };
        ui_texto(x + 28 - ui_largura(ini, 20, 1) / 2, y + 16, ini, 20, Fade(WHITE, k), 1);
        ui_texto(x + 56, y + 17, NOMES[i], 20, Fade(COR_TEXTO, k), 1);
    }
    centro("Cada uma recebe a sua cópia.", 540, 20, Fade(COR_SUAVE, a * surge(t, 3.9, 0.7)), 0);
}

static void cena_vazou(const Historia *h, double t, float a)
{
    Rectangle d = { (UI_L - LARG * 1.1f) / 2, 110, LARG * 1.1f, ALT * 1.1f };
    foto(h, VAZOU, d, a * surge(t, 0.2, 0.8));
    float k = a * surge(t, 1.0, 0.4);
    Rectangle faixa = { d.x, d.y + 20, d.width, 58 };
    DrawRectangleRec(faixa, Fade((Color){ 200, 40, 50, 255 }, 0.92f * k));
    centro("VAZOU NA INTERNET", faixa.y + 12, 30, Fade(WHITE, k), EST_TITULO);
    centro("Segunda de manhã, a foto aparece num fórum.", 620, 28, Fade(COR_TEXTO, a * surge(t, 1.6, 0.8)), 0);
    centro("QUEM FOI?", 672, 52, Fade(COR_DESTAQUE, a * surge(t, 2.8, 0.6)), EST_TITULO);
}

static void cena_copias(const Historia *h, double t, float a)
{
    centro("AS QUATRO CÓPIAS PARECEM IGUAIS.", 130, 36, Fade(COR_TEXTO, a * surge(t, 0.2, 0.7)), EST_TITULO);
    for (int i = 0; i < N_DEST; i++) {
        float k = a * surge(t, 0.5 + 0.25 * i, 0.5);
        Rectangle d = { 80 + (float)i * 288, 220, 256, 160 };
        foto(h, i, d, k);
        ui_texto(d.x + (d.width - ui_largura(NOMES[i], 22, 1)) / 2, d.y + 176, NOMES[i], 22, Fade(CORES_NOME[i], k), 1);
    }
    char leg[160];
    snprintf(leg, sizeof leg, "Até no computador: a maior diferença entre duas delas é de %d nível%s em 255.",
             h->dif_entre_copias, h->dif_entre_copias == 1 ? "" : "s");
    centro(leg, 470, 22, Fade(COR_SUAVE, a * surge(t, 2.4, 0.7)), 0);
    centro("Mas cada uma carrega um ID invisível, escondido nos pixels.", 540, 30,
           Fade(COR_DESTAQUE, a * surge(t, 3.9, 0.7)), EST_NEGRITO);
}

static void cena_raiox(const Historia *h, double t, float a)
{
    Rectangle d = { (UI_L - LARG * 1.1f) / 2, 90, LARG * 1.1f, ALT * 1.1f };
    float esc = d.width / LARG;
    foto(h, VAZOU, d, a);
    float s = surge(t, 0.8, 3.4);
    float barra = s * LARG;
    DrawRectangle((int)d.x, (int)d.y, (int)(barra * esc), (int)d.height, Fade(BLACK, 0.85f * a));
    int contados = 0;
    for (int i = 0; i < h->n_pontos; i++) {
        if ((float)h->pontos[i].x < barra) {
            float px = d.x + (float)h->pontos[i].x * esc, py = d.y + (float)h->pontos[i].y * esc;
            DrawRectangle((int)px - 2, (int)py - 2, 7, 7, Fade(PONTO_RAIOX, 0.25f * a));
            DrawRectangle((int)px, (int)py, 3, 3, Fade(PONTO_RAIOX, a));
            contados++;
        }
    }
    if (s < 1.0f)
        DrawRectangle((int)(d.x + barra * esc) - 1, (int)d.y, 3, (int)d.height, Fade(COR_DESTAQUE, a));
    centro("RAIO-X DA CÓPIA QUE VAZOU", 590, 30, Fade(COR_TEXTO, a * surge(t, 0.2, 0.6)), EST_TITULO);
    char leg[160];
    snprintf(leg, sizeof leg, "Cada ponto vermelho é um pixel que mudou 1 nível de 255.   Pontos: %d", contados);
    centro(leg, 640, 20, Fade(COR_DESTAQUE, a * surge(t, 0.8, 0.5)), 0);
    centro("O olho não percebe. O programa lê.", 674, 20, Fade(COR_SUAVE, a * surge(t, 3.6, 0.6)), 0);
}

static void cena_descoberta(const Historia *h, double t, float a)
{
    Rectangle painel = { 240, 130, 800, 360 };
    Color claro = { 232, 226, 214, 255 }, apagado = { 150, 144, 132, 255 }, ambar = { 236, 178, 72, 255 };
    DrawRectangleRec(painel, Fade(COR_MESA, 0.97f * a));
    DrawRectangle((int)painel.x, (int)painel.y, (int)painel.width, 4, Fade(COR_DESTAQUE, a));
    float x = painel.x + 30, y = painel.y + 28;
    if (t > 0.3) ui_texto(x, y, "$ ghostframe identificar vazou.bmp --senha *****", 18, Fade(claro, a), EST_MONO);
    if (t > 1.0) ui_texto(x, y + 36, "  chave derivada: PBKDF2-HMAC-SHA256, 100 000 iterações", 18, Fade(apagado, a), EST_MONO);
    if (t > 1.7) ui_texto(x, y + 72, "  posições dos bits recalculadas a partir da senha", 18, Fade(apagado, a), EST_MONO);
    if (t > 2.4) ui_texto(x, y + 108, "  ChaCha20 decifrado, CRC-32 confere", 18, Fade(apagado, a), EST_MONO);
    if (t > 3.0) {
        ui_texto(x, y + 158, "ID da cópia:", 18, Fade(apagado, a), EST_MONO);
        size_t total = strlen(h->id_lido);
        size_t mostrar = (size_t)((t - 3.0) * 28.0);
        if (mostrar > total) mostrar = total;
        char parcial[32];
        memcpy(parcial, h->id_lido, mostrar);
        parcial[mostrar] = '\0';
        ui_texto(x + 160, y + 152, parcial, 28, Fade(ambar, a), EST_MONO_NEGRITO);
    }
    if (t > 4.0) {
        float k = a * surge(t, 4.0, 0.5);
        ui_texto(x, y + 214, "Entregue a:", 18, Fade(apagado, k), EST_MONO);
        ui_texto(x + 160, y + 202, NOMES[VAZOU], 40, Fade(CORES_NOME[VAZOU], k), EST_TITULO);
    }
    if (t > 5.0)
        centro("FOI O BRUNO.", 560, 64, Fade(COR_TEXTO, a * surge(t, 5.0, 0.5)), EST_TITULO);
}

static void cena_titulo(double t)
{
    float a = surge(t, 0.0, 0.8);
    float wt = ui_largura("GHOST FRAME", 64, EST_TITULO);
    DrawRectangle((int)((UI_L - wt) / 2 - 40), 182, 22, 22, Fade(COR_DESTAQUE, a));
    centro("GHOST FRAME", 160, 64, Fade(COR_TEXTO, a), EST_TITULO);
    centro("Esconda.  Rastreie.  Prove.", 262, 28, Fade(COR_SUAVE, surge(t, 0.8, 0.8)), 0);

    static const char *tit[3] = { "ESCONDA", "RASTREIE", "PROVE" };
    static const char *des[3] = { "Texto e arquivos dentro de uma imagem, protegidos por senha.",
                                  "Uma cópia por pessoa, cada uma com um ID invisível.",
                                  "Um selo mostra se a imagem foi alterada, nem que seja 1 bit." };
    for (int i = 0; i < 3; i++) {
        float k = surge(t, 1.6 + 0.4 * i, 0.6);
        Rectangle c = { 90 + (float)i * 372, 370 + (1 - k) * 20, 340, 150 };
        DrawRectangleRec(c, Fade(COR_SUPERF, k));
        DrawRectangleLinesEx(c, 1, Fade(COR_BORDA, k));
        char num[4];
        snprintf(num, sizeof num, "0%d", i + 1);
        ui_texto(c.x + 24, c.y + 20, num, 14, Fade(COR_DESTAQUE, k), EST_MONO_NEGRITO);
        ui_texto(c.x + 24, c.y + 36, tit[i], 28, Fade(COR_TEXTO, k), EST_TITULO);
        float rol = 0;
        ui_texto_quebrado((Rectangle){ c.x + 24, c.y + 78, c.width - 48, 64 }, des[i], &rol, Fade(COR_SUAVE, k));
    }
    if (t > 3.2 && ((int)(t * 2) % 2 == 0))
        centro("pressione qualquer tecla para começar", 640, 16, COR_SUAVE, EST_MONO);
}

void intro_executar(void)
{
    static Historia h;
    if (historia_preparar(&h) != 0) {          /* algo falhou: abre direto o programa */
        historia_liberar(&h);
        return;
    }

    /* inicio, fim das cenas (a ultima, o titulo, fica ate uma tecla) */
    static const double T[] = { 0.0, 5.0, 9.5, 15.5, 20.5, 27.0 };
    double t0 = GetTime();

    while (!WindowShouldClose()) {
        double t = GetTime() - t0;
        int tecla = GetKeyPressed();
        if ((tecla != 0 && tecla != KEY_F11) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            break;

        BeginDrawing();
        ui_escala_comecar();
        int cena = 0;
        while (cena < 5 && t >= T[cena + 1])
            cena++;
        double lt = t - T[cena];
        float a = 1.0f;
        if (cena < 5)
            a = surge(lt, 0.0, 0.4) * (1.0f - surge(lt, T[cena + 1] - T[cena] - 0.4, 0.4));
        switch (cena) {
        case 0: cena_envio(&h, lt, a); break;
        case 1: cena_vazou(&h, lt, a); break;
        case 2: cena_copias(&h, lt, a); break;
        case 3: cena_raiox(&h, lt, a); break;
        case 4: cena_descoberta(&h, lt, a); break;
        default: cena_titulo(lt); break;
        }
        if (cena < 5) {
            const char *pula = "qualquer tecla pula ›";
            ui_texto(UI_L - 24 - ui_largura(pula, 14, EST_MONO), UI_A - 36, pula, 14, COR_SUAVE, EST_MONO);
            for (int i = 0; i < 5; i++)                       /* marcadores de progresso */
                DrawRectangle(24 + i * 22, UI_A - 30, 16, 3, i <= cena ? COR_DESTAQUE : COR_BORDA);
        }
        ui_escala_terminar();
        EndDrawing();
    }
    while (GetCharPressed() > 0) {
        /* esvazia a fila de teclas digitadas durante a abertura */
    }
    historia_liberar(&h);
}
