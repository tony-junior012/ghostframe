#ifndef ALEATORIO_H
#define ALEATORIO_H

#include <stddef.h>

/* Preenche "dest" com n bytes imprevisiveis, vindos do gerador do sistema:
 * BCryptGenRandom no Windows, /dev/urandom no Linux/macOS. So se nenhum dos dois
 * funcionar, mistura relogio, enderecos de memoria e um contador pelo SHA-256
 * (plano B, de qualidade menor). Usos: sal de cada senha e ID de cada copia. */
void bytes_aleatorios(unsigned char *dest, size_t n);

#endif /* ALEATORIO_H */
