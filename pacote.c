#include "pacote.h"
#include "bits.h"
#include "checksum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Pacote *criar_pacote(TipoPacote tipo, const char *nome_arquivo,
                     const unsigned char *dados, size_t tamanho)
{
    if (tamanho > TAM_PAYLOAD_MAX) {
        fprintf(stderr, "Erro: conteudo grande demais (%zu bytes; maximo %u).\n",
                tamanho, TAM_PAYLOAD_MAX);
        return NULL;
    }
    if (tamanho > 0 && dados == NULL) {
        fprintf(stderr, "Erro: dados ausentes.\n");
        return NULL;
    }

    Pacote *p = calloc(1, sizeof *p);
    if (p == NULL) {
        fprintf(stderr, "Erro: sem memoria para o pacote.\n");
        return NULL;
    }

    p->dados = malloc(tamanho + 1);          /* +1: terminador '\0' */
    if (p->dados == NULL) {
        fprintf(stderr, "Erro: sem memoria para os dados do pacote.\n");
        free(p);
        return NULL;
    }
    if (tamanho > 0)
        memcpy(p->dados, dados, tamanho);
    p->dados[tamanho] = '\0';

    p->cab.assinatura = ASSINATURA_PACOTE;
    p->cab.versao = VERSAO_PACOTE;
    p->cab.tipo = (uint8_t)tipo;
    p->cab.tamanho = (uint32_t)tamanho;
    p->cab.crc = crc32_calcular(p->dados, tamanho);
    if (nome_arquivo != NULL)
        snprintf(p->cab.nome_arquivo, sizeof p->cab.nome_arquivo, "%s", nome_arquivo);
    return p;
}

void liberar_pacote(Pacote *p)
{
    if (p == NULL)
        return;
    free(p->dados);
    free(p);
}

int pacote_crc_confere(const Pacote *p)
{
    return crc32_calcular(p->dados, p->cab.tamanho) == p->cab.crc;
}

void serializar_cabecalho(const Cabecalho *cab, unsigned char saida[TAM_CABECALHO_SERIALIZADO])
{
    /* Layout: [0..3] assinatura | [4] versao | [5] tipo | [6] flags |
     *         [7..18] sal | [19..22] tamanho | [23..26] crc | [27..89] nome */
    unsigned char *p = saida;

    escrever_u32_le(p, cab->assinatura);  p += 4;
    *p++ = cab->versao;
    *p++ = cab->tipo;
    *p++ = cab->flags;
    memcpy(p, cab->sal, TAM_SAL);         p += TAM_SAL;
    escrever_u32_le(p, cab->tamanho);     p += 4;
    escrever_u32_le(p, cab->crc);         p += 4;
    memcpy(p, cab->nome_arquivo, TAM_NOME_ARQUIVO);
}

int desserializar_cabecalho(const unsigned char entrada[TAM_CABECALHO_SERIALIZADO], Cabecalho *cab)
{
    const unsigned char *p = entrada;

    memset(cab, 0, sizeof *cab);
    cab->assinatura = ler_u32_le(p);      p += 4;
    cab->versao = *p++;
    cab->tipo = *p++;
    cab->flags = *p++;
    memcpy(cab->sal, p, TAM_SAL);         p += TAM_SAL;
    cab->tamanho = ler_u32_le(p);         p += 4;
    cab->crc = ler_u32_le(p);             p += 4;
    memcpy(cab->nome_arquivo, p, TAM_NOME_ARQUIVO);
    cab->nome_arquivo[TAM_NOME_ARQUIVO - 1] = '\0';   /* nunca confie em texto vindo de fora */

    return cab->assinatura == ASSINATURA_PACOTE && cab->versao == VERSAO_PACOTE;
}

void imprimir_cabecalho(Cabecalho c)
{
    static const char *nomes[] = { "texto", "arquivo", "rastreio", "selo" };
    const char *tipo = c.tipo < 4 ? nomes[c.tipo] : "desconhecido";

    printf("  Tipo ........: %s\n", tipo);
    printf("  Versao ......: %u\n", (unsigned)c.versao);
    printf("  Tamanho .....: %u bytes\n", (unsigned)c.tamanho);
    printf("  CRC-32 ......: %08X\n", (unsigned)c.crc);
    printf("  Protecao ....: %s%s\n",
           (c.flags & FLAG_CIFRADO) ? "cifrado (ChaCha20)" : "sem cifra",
           (c.flags & FLAG_ESPALHADO) ? ", bits espalhados" : "");
    if (c.nome_arquivo[0] != '\0')
        printf("  Nome ........: %s\n", c.nome_arquivo);
}
