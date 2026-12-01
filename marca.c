#include "marca.h"

#include <stddef.h>

#include "recursos/logo_dados.h"

static Texture2D completo, icone;

/* PNG em memoria -> textura. Os "mipmaps" sao copias reduzidas que a placa de
 * video usa quando o desenho fica pequeno: o logo nao serrilha. */
static Texture2D carregar(const unsigned char *dados, int tamanho)
{
    Texture2D t = { 0 };
    Image im = LoadImageFromMemory(".png", dados, tamanho);
    if (im.data == NULL)
        return t;
    t = LoadTextureFromImage(im);
    UnloadImage(im);                          /* a placa de video ja tem a copia */
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    return t;
}

void marca_carregar(void)
{
    completo = carregar(LOGO_COMPLETO_PNG, (int)sizeof LOGO_COMPLETO_PNG);
    icone = carregar(LOGO_ICONE_PNG, (int)sizeof LOGO_ICONE_PNG);
}

void marca_descarregar(void)
{
    if (completo.id != 0)
        UnloadTexture(completo);
    if (icone.id != 0)
        UnloadTexture(icone);
    completo.id = icone.id = 0;
}

static void desenhar(Texture2D t, Rectangle destino, float alfa)
{
    if (t.id == 0)
        return;
    DrawTexturePro(t, (Rectangle){ 0, 0, (float)t.width, (float)t.height }, destino,
                   (Vector2){ 0, 0 }, 0, Fade(WHITE, alfa));
}

void marca_icone(Rectangle destino, float alfa)
{
    desenhar(icone, destino, alfa);
}

void marca_completa(float cx, float cy, float largura, float alfa)
{
    if (completo.id == 0)
        return;
    float altura = largura * (float)completo.height / (float)completo.width;
    desenhar(completo, (Rectangle){ cx - largura / 2, cy - altura / 2, largura, altura }, alfa);
}
