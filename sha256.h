#ifndef SHA256_H
#define SHA256_H

#include <stddef.h>
#include <stdint.h>

/* SHA-256 (FIPS 180-4), HMAC-SHA256 (RFC 2104) e PBKDF2 (RFC 8018).
 * Implementados do zero para estudo e conferidos contra vetores oficiais
 * e contra a biblioteca padrao do Python (hashlib/hmac). */

#define TAM_SHA256 32

/* Contexto de um calculo em andamento: permite alimentar os dados aos
 * pedacos (a imagem inteira nao precisa caber em um unico vetor). */
typedef struct {
    uint32_t      h[8];       /* estado interno: 8 palavras de 32 bits */
    uint64_t      total;      /* quantos bytes ja entraram */
    unsigned char bloco[64];  /* bytes que ainda nao completaram um bloco */
    size_t        no_bloco;
} Sha256;

void sha256_iniciar(Sha256 *c);
void sha256_atualizar(Sha256 *c, const unsigned char *dados, size_t n);
void sha256_finalizar(Sha256 *c, unsigned char saida[TAM_SHA256]);
/* Atalho: tudo de uma vez. */
void sha256(const unsigned char *dados, size_t n, unsigned char saida[TAM_SHA256]);

/* HMAC: "hash com chave". So quem conhece a chave consegue produzir o
 * mesmo resultado para a mesma mensagem. */
typedef struct {
    Sha256 interno;   /* ja absorveu (chave XOR 0x36) */
    Sha256 externo;   /* ja absorveu (chave XOR 0x5C) */
} HmacSha256;

void hmac_sha256_iniciar(HmacSha256 *h, const unsigned char *chave, size_t tam_chave);
void hmac_sha256_atualizar(HmacSha256 *h, const unsigned char *dados, size_t n);
void hmac_sha256_finalizar(HmacSha256 *h, unsigned char saida[TAM_SHA256]);

/* PBKDF2-HMAC-SHA256: transforma uma senha em bytes de chave, repetindo o
 * HMAC "iteracoes" vezes para deixar o teste de muitas senhas lento.
 * Devolve 0 se ok, -1 se parametros invalidos ou sem memoria. */
int pbkdf2_hmac_sha256(const unsigned char *senha, size_t tam_senha,
                       const unsigned char *sal, size_t tam_sal,
                       uint32_t iteracoes,
                       unsigned char *saida, size_t tam_saida);

#endif /* SHA256_H */
