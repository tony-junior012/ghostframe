#include "metricas.h"

#include <math.h>

double metricas_mse(const Imagem *a, const Imagem *b)
{
    if (a->largura != b->largura || a->altura != b->altura)
        return -1.0;

    size_t total = imagem_total_canais(a);
    if (total == 0)
        return 0.0;

    double soma = 0.0;                       /* double: o quadrado soma muito */
    for (size_t i = 0; i < total; i++) {
        double d = (double)*imagem_canal(a, i) - (double)*imagem_canal(b, i);
        soma += d * d;
    }
    return soma / (double)total;
}

double metricas_psnr(double mse)
{
    if (mse <= 0.0)
        return -1.0;
    return 10.0 * log10((255.0 * 255.0) / mse);
}

Imagem *metricas_mapa_diferenca(const Imagem *a, const Imagem *b, int ganho)
{
    if (a->largura != b->largura || a->altura != b->altura)
        return NULL;

    Imagem *mapa = criar_imagem(a->largura, a->altura);
    if (mapa == NULL)
        return NULL;

    size_t total = imagem_total_canais(a);
    for (size_t i = 0; i < total; i++) {
        int d = (int)*imagem_canal(a, i) - (int)*imagem_canal(b, i);
        if (d < 0)
            d = -d;
        d *= ganho;
        *imagem_canal(mapa, i) = (unsigned char)(d > 255 ? 255 : d);
    }
    return mapa;
}

Imagem *metricas_plano_de_bits(const Imagem *img, int bit)
{
    if (bit < 0 || bit > 7)
        return NULL;

    Imagem *plano = criar_imagem(img->largura, img->altura);
    if (plano == NULL)
        return NULL;

    size_t total = imagem_total_canais(img);
    for (size_t i = 0; i < total; i++)
        *imagem_canal(plano, i) = ((*imagem_canal(img, i) >> bit) & 1u) ? 255 : 0;
    return plano;
}
