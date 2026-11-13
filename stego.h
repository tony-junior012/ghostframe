#ifndef STEGO_H
#define STEGO_H

#include <stddef.h>
#include "imagem.h"
#include "pacote.h"

typedef enum {
    EXTRACAO_OK = 0,
    EXTRACAO_SEM_MENSAGEM,      /* assinatura nao encontrada */
    EXTRACAO_TAMANHO_INVALIDO,  /* cabecalho promete mais do que cabe na imagem */
    EXTRACAO_CORROMPIDO,        /* CRC nao confere */
    EXTRACAO_SEM_MEMORIA
} StatusExtracao;

/* Quantos bytes cabem na imagem usando 1 bit por canal (cabecalho incluido). */
size_t stego_capacidade_total(const Imagem *img);
/* Quantos bytes sobram para o conteudo, ja descontado o cabecalho. */
size_t stego_capacidade_payload(const Imagem *img);

/* Grava cabecalho + dados nos bits menos significativos, em ordem visual.
 * Devolve 0 se ok e -1 se nao couber. */
int stego_embutir(Imagem *img, const Pacote *p);

/* Le de volta. Devolve NULL e preenche *status se nao houver pacote valido.
 * status pode ser NULL. O chamador libera o resultado com liberar_pacote. */
Pacote *stego_extrair(const Imagem *img, StatusExtracao *status);

#endif /* STEGO_H */
