#include "cifra.h"
#include "bits.h"
#include "sha256.h"

#include <string.h>

static uint32_t iteracoes_kdf = KDF_ITERACOES_PADRAO;

void cifra_definir_iteracoes(uint32_t iteracoes)
{
    iteracoes_kdf = iteracoes == 0 ? KDF_ITERACOES_PADRAO : iteracoes;
}

/* Rotacao de bits para a esquerda. */
#define ROTE(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

/* "Quarter round": mistura 4 palavras com somas, XOR e rotacoes. */
#define QR(a, b, c, d)                      \
    do {                                    \
        a += b; d ^= a; d = ROTE(d, 16);    \
        c += d; b ^= c; b = ROTE(b, 12);    \
        a += b; d ^= a; d = ROTE(d, 8);     \
        c += d; b ^= c; b = ROTE(b, 7);     \
    } while (0)

void chacha20_bloco(const uint8_t chave[TAM_CHAVE], uint32_t contador,
                    const uint8_t nonce[TAM_NONCE_CHACHA], uint8_t saida[64])
{
    uint32_t estado[16], x[16];

    /* Estado inicial: uma matriz 4x4 de palavras de 32 bits.
     *   [constantes x4] [chave x8] [contador] [nonce x3]            */
    estado[0] = 0x61707865;    /* "expa" */
    estado[1] = 0x3320646e;    /* "nd 3" */
    estado[2] = 0x79622d32;    /* "2-by" */
    estado[3] = 0x6b206574;    /* "te k" */
    for (int i = 0; i < 8; i++)
        estado[4 + i] = ler_u32_le(chave + 4 * i);
    estado[12] = contador;
    for (int i = 0; i < 3; i++)
        estado[13 + i] = ler_u32_le(nonce + 4 * i);

    memcpy(x, estado, sizeof x);

    /* 20 rodadas = 10 repeticoes de (4 colunas + 4 diagonais). */
    for (int r = 0; r < 10; r++) {
        QR(x[0], x[4], x[8],  x[12]);
        QR(x[1], x[5], x[9],  x[13]);
        QR(x[2], x[6], x[10], x[14]);
        QR(x[3], x[7], x[11], x[15]);
        QR(x[0], x[5], x[10], x[15]);
        QR(x[1], x[6], x[11], x[12]);
        QR(x[2], x[7], x[8],  x[13]);
        QR(x[3], x[4], x[9],  x[14]);
    }

    /* Soma o estado inicial ao resultado e grava em little-endian. */
    for (int i = 0; i < 16; i++)
        escrever_u32_le(saida + 4 * i, x[i] + estado[i]);
}

void chacha20_xor(const uint8_t chave[TAM_CHAVE], const uint8_t nonce[TAM_NONCE_CHACHA],
                  uint32_t contador_inicial,
                  const uint8_t *entrada, uint8_t *saida, size_t n)
{
    uint8_t keystream[64];
    uint32_t contador = contador_inicial;

    for (size_t pos = 0; pos < n; pos += 64) {
        size_t restante = n - pos;
        size_t uso = restante < 64 ? restante : 64;

        chacha20_bloco(chave, contador++, nonce, keystream);
        for (size_t i = 0; i < uso; i++)
            saida[pos + i] = entrada[pos + i] ^ keystream[i];
    }
}

int derivar_chaves(const char *senha, const uint8_t sal[TAM_SAL], ChavesDerivadas *saida)
{
    uint8_t bruto[TAM_CHAVE + 2 * TAM_NONCE_CHACHA];   /* 56 bytes */

    if (senha == NULL || saida == NULL)
        return -1;
    if (pbkdf2_hmac_sha256((const unsigned char *)senha, strlen(senha),
                           sal, TAM_SAL, iteracoes_kdf, bruto, sizeof bruto) != 0)
        return -1;

    memcpy(saida->chave, bruto, TAM_CHAVE);
    memcpy(saida->nonce_cifra, bruto + TAM_CHAVE, TAM_NONCE_CHACHA);
    memcpy(saida->nonce_perm, bruto + TAM_CHAVE + TAM_NONCE_CHACHA, TAM_NONCE_CHACHA);
    memset(bruto, 0, sizeof bruto);
    return 0;
}

void gerador_iniciar(GeradorPseudo *g, const uint8_t chave[TAM_CHAVE],
                     const uint8_t nonce[TAM_NONCE_CHACHA])
{
    memcpy(g->chave, chave, TAM_CHAVE);
    memcpy(g->nonce, nonce, TAM_NONCE_CHACHA);
    g->contador = 0;
    g->pos = 64;                 /* buffer "vazio": o primeiro uso gera um bloco */
}

uint32_t gerador_proximo_u32(GeradorPseudo *g)
{
    if (g->pos >= 64) {
        chacha20_bloco(g->chave, g->contador++, g->nonce, g->buffer);
        g->pos = 0;
    }
    uint32_t v = ler_u32_le(g->buffer + g->pos);
    g->pos += 4;
    return v;
}

uint32_t gerador_abaixo(GeradorPseudo *g, uint32_t n)
{
    if (n <= 1)
        return 0;

    /* Maior multiplo de n que cabe em 2^32. Valores a partir dele sao
     * descartados: assim cada resto 0..n-1 tem exatamente a mesma chance. */
    uint64_t limite = ((uint64_t)1 << 32) - (((uint64_t)1 << 32) % n);
    for (;;) {
        uint32_t x = gerador_proximo_u32(g);
        if (x < limite)
            return x % n;
    }
}
