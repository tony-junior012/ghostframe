#ifndef STEGO_H
#define STEGO_H

#include <stddef.h>
#include "imagem.h"
#include "pacote.h"

typedef enum {
    EXTRACAO_OK = 0,
    EXTRACAO_SEM_MENSAGEM,      /* assinatura nao encontrada */
    EXTRACAO_TAMANHO_INVALIDO,  /* cabecalho promete mais do que cabe na imagem */
    EXTRACAO_CORROMPIDO,        /* CRC nao confere: dados alterados OU senha incorreta */
    EXTRACAO_SEM_MEMORIA,
    EXTRACAO_SENHA_NECESSARIA   /* o pacote esta cifrado e nenhuma senha foi informada */
} StatusExtracao;

/* Quantos bytes cabem na imagem usando 1 bit por canal (cabecalho incluido). */
size_t stego_capacidade_total(const Imagem *img);
/* Quantos bytes sobram para o conteudo, ja descontado o cabecalho. */
size_t stego_capacidade_payload(const Imagem *img);

/* ---- Modo aberto: sem senha, bits em sequencia (visivel em ferramentas
 * externas como o StegOnline) --------------------------------------------- */

/* Grava cabecalho + dados nos bits menos significativos, em ordem visual.
 * Devolve 0 se ok e -1 se nao couber. */
int stego_embutir(Imagem *img, const Pacote *p);

/* Le de volta. Devolve NULL e preenche *status se nao houver pacote valido.
 * status pode ser NULL. O chamador libera o resultado com liberar_pacote. */
Pacote *stego_extrair(const Imagem *img, StatusExtracao *status);

/* ---- Modo protegido ------------------------------------------------------
 * senha NULL ou "" : igual ao modo aberto.
 * senha informada  : o conteudo e cifrado com ChaCha20 (chave derivada da
 *                    senha com PBKDF2 e um sal aleatorio guardado no cabecalho).
 * espalhar != 0    : alem de cifrar, os bits do conteudo vao para posicoes
 *                    pseudoaleatorias que so quem tem a senha sabe recalcular.
 *                    Exige senha.
 * O cabecalho (90 bytes) fica sempre no comeco, em sequencia, e nao e cifrado:
 * ele diz se ha mensagem e como le-la. O Pacote recebido nao e alterado. */
int stego_embutir_ex(Imagem *img, const Pacote *p, const char *senha, int espalhar);
Pacote *stego_extrair_ex(const Imagem *img, const char *senha, StatusExtracao *status);

#endif /* STEGO_H */
