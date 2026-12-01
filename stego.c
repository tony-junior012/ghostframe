#include "stego.h"
#include "aleatorio.h"
#include "bits.h"
#include "cifra.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* O cabecalho ocupa os primeiros 90*8 = 720 canais. O conteudo vem depois. */
#define CANAIS_CABECALHO ((size_t)TAM_CABECALHO_SERIALIZADO * 8)
/* O espalhamento guarda posicoes em uint32_t; limita o tamanho da imagem. */
#define MAX_CANAIS_ESPALHAR 0x7FFFFFFFu

size_t stego_capacidade_total(const Imagem *img)
{
    return imagem_total_canais(img) / 8;   /* 1 bit por canal, 8 bits por byte */
}

size_t stego_capacidade_payload(const Imagem *img)
{
    size_t total = stego_capacidade_total(img);
    return total > TAM_CABECALHO_SERIALIZADO ? total - TAM_CABECALHO_SERIALIZADO : 0;
}

/* ======================= Modo sequencial =============================== */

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

/* ======================= Modo espalhado ================================ */

/* Devolve um vetor "pos" em que pos[k] diz em qual canal (contado a partir do
 * fim do cabecalho) vai o bit k do conteudo. E um embaralhamento de Fisher-Yates
 * dos canais livres, guiado pelo gerador pseudoaleatorio da senha: so os
 * primeiros "bits" elementos sao sorteados (embaralhamento parcial). */
static uint32_t *montar_posicoes(const ChavesDerivadas *k, size_t total_canais, size_t bits)
{
    if (total_canais <= CANAIS_CABECALHO)
        return NULL;
    size_t livres = total_canais - CANAIS_CABECALHO;
    if (livres > MAX_CANAIS_ESPALHAR) {
        fprintf(stderr, "Erro: imagem grande demais para espalhar os bits.\n");
        return NULL;
    }
    if (bits > livres)
        return NULL;

    uint32_t *pos = malloc((livres > 0 ? livres : 1) * sizeof *pos);
    if (pos == NULL) {
        fprintf(stderr, "Erro: sem memoria para espalhar os bits.\n");
        return NULL;
    }
    for (size_t i = 0; i < livres; i++)
        pos[i] = (uint32_t)i;

    GeradorPseudo g;
    gerador_iniciar(&g, k->chave, k->nonce_perm);
    for (size_t i = 0; i < bits; i++) {
        size_t j = i + gerador_abaixo(&g, (uint32_t)(livres - i));
        uint32_t tmp = pos[i];
        pos[i] = pos[j];
        pos[j] = tmp;
    }
    return pos;
}

static void gravar_em_posicoes(Imagem *img, const uint32_t *pos,
                               const unsigned char *dados, size_t n)
{
    for (size_t k = 0; k < n * 8; k++) {
        unsigned char *canal = imagem_canal(img, CANAIS_CABECALHO + pos[k]);
        *canal = gravar_lsb(*canal, ler_bit_msb(dados, k));
    }
}

static void ler_de_posicoes(const Imagem *img, const uint32_t *pos,
                            unsigned char *destino, size_t n)
{
    memset(destino, 0, n);
    for (size_t k = 0; k < n * 8; k++) {
        const unsigned char *canal = imagem_canal(img, CANAIS_CABECALHO + pos[k]);
        gravar_bit_msb(destino, k, ler_lsb(*canal));
    }
}

/* ======================= Embutir ======================================= */

int stego_embutir_ex(Imagem *img, const Pacote *p, const char *senha, int espalhar)
{
    /* Variaveis no topo: o "goto fim" nao pode pular uma declaracao com valor inicial. */
    int cifrar = senha != NULL && senha[0] != '\0';
    size_t necessario, capacidade;
    Cabecalho cab;
    ChavesDerivadas chaves;
    unsigned char *cifrado = NULL;
    uint32_t *posicoes = NULL;
    const unsigned char *a_gravar;
    unsigned char bruto[TAM_CABECALHO_SERIALIZADO];
    size_t pos_bit = 0;
    int resultado = -1;

    if (espalhar && !cifrar) {
        fprintf(stderr, "Erro: espalhar os bits exige uma senha.\n");
        return -1;
    }

    necessario = (size_t)TAM_CABECALHO_SERIALIZADO + p->cab.tamanho;
    capacidade = stego_capacidade_total(img);
    if (necessario > capacidade) {
        fprintf(stderr,
                "Erro: o conteudo nao cabe nesta imagem (precisa de %zu bytes, "
                "capacidade %zu).\n", necessario, capacidade);
        return -1;
    }

    /* Prepara TUDO antes de mexer na imagem: se algo falhar, ela continua intacta. */
    cab = p->cab;
    cab.flags = 0;
    a_gravar = p->dados;

    if (cifrar) {
        bytes_aleatorios(cab.sal, TAM_SAL);              /* sal novo a cada mensagem */
        if (derivar_chaves(senha, cab.sal, &chaves) != 0) {
            fprintf(stderr, "Erro: falha ao derivar a chave da senha (sem memoria?).\n");
            return -1;
        }
        cab.flags |= FLAG_CIFRADO;

        cifrado = malloc((size_t)p->cab.tamanho + 1);
        if (cifrado == NULL) {
            fprintf(stderr, "Erro: sem memoria para cifrar.\n");
            return -1;
        }
        chacha20_xor(chaves.chave, chaves.nonce_cifra, 1,
                     p->dados, cifrado, p->cab.tamanho);
        a_gravar = cifrado;

        if (espalhar) {
            cab.flags |= FLAG_ESPALHADO;
            posicoes = montar_posicoes(&chaves, imagem_total_canais(img),
                                       (size_t)p->cab.tamanho * 8);
            if (posicoes == NULL)
                goto fim;
        }
    }

    /* O cabecalho sempre vai em sequencia, no comeco. */
    serializar_cabecalho(&cab, bruto);
    gravar_bytes(img, &pos_bit, bruto, sizeof bruto);

    if (posicoes != NULL)
        gravar_em_posicoes(img, posicoes, a_gravar, p->cab.tamanho);
    else
        gravar_bytes(img, &pos_bit, a_gravar, p->cab.tamanho);
    resultado = 0;

fim:
    memset(&chaves, 0, sizeof chaves);
    free(cifrado);
    free(posicoes);
    return resultado;
}

