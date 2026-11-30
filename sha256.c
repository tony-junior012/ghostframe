#include "sha256.h"

#include <stdlib.h>
#include <string.h>

/* Constantes K: primeiros 32 bits das partes fracionarias das raizes
 * cubicas dos 64 primeiros numeros primos. */
static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

/* Rotacao de bits para a direita (os bits que saem entram do outro lado). */
#define ROTD(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

/* Processa UM bloco de 64 bytes, atualizando o estado h. */
static void comprimir(uint32_t h[8], const unsigned char b[64])
{
    uint32_t w[64];

    /* 1) Os 64 bytes viram 16 palavras (big-endian); as outras 48 sao
     *    "espalhadas" a partir delas. */
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)b[4 * i] << 24) | ((uint32_t)b[4 * i + 1] << 16)
             | ((uint32_t)b[4 * i + 2] << 8) | (uint32_t)b[4 * i + 3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROTD(w[i - 15], 7) ^ ROTD(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROTD(w[i - 2], 17) ^ ROTD(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    /* 2) 64 rodadas misturando as 8 variaveis de trabalho. */
    uint32_t a = h[0], bb = h[1], c = h[2], d = h[3];
    uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];

    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ROTD(e, 6) ^ ROTD(e, 11) ^ ROTD(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = hh + S1 + ch + K[i] + w[i];
        uint32_t S0 = ROTD(a, 2) ^ ROTD(a, 13) ^ ROTD(a, 22);
        uint32_t maj = (a & bb) ^ (a & c) ^ (bb & c);
        uint32_t t2 = S0 + maj;

        hh = g;  g = f;  f = e;  e = d + t1;
        d = c;   c = bb; bb = a; a = t1 + t2;
    }

    /* 3) Soma o resultado ao estado anterior. */
    h[0] += a;  h[1] += bb; h[2] += c;  h[3] += d;
    h[4] += e;  h[5] += f;  h[6] += g;  h[7] += hh;
}

void sha256_iniciar(Sha256 *c)
{
    /* Valores iniciais: partes fracionarias das raizes quadradas dos 8
     * primeiros primos. */
    c->h[0] = 0x6a09e667; c->h[1] = 0xbb67ae85; c->h[2] = 0x3c6ef372; c->h[3] = 0xa54ff53a;
    c->h[4] = 0x510e527f; c->h[5] = 0x9b05688c; c->h[6] = 0x1f83d9ab; c->h[7] = 0x5be0cd19;
    c->total = 0;
    c->no_bloco = 0;
}

void sha256_atualizar(Sha256 *c, const unsigned char *dados, size_t n)
{
    c->total += n;
    while (n > 0) {
        size_t espaco = 64 - c->no_bloco;
        size_t copiar = n < espaco ? n : espaco;

        memcpy(c->bloco + c->no_bloco, dados, copiar);
        c->no_bloco += copiar;
        dados += copiar;
        n -= copiar;

        if (c->no_bloco == 64) {
            comprimir(c->h, c->bloco);
            c->no_bloco = 0;
        }
    }
}

void sha256_finalizar(Sha256 *c, unsigned char saida[TAM_SHA256])
{
    uint64_t bits = c->total * 8;   /* tamanho original, em bits */

    /* Preenchimento: um bit 1 (0x80), zeros ate faltarem 8 bytes para fechar
     * o bloco, e por fim o tamanho em bits (64 bits, big-endian). */
    c->bloco[c->no_bloco++] = 0x80;
    if (c->no_bloco > 56) {                 /* nao sobrou espaco para o tamanho */
        memset(c->bloco + c->no_bloco, 0, 64 - c->no_bloco);
        comprimir(c->h, c->bloco);
        c->no_bloco = 0;
    }
    memset(c->bloco + c->no_bloco, 0, 56 - c->no_bloco);
    for (int i = 0; i < 8; i++)
        c->bloco[56 + i] = (unsigned char)(bits >> (56 - 8 * i));
    comprimir(c->h, c->bloco);

    for (int i = 0; i < 8; i++) {
        saida[4 * i]     = (unsigned char)(c->h[i] >> 24);
        saida[4 * i + 1] = (unsigned char)(c->h[i] >> 16);
        saida[4 * i + 2] = (unsigned char)(c->h[i] >> 8);
        saida[4 * i + 3] = (unsigned char)(c->h[i]);
    }
}

void sha256(const unsigned char *dados, size_t n, unsigned char saida[TAM_SHA256])
{
    Sha256 c;
    sha256_iniciar(&c);
    sha256_atualizar(&c, dados, n);
    sha256_finalizar(&c, saida);
}

/* ======================= HMAC ========================================== */

void hmac_sha256_iniciar(HmacSha256 *h, const unsigned char *chave, size_t tam_chave)
{
    unsigned char k[64];
    unsigned char pad[64];

    memset(k, 0, sizeof k);
    if (tam_chave > 64)
        sha256(chave, tam_chave, k);        /* chave longa: usa o hash dela */
    else if (tam_chave > 0)
        memcpy(k, chave, tam_chave);

    for (int i = 0; i < 64; i++)
        pad[i] = k[i] ^ 0x36;
    sha256_iniciar(&h->interno);
    sha256_atualizar(&h->interno, pad, 64);

    for (int i = 0; i < 64; i++)
        pad[i] = k[i] ^ 0x5C;
    sha256_iniciar(&h->externo);
    sha256_atualizar(&h->externo, pad, 64);
}

void hmac_sha256_atualizar(HmacSha256 *h, const unsigned char *dados, size_t n)
{
    sha256_atualizar(&h->interno, dados, n);
}

void hmac_sha256_finalizar(HmacSha256 *h, unsigned char saida[TAM_SHA256])
{
    unsigned char interno[TAM_SHA256];

    sha256_finalizar(&h->interno, interno);
    sha256_atualizar(&h->externo, interno, TAM_SHA256);
    sha256_finalizar(&h->externo, saida);
}

/* ======================= PBKDF2 ======================================== */

int pbkdf2_hmac_sha256(const unsigned char *senha, size_t tam_senha,
                       const unsigned char *sal, size_t tam_sal,
                       uint32_t iteracoes,
                       unsigned char *saida, size_t tam_saida)
{
    if (iteracoes == 0 || tam_saida == 0 || saida == NULL)
        return -1;
    if (tam_sal > 0 && sal == NULL)
        return -1;

    /* msg = sal || indice do bloco (4 bytes, big-endian) */
    unsigned char *msg = malloc(tam_sal + 4);
    if (msg == NULL)
        return -1;
    if (tam_sal > 0)
        memcpy(msg, sal, tam_sal);

    /* A chave do HMAC (a senha) e preparada UMA vez; em cada iteracao so
     * copiamos esse estado inicial em vez de recalcular tudo. */
    HmacSha256 base;
    hmac_sha256_iniciar(&base, senha, tam_senha);

    size_t blocos = (tam_saida + TAM_SHA256 - 1) / TAM_SHA256;
    for (size_t i = 1; i <= blocos; i++) {
        unsigned char u[TAM_SHA256], t[TAM_SHA256];

        msg[tam_sal]     = (unsigned char)(i >> 24);
        msg[tam_sal + 1] = (unsigned char)(i >> 16);
        msg[tam_sal + 2] = (unsigned char)(i >> 8);
        msg[tam_sal + 3] = (unsigned char)i;

        HmacSha256 h = base;
        hmac_sha256_atualizar(&h, msg, tam_sal + 4);
        hmac_sha256_finalizar(&h, u);            /* U1 */
        memcpy(t, u, TAM_SHA256);

        for (uint32_t it = 1; it < iteracoes; it++) {
            h = base;
            hmac_sha256_atualizar(&h, u, TAM_SHA256);
            hmac_sha256_finalizar(&h, u);        /* U(it+1) = HMAC(senha, U(it)) */
            for (int k = 0; k < TAM_SHA256; k++)
                t[k] ^= u[k];                    /* T = U1 ^ U2 ^ ... */
        }

        size_t ja = (i - 1) * TAM_SHA256;
        size_t resta = tam_saida - ja;
        memcpy(saida + ja, t, resta < TAM_SHA256 ? resta : TAM_SHA256);
    }

    free(msg);
    return 0;
}
