#include "aleatorio.h"
#include "sha256.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>      /* BCryptGenRandom: gerador criptografico do Windows */
#endif

static uint64_t contador_global = 0;   /* garante valores distintos na mesma chamada de tempo */

void bytes_aleatorios(unsigned char *dest, size_t n)
{
#ifdef _WIN32
    /* No Windows nao existe /dev/urandom: pedimos ao proprio sistema.
     * BCRYPT_USE_SYSTEM_PREFERRED_RNG = usa o gerador padrao do Windows. */
    if (n <= 0xFFFFFFFFu &&
        BCryptGenRandom(NULL, dest, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0)
        return;
#endif
    FILE *f = fopen("/dev/urandom", "rb");
    if (f != NULL) {
        size_t lido = fread(dest, 1, n, f);
        fclose(f);
        if (lido == n)
            return;
    }

    /* Plano B: gera blocos de 32 bytes a partir de fontes variaveis. */
    size_t feitos = 0;
    while (feitos < n) {
        unsigned char semente[40];
        unsigned char bloco[TAM_SHA256];
        uint64_t campos[5];
        int local = 0;

        campos[0] = (uint64_t)time(NULL);
        campos[1] = (uint64_t)clock();
        campos[2] = (uint64_t)(uintptr_t)&local;     /* varia com o endereco da pilha */
        campos[3] = (uint64_t)(uintptr_t)dest;       /* varia com o endereco do heap */
        campos[4] = ++contador_global;
        memcpy(semente, campos, sizeof semente);

        sha256(semente, sizeof semente, bloco);

        size_t resta = n - feitos;
        memcpy(dest + feitos, bloco, resta < sizeof bloco ? resta : sizeof bloco);
        feitos += resta < sizeof bloco ? resta : sizeof bloco;
    }
}