int stego_embutir(Imagem *img, const Pacote *p)
{
    return stego_embutir_ex(img, p, NULL, 0);
}

/* ======================= Extrair ======================================= */

Pacote *stego_extrair_ex(const Imagem *img, const char *senha, StatusExtracao *status)
{
    StatusExtracao st = EXTRACAO_OK;
    Pacote *p = NULL;
    unsigned char bruto[TAM_CABECALHO_SERIALIZADO];
    Cabecalho cab;
    ChavesDerivadas chaves;
    uint32_t *posicoes = NULL;
    size_t pos_bit = 0;
    int tem_senha = senha != NULL && senha[0] != '\0';

    memset(&chaves, 0, sizeof chaves);

    if (stego_capacidade_total(img) < TAM_CABECALHO_SERIALIZADO) {
        st = EXTRACAO_SEM_MENSAGEM;
        goto fim;
    }

    ler_bytes(img, &pos_bit, bruto, sizeof bruto);
    if (!desserializar_cabecalho(bruto, &cab)) {
        st = EXTRACAO_SEM_MENSAGEM;
        goto fim;
    }
    /* Flags desconhecidas, ou espalhado sem cifra, nao sao algo que nos gravamos. */
    if ((cab.flags & ~(FLAG_CIFRADO | FLAG_ESPALHADO)) != 0 ||
        ((cab.flags & FLAG_ESPALHADO) && !(cab.flags & FLAG_CIFRADO))) {
        st = EXTRACAO_SEM_MENSAGEM;
        goto fim;
    }
    /* O cabecalho veio de bits da imagem: pode ser lixo. Valide antes de alocar. */
    if (cab.tamanho > TAM_PAYLOAD_MAX ||
        (size_t)cab.tamanho > stego_capacidade_payload(img)) {
        st = EXTRACAO_TAMANHO_INVALIDO;
        goto fim;
    }
    if ((cab.flags & FLAG_CIFRADO) && !tem_senha) {
        st = EXTRACAO_SENHA_NECESSARIA;
        goto fim;
    }

    if (cab.flags & FLAG_CIFRADO) {
        if (derivar_chaves(senha, cab.sal, &chaves) != 0) {
            st = EXTRACAO_SEM_MEMORIA;
            goto fim;
        }
        if (cab.flags & FLAG_ESPALHADO) {
            posicoes = montar_posicoes(&chaves, imagem_total_canais(img),
                                       (size_t)cab.tamanho * 8);
            if (posicoes == NULL) {
                st = EXTRACAO_SEM_MEMORIA;
                goto fim;
            }
        }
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

    if (posicoes != NULL)
        ler_de_posicoes(img, posicoes, p->dados, cab.tamanho);
    else
        ler_bytes(img, &pos_bit, p->dados, cab.tamanho);

    if (cab.flags & FLAG_CIFRADO)       /* o mesmo XOR decifra */
        chacha20_xor(chaves.chave, chaves.nonce_cifra, 1, p->dados, p->dados, cab.tamanho);
    p->dados[cab.tamanho] = '\0';

    if (!pacote_crc_confere(p)) {       /* senha errada tambem cai aqui */
        st = EXTRACAO_CORROMPIDO;
        liberar_pacote(p);
        p = NULL;
    }

fim:
    memset(&chaves, 0, sizeof chaves);
    free(posicoes);
    if (status != NULL)
        *status = st;
    return p;
}

Pacote *stego_extrair(const Imagem *img, StatusExtracao *status)
{
    return stego_extrair_ex(img, NULL, status);
}
