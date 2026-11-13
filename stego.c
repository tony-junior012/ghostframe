#include "stego.h"
#include "bits.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

size_t stego_capacidade_total(const Imagem *img)
{
    return imagem_total_canais(img) / 8;   /* 1 bit por canal, 8 bits por byte */
}

size_t stego_capacidade_payload(const Imagem *img)
{
    size_t total = stego_capacidade_total(img);
    return total > TAM_CABECALHO_SERIALIZADO ? total - TAM_CABECALHO_SERIALIZADO : 0;
}

/* Grava n bytes a partir do canal *pos_bit e avanca *pos_bit. */
static void gravar_bytes(Imagem *img, size_t *pos_bit,
                         const unsigned char *dados, size_t n)
{
    for (size_t i = 0; i < n * 8; i++) {
        int bit = ler_bit_msb(dados, i);                 /* bit i da mensagem */
        unsigned char *canal = imagem_canal(img, *pos_bit);
        *canal = gravar_lsb(*canal, bit);                /* troca so o bit 0 do canal */
        (*pos_bit)++;
    }
}

/* Le n bytes a partir do canal *pos_bit e avanca *pos_bit. */
static void ler_bytes(const Imagem *img, size_t *pos_bit,
                      unsigned char *destino, size_t n)
{
    memset(destino, 0, n);                               /* gravar_bit_msb parte de zeros */
    for (size_t i = 0; i < n * 8; i++) {
        const unsigned char *canal = imagem_canal(img, *pos_bit);
        gravar_bit_msb(destino, i, ler_lsb(*canal));
        (*pos_bit)++;
    }
}

int stego_embutir(Imagem *img, const Pacote *p)
{
    size_t necessario = (size_t)TAM_CABECALHO_SERIALIZADO + p->cab.tamanho;
    size_t capacidade = stego_capacidade_total(img);

    if (necessario > capacidade) {
        fprintf(stderr,
                "Erro: o conteudo nao cabe nesta imagem (precisa de %zu bytes, "
                "capacidade %zu).\n", necessario, capacidade);
        return -1;
    }

    unsigned char cab[TAM_CABECALHO_SERIALIZADO];
    serializar_cabecalho(&p->cab, cab);

    size_t pos = 0;
    gravar_bytes(img, &pos, cab, sizeof cab);
    gravar_bytes(img, &pos, p->dados, p->cab.tamanho);
    return 0;
}

Pacote *stego_extrair(const Imagem *img, StatusExtracao *status)
{
    StatusExtracao st = EXTRACAO_OK;
    Pacote *p = NULL;

    if (stego_capacidade_total(img) < TAM_CABECALHO_SERIALIZADO) {
        st = EXTRACAO_SEM_MENSAGEM;
        goto fim;
    }

    unsigned char bruto[TAM_CABECALHO_SERIALIZADO];
    Cabecalho cab;
    size_t pos = 0;

    ler_bytes(img, &pos, bruto, sizeof bruto);
    if (!desserializar_cabecalho(bruto, &cab)) {
        st = EXTRACAO_SEM_MENSAGEM;
        goto fim;
    }
    /* O cabecalho veio de bits da imagem: pode ser lixo. Valide antes de alocar. */
    if (cab.tamanho > TAM_PAYLOAD_MAX ||
        (size_t)cab.tamanho > stego_capacidade_payload(img)) {
        st = EXTRACAO_TAMANHO_INVALIDO;
        goto fim;
    }

    p = calloc(1, sizeof *p);
    if (p == NULL) {
        st = EXTRACAO_SEM_MEMORIA;
        goto fim;
    }
    p->cab = cab;
    p->dados = malloc((size_t)cab.tamanho + 1);
    if (p->dados == NULL) {
        st = EXTRACAO_SEM_MEMORIA;
        liberar_pacote(p);
        p = NULL;
        goto fim;
    }
    ler_bytes(img, &pos, p->dados, cab.tamanho);
    p->dados[cab.tamanho] = '\0';

    if (!pacote_crc_confere(p)) {
        st = EXTRACAO_CORROMPIDO;
        liberar_pacote(p);
        p = NULL;
    }

fim:
    if (status != NULL)
        *status = st;
    return p;
}
