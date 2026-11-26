#ifndef PACOTE_H
#define PACOTE_H

#include <stddef.h>
#include <stdint.h>

#include "cifra.h"   /* TAM_SAL */

/* "GFR1" em ASCII (G=0x47 F=0x46 R=0x52 1=0x31), guardado little-endian:
 * os quatro primeiros bytes escondidos na imagem sao literalmente G F R 1. */
#define ASSINATURA_PACOTE   0x31524647u
#define VERSAO_PACOTE       2          /* v2: acrescentou "flags" (semana 2) */
#define TAM_NOME_ARQUIVO    63
#define TAM_PAYLOAD_MAX     (64u * 1024u * 1024u)  /* teto de seguranca: 64 MiB */

/* Tamanho do cabecalho GRAVADO na imagem: 4+1+1+1+12+4+4+63 = 90.
 * Nao e sizeof(Cabecalho): o compilador pode inserir preenchimento na struct. */
#define TAM_CABECALHO_SERIALIZADO 90

typedef enum {
    TIPO_TEXTO    = 0,
    TIPO_ARQUIVO  = 1,
    TIPO_RASTREIO = 2,
    TIPO_SELO     = 3
} TipoPacote;

/* Bits do campo "flags". */
#define FLAG_CIFRADO    0x01   /* conteudo cifrado com ChaCha20 (exige senha) */
#define FLAG_ESPALHADO  0x02   /* bits do conteudo espalhados por posicoes pseudoaleatorias */

typedef struct {
    uint32_t assinatura;                 /* "ha mensagem aqui?" */
    uint8_t  versao;
    uint8_t  tipo;
    uint8_t  flags;                      /* FLAG_CIFRADO | FLAG_ESPALHADO */
    uint8_t  sal[TAM_SAL];               /* sal do PBKDF2 (aleatorio por mensagem) */
    uint32_t tamanho;                    /* bytes do payload */
    uint32_t crc;                        /* CRC-32 do payload ORIGINAL (antes de cifrar) */
    char     nome_arquivo[TAM_NOME_ARQUIVO];
} Cabecalho;

typedef struct {
    Cabecalho      cab;                  /* struct aninhada */
    unsigned char *dados;                /* alocado com malloc; tem 1 byte extra (=0)
                                            alem de cab.tamanho, para tratar texto como string */
} Pacote;

/* Cria um pacote copiando os dados. nome_arquivo pode ser NULL. NULL se erro. */
Pacote *criar_pacote(TipoPacote tipo, const char *nome_arquivo,
                     const unsigned char *dados, size_t tamanho);
void    liberar_pacote(Pacote *p);                      /* aceita NULL */
int     pacote_crc_confere(const Pacote *p);            /* 1 = integro */

/* Cabecalho <-> bytes (campo a campo, little-endian). */
void serializar_cabecalho(const Cabecalho *cab, unsigned char saida[TAM_CABECALHO_SERIALIZADO]);
/* Devolve 1 se a assinatura e a versao conferem, 0 caso contrario. */
int  desserializar_cabecalho(const unsigned char entrada[TAM_CABECALHO_SERIALIZADO], Cabecalho *cab);

/* Struct passada POR VALOR (copia): so le, nunca precisa alterar. */
void imprimir_cabecalho(Cabecalho c);

#endif /* PACOTE_H */
