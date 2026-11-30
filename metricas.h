#ifndef METRICAS_H
#define METRICAS_H

#include "imagem.h"

/* Medidas de "quanto uma imagem mudou". Servem para provar, com numeros, que
 * esconder dados nao estraga a foto. */

/* Erro quadratico medio entre duas imagens, sobre todos os canais.
 * Devolve -1.0 se as dimensoes forem diferentes. */
double metricas_mse(const Imagem *a, const Imagem *b);

/* PSNR em dB a partir do MSE: 10 * log10(255^2 / mse). Para imagens identicas
 * (mse = 0) devolve -1.0, que significa "infinito". Acima de ~50 dB ninguem
 * enxerga a diferenca. */
double metricas_psnr(double mse);

/* Mapa de diferencas: cada canal vira |a - b| * ganho (limitado a 255).
 * Com ganho 255 qualquer mudanca de 1 nivel fica totalmente visivel.
 * Devolve uma imagem nova (liberar_imagem) ou NULL se as dimensoes diferirem. */
Imagem *metricas_mapa_diferenca(const Imagem *a, const Imagem *b, int ganho);

/* Plano de bits: cada canal vira 255 se o bit "bit" (0..7) do original for 1,
 * e 0 se for 0. O plano 0 e onde moram os dados escondidos. NULL se erro. */
Imagem *metricas_plano_de_bits(const Imagem *img, int bit);

#endif /* METRICAS_H */
