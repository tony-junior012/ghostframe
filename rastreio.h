#ifndef RASTREIO_H
#define RASTREIO_H

#include "imagem.h"

/* Rastreador de vazamentos: uma copia da imagem para cada destinatario, cada
 * uma com um identificador unico escondido. Se uma copia vazar, extrair o
 * identificador revela de quem ela veio. */

#define TAM_NOME_DEST   64
#define TAM_EMAIL_DEST  64
#define TAM_ID_COPIA    15      /* "GF-" + 12 hexadecimais */
#define TAM_ARQ_DEST    256
#define MAX_DESTINATARIOS 10000

typedef struct {
    char nome[TAM_NOME_DEST];
    char email[TAM_EMAIL_DEST];
    char id[TAM_ID_COPIA + 1];          /* preenchido ao gerar as copias */
    char arquivo[TAM_ARQ_DEST];         /* caminho da copia gerada */
} Destinatario;

typedef enum {
    RASTREIO_OK = 0,
    RASTREIO_SEM_ID,           /* a imagem nao tem identificador de copia */
    RASTREIO_SENHA,            /* cifrado: senha ausente ou errada */
    RASTREIO_ID_DESCONHECIDO   /* ID valido, mas nao consta no arquivo do lote */
} StatusRastreio;

/* Le um CSV "nome;email" (ou separado por virgula), uma pessoa por linha.
 * Ignora linhas vazias e um cabecalho que comece com "nome". Devolve o vetor
 * (malloc; o chamador faz free) e grava a quantidade. NULL se erro/vazio. */
Destinatario *rastreio_carregar_csv(const char *caminho, int *quantidade);

/* Gera uma copia por destinatario dentro de "pasta" (criada se preciso):
 *   <pasta>/<nome_da_imagem>_<destinatario>.bmp
 * senha NULL/"" = ID legivel; com senha o ID e cifrado (e espalhado, se
 * "espalhar"). Acrescenta ao arquivo do lote (id;nome;email;arquivo), o
 * "livro-razao" usado depois para identificar; lotes anteriores sao mantidos e
 * copias ja existentes nao sao sobrescritas. Devolve quantas copias gerou
 * ou -1 se nada pode ser feito. Preenche id e arquivo em cada destinatario. */
int rastreio_gerar(const Imagem *original, const char *nome_base, Destinatario *lista,
                   int quantidade, const char *pasta, const char *senha, int espalhar,
                   const char *arquivo_lote);

/* Extrai o ID de uma imagem suspeita. Se arquivo_lote nao for NULL, procura o
 * dono do ID e preenche *achado. */
StatusRastreio rastreio_identificar(const Imagem *suspeita, const char *senha,
                                    const char *arquivo_lote, char id_saida[TAM_ID_COPIA + 1],
                                    Destinatario *achado);

#endif /* RASTREIO_H */
