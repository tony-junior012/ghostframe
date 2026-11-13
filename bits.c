#include "bits.h"

uint16_t ler_u16_le(const unsigned char *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

uint32_t ler_u32_le(const unsigned char *p)
{
    /* O cast para uint32_t ANTES do deslocamento evita que p[3] << 24
     * seja calculado como int e estoure o sinal. */
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

int32_t ler_i32_le(const unsigned char *p)
{
    return (int32_t)ler_u32_le(p);
}

void escrever_u16_le(unsigned char *p, uint16_t valor)
{
    p[0] = (unsigned char)(valor & 0xFF);
    p[1] = (unsigned char)((valor >> 8) & 0xFF);
}

void escrever_u32_le(unsigned char *p, uint32_t valor)
{
    p[0] = (unsigned char)(valor & 0xFF);
    p[1] = (unsigned char)((valor >> 8) & 0xFF);
    p[2] = (unsigned char)((valor >> 16) & 0xFF);
    p[3] = (unsigned char)((valor >> 24) & 0xFF);
}

int ler_lsb(unsigned char valor)
{
    return valor & 1;
}

unsigned char gravar_lsb(unsigned char valor, int bit)
{
    /* 0xFE = 11111110: o AND zera o bit 0 e preserva os outros sete.
     * Depois o OR coloca o bit da mensagem na posicao zerada. */
    return (unsigned char)((valor & 0xFE) | (bit & 1));
}

int ler_bit_msb(const unsigned char *dados, size_t indice_bit)
{
    size_t byte = indice_bit / 8;
    int deslocamento = 7 - (int)(indice_bit % 8);
    return (dados[byte] >> deslocamento) & 1;
}

void gravar_bit_msb(unsigned char *dados, size_t indice_bit, int bit)
{
    size_t byte = indice_bit / 8;
    int deslocamento = 7 - (int)(indice_bit % 8);
    unsigned char mascara = (unsigned char)(1u << deslocamento);

    if (bit)
        dados[byte] |= mascara;                         /* liga o bit */
    else
        dados[byte] &= (unsigned char)~mascara;         /* desliga o bit */
}
