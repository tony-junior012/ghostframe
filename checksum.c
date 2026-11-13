#include "checksum.h"

/* Versao bit a bit: mais lenta que a versao com tabela, porem cabe em 10
 * linhas e da para explicar. 0xEDB88320 e o polinomio do CRC-32 escrito
 * com os bits invertidos (forma "refletida"). */
uint32_t crc32_calcular(const unsigned char *dados, size_t tamanho)
{
    uint32_t crc = 0xFFFFFFFFu;

    for (size_t i = 0; i < tamanho; i++) {
        crc ^= dados[i];
        for (int k = 0; k < 8; k++) {
            /* Se o bit 0 e 1: desloca e aplica o polinomio (XOR).
             * Se e 0: so desloca. A mascara -(crc & 1) vale 0xFFFFFFFF
             * ou 0, o que evita um if dentro do laco. */
            uint32_t mascara = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & mascara);
        }
    }
    return ~crc;
}
