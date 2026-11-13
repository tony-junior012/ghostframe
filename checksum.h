#ifndef CHECKSUM_H
#define CHECKSUM_H

#include <stddef.h>
#include <stdint.h>

/* CRC-32 (o mesmo do ZIP, PNG e zlib). Valor de referencia:
 * crc32_calcular("123456789", 9) == 0xCBF43926 */
uint32_t crc32_calcular(const unsigned char *dados, size_t tamanho);

#endif /* CHECKSUM_H */
