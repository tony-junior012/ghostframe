#ifndef CIFRA_H
#define CIFRA_H

#include <stddef.h>
#include <stdint.h>

#define TAM_CHAVE        32   /* ChaCha20 usa chave de 256 bits */
#define TAM_NONCE_CHACHA 12   /* e "nonce" de 96 bits */
#define TAM_SAL          12   /* sal aleatorio guardado no cabecalho do pacote */

/* Numero padrao de repeticoes do PBKDF2. Mais repeticoes = mais lento para
 * quem tenta adivinhar a senha (e para voce, a cada operacao: cerca de 0,3 s
 * sem otimizacao). */
#define KDF_ITERACOES_PADRAO 100000u

/* Muda o numero de repeticoes. SO PARA TESTES: imagens criadas com um valor
 * nao sao lidas com outro. Passar 0 volta ao padrao. */
void cifra_definir_iteracoes(uint32_t iteracoes);

/* ---- ChaCha20 (RFC 8439) ----------------------------------------------
 * Cifra de fluxo: gera uma sequencia de bytes (keystream) a partir de
 * chave + nonce + contador, e cifra fazendo XOR com os dados. Como
 * (x XOR k) XOR k = x, a MESMA funcao cifra e decifra. */

/* Gera 1 bloco de 64 bytes do keystream. */
void chacha20_bloco(const uint8_t chave[TAM_CHAVE], uint32_t contador,
                    const uint8_t nonce[TAM_NONCE_CHACHA], uint8_t saida[64]);

/* Cifra/decifra n bytes. "entrada" e "saida" podem ser o mesmo vetor. */
void chacha20_xor(const uint8_t chave[TAM_CHAVE], const uint8_t nonce[TAM_NONCE_CHACHA],
                  uint32_t contador_inicial,
                  const uint8_t *entrada, uint8_t *saida, size_t n);

/* ---- Chaves derivadas da senha ---------------------------------------- */
typedef struct {
    uint8_t chave[TAM_CHAVE];                 /* chave do ChaCha20 e do HMAC do selo */
    uint8_t nonce_cifra[TAM_NONCE_CHACHA];    /* nonce da cifragem do conteudo */
    uint8_t nonce_perm[TAM_NONCE_CHACHA];     /* nonce do gerador de posicoes (espalhamento) */
} ChavesDerivadas;

/* PBKDF2-HMAC-SHA256(senha, sal, iteracoes) -> 56 bytes, repartidos em
 * chave (32) + nonce da cifra (12) + nonce do gerador (12).
 * Devolve 0 se ok, -1 em erro. */
int derivar_chaves(const char *senha, const uint8_t sal[TAM_SAL], ChavesDerivadas *saida);

/* ---- Gerador pseudoaleatorio (usa o keystream do ChaCha20) ------------ */
typedef struct {
    uint8_t  chave[TAM_CHAVE];
    uint8_t  nonce[TAM_NONCE_CHACHA];
    uint32_t contador;
    uint8_t  buffer[64];
    int      pos;                         /* proximo byte livre em buffer */
} GeradorPseudo;

void     gerador_iniciar(GeradorPseudo *g, const uint8_t chave[TAM_CHAVE],
                         const uint8_t nonce[TAM_NONCE_CHACHA]);
uint32_t gerador_proximo_u32(GeradorPseudo *g);
/* Numero uniforme em [0, n). Exige n >= 1. Usa rejeicao para nao favorecer
 * valores baixos (o "vies do modulo"). */
uint32_t gerador_abaixo(GeradorPseudo *g, uint32_t n);

#endif /* CIFRA_H */
