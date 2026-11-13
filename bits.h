#ifndef BITS_H
#define BITS_H

#include <stddef.h>
#include <stdint.h>

/* ---- Inteiros little-endian ------------------------------------------
 * Arquivos BMP e o nosso cabecalho guardam numeros com o byte MENOS
 * significativo primeiro. Ler byte a byte com deslocamentos funciona em
 * qualquer computador e evita depender de como a struct fica na memoria. */
uint16_t ler_u16_le(const unsigned char *p);
uint32_t ler_u32_le(const unsigned char *p);
int32_t  ler_i32_le(const unsigned char *p);
void     escrever_u16_le(unsigned char *p, uint16_t valor);
void     escrever_u32_le(unsigned char *p, uint32_t valor);

/* ---- Bit menos significativo (LSB) de um unico byte ------------------- */
int           ler_lsb(unsigned char valor);
unsigned char gravar_lsb(unsigned char valor, int bit);

/* ---- Bits dentro de um vetor de bytes --------------------------------
 * indice_bit 0 e o bit MAIS significativo do byte 0 (ordem "da esquerda
 * para a direita", a mesma em que escrevemos um numero binario). */
int  ler_bit_msb(const unsigned char *dados, size_t indice_bit);
void gravar_bit_msb(unsigned char *dados, size_t indice_bit, int bit);

#endif /* BITS_H */
