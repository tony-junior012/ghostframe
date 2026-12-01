#include "rastreio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aleatorio.h"
#include "arquivo.h"
#include "pacote.h"
#include "stego.h"

/* ---- Leitura do CSV ---------------------------------------------------- */

static void copiar_limpo(char *destino, size_t cap, const char *ini, const char *fim)
{
    while (ini < fim && (*ini == ' ' || *ini == '\t'))
        ini++;
    while (fim > ini && (fim[-1] == ' ' || fim[-1] == '\t' || fim[-1] == '\r'))
        fim--;
    size_t n = (size_t)(fim - ini);
    if (n >= cap)
        n = cap - 1;
    memcpy(destino, ini, n);
    destino[n] = '\0';
    for (char *p = destino; *p != '\0'; p++)      /* ';' separa campos no livro-razao */
        if (*p == ';' || *p == '\n')
            *p = ' ';
}

/* 1 se os n bytes formam texto UTF-8 valido. */
static int utf8_valido(const unsigned char *t, size_t n)
{
    size_t i = 0;
    while (i < n) {
        unsigned char c = t[i];
        size_t extras = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2
                      : (c & 0xF8) == 0xF0 ? 3 : 4;
        if (extras == 4 || i + extras >= n)
            return 0;
        for (size_t k = 1; k <= extras; k++)
            if ((t[i + k] & 0xC0) != 0x80)             /* continuacao: 10xxxxxx */
                return 0;
        i += extras + 1;
    }
    return 1;
}

/* Um CSV de verdade so tem texto. Se o arquivo tiver byte zero ou outro codigo
 * de controle, e um arquivo binario (uma imagem, um PDF) escolhido por engano. */
static int parece_texto(const unsigned char *t, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (t[i] < 32 && t[i] != '\t' && t[i] != '\r' && t[i] != '\n')
            return 0;
    return 1;
}

/* O Excel em portugues costuma salvar CSV em Windows-1252, em que cada acento
 * e um unico byte. Converte para UTF-8 (cada byte >= 0x80 vira 2 bytes).
 * Devolve um vetor novo (malloc) ou NULL sem memoria. */
static unsigned char *latin1_para_utf8(const unsigned char *t, size_t n)
{
    unsigned char *s = malloc(2 * n + 1);
    if (s == NULL) {
        fprintf(stderr, "Erro: sem memoria para converter o CSV.\n");
        return NULL;
    }
    size_t j = 0;
    for (size_t i = 0; i < n; i++) {
        if (t[i] < 0x80) {
            s[j++] = t[i];
        } else {
            s[j++] = (unsigned char)(0xC0 | (t[i] >> 6));
            s[j++] = (unsigned char)(0x80 | (t[i] & 0x3F));
        }
    }
    s[j] = '\0';
    return s;
}

Destinatario *rastreio_carregar_csv(const char *caminho, int *quantidade)
{
    size_t tam = 0;
    unsigned char *texto = arquivo_ler_tudo(caminho, 4u * 1024u * 1024u, &tam);
    if (texto == NULL)
        return NULL;
    if (!parece_texto(texto, tam)) {
        fprintf(stderr, "Erro: '%s' nao e um arquivo de texto CSV (nome;email).\n", caminho);
        free(texto);
        return NULL;
    }
    if (!utf8_valido(texto, tam)) {
        unsigned char *convertido = latin1_para_utf8(texto, tam);
        free(texto);
        if (convertido == NULL)
            return NULL;
        texto = convertido;
    }

    int capacidade = 16, qtd = 0;
    Destinatario *lista = malloc((size_t)capacidade * sizeof *lista);
    if (lista == NULL) {
        fprintf(stderr, "Erro: sem memoria para a lista de destinatarios.\n");
        free(texto);
        return NULL;
    }

    /* Pula o BOM UTF-8 que o Excel costuma gravar. */
    char *linha = (char *)texto;
    if ((unsigned char)linha[0] == 0xEF && (unsigned char)linha[1] == 0xBB &&
        (unsigned char)linha[2] == 0xBF)
        linha += 3;

    while (*linha != '\0' && qtd < MAX_DESTINATARIOS) {
        char *fim = linha;
        while (*fim != '\0' && *fim != '\n')
            fim++;

        char *sep = linha;
        while (sep < fim && *sep != ';' && *sep != ',')
            sep++;

        int vazia = 1;
        for (char *p = linha; p < fim; p++)
            if (*p != ' ' && *p != '\t' && *p != '\r')
                vazia = 0;

        int cabecalho = (fim - linha >= 4 && (linha[0] == 'n' || linha[0] == 'N') &&
                         (linha[1] == 'o' || linha[1] == 'O') &&
                         (linha[2] == 'm' || linha[2] == 'M') &&
                         (linha[3] == 'e' || linha[3] == 'E') && qtd == 0);

        if (!vazia && !cabecalho) {
            if (qtd == capacidade) {
                Destinatario *temp = realloc(lista, (size_t)capacidade * 2 * sizeof *lista);
                if (temp == NULL) {
                    fprintf(stderr, "Erro: sem memoria para a lista de destinatarios.\n");
                    free(lista);
                    free(texto);
                    return NULL;
                }
                lista = temp;
                capacidade *= 2;
            }
            Destinatario *d = &lista[qtd++];
            memset(d, 0, sizeof *d);
            copiar_limpo(d->nome, sizeof d->nome, linha, sep);
            if (sep < fim)
                copiar_limpo(d->email, sizeof d->email, sep + 1, fim);
            if (d->nome[0] == '\0')
                snprintf(d->nome, sizeof d->nome, "destinatario%d", qtd);
        }
        linha = (*fim == '\0') ? fim : fim + 1;
    }
    free(texto);

    if (qtd == 0) {
        fprintf(stderr, "Erro: '%s' nao tem nenhum destinatario.\n", caminho);
        free(lista);
        return NULL;
    }
    *quantidade = qtd;
    return lista;
}

/* ---- Geracao das copias ------------------------------------------------ */

static void novo_id(char id[TAM_ID_COPIA + 1])
{
    unsigned char b[6];
    bytes_aleatorios(b, sizeof b);
    snprintf(id, TAM_ID_COPIA + 1, "GF-%02X%02X%02X%02X%02X%02X",
             b[0], b[1], b[2], b[3], b[4], b[5]);
}

static int id_repetido(const Destinatario *lista, int ate, const char *id)
{
    for (int i = 0; i < ate; i++)
        if (strcmp(lista[i].id, id) == 0)
            return 1;
    return 0;
}

int rastreio_gerar(const Imagem *original, const char *nome_base, Destinatario *lista,
                   int quantidade, const char *pasta, const char *senha, int espalhar,
                   const char *arquivo_lote)
{
    if (quantidade <= 0) {
        fprintf(stderr, "Erro: a lista de destinatarios esta vazia.\n");
        return -1;
    }
    if (stego_capacidade_payload(original) < TAM_ID_COPIA) {
        fprintf(stderr, "Erro: a imagem e pequena demais para receber o identificador "
                        "(cabem %zu bytes; sao precisos %d).\n",
                stego_capacidade_payload(original), TAM_ID_COPIA);
        return -1;
    }
    if (arquivo_criar_pasta(pasta) != 0)
        return -1;

    char base[64];
    arquivo_sanitizar_nome(nome_base, base, sizeof base);
    char *ponto = strrchr(base, '.');
    if (ponto != NULL && ponto != base)
        *ponto = '\0';                                /* tira a extensao */

    /* O livro-razao e ACUMULADO: um segundo lote nao pode apagar o primeiro,
     * senao as copias ja entregues deixariam de ser identificaveis. */
    int novo_livro = !arquivo_existe(arquivo_lote);
    FILE *lote = arquivo_abrir(arquivo_lote, "a");      /* "a": acrescenta ao fim */
    if (lote == NULL) {
        fprintf(stderr, "Erro: nao foi possivel criar o lote '%s'.\n", arquivo_lote);
        return -1;
    }
    if (novo_livro)
        fprintf(lote, "id;nome;email;arquivo\n");

    int geradas = 0;
    for (int i = 0; i < quantidade; i++) {
        Destinatario *d = &lista[i];
        do {
            novo_id(d->id);
        } while (id_repetido(lista, i, d->id));

        char nome_seguro[32];                         /* nomes longos sao cortados */
        arquivo_sanitizar_nome(d->nome, nome_seguro, sizeof nome_seguro);
        char nome_copia[128];                         /* se ja existir, ganha um prefixo */
        snprintf(nome_copia, sizeof nome_copia, "%s_%03d_%s.bmp", base, i + 1, nome_seguro);
        arquivo_caminho_livre(pasta, nome_copia, d->arquivo, sizeof d->arquivo);

        Imagem *copia = clonar_imagem(original);
        Pacote *p = criar_pacote(TIPO_RASTREIO, NULL, (const unsigned char *)d->id, TAM_ID_COPIA);
        int ok = copia != NULL && p != NULL &&
                 stego_embutir_ex(copia, p, senha, espalhar) == 0 &&
                 salvar_bmp(copia, d->arquivo) == 0;
        liberar_pacote(p);
        liberar_imagem(copia);

        if (!ok) {
            fprintf(stderr, "Erro ao gerar a copia de '%s'.\n", d->nome);
            d->arquivo[0] = '\0';
            continue;                                 /* segue com as demais */
        }
        fprintf(lote, "%s;%s;%s;%s\n", d->id, d->nome, d->email, d->arquivo);
        geradas++;
    }

    if (fclose(lote) != 0) {
        fprintf(stderr, "Erro: falha ao gravar o lote '%s'.\n", arquivo_lote);
        return -1;
    }
    return geradas;
}

/* ---- Identificacao ----------------------------------------------------- */

/* Procura o ID no livro-razao. 1 = achou, 0 = nao achou, -1 = sem arquivo. */
static int buscar_no_lote(const char *caminho, const char *id, Destinatario *achado)
{
    size_t tam = 0;
    unsigned char *texto = arquivo_ler_tudo(caminho, 8u * 1024u * 1024u, &tam);
    if (texto == NULL)
        return -1;

    int achou = 0;
    char *linha = (char *)texto;
    size_t n_id = strlen(id);
    while (*linha != '\0' && !achou) {
        char *fim = linha;
        while (*fim != '\0' && *fim != '\n')
            fim++;
        if ((size_t)(fim - linha) > n_id && strncmp(linha, id, n_id) == 0 && linha[n_id] == ';') {
            char *c1 = linha + n_id + 1;
            char *c2 = c1;
            while (c2 < fim && *c2 != ';')
                c2++;
            char *c3 = c2 < fim ? c2 + 1 : fim;
            char *c4 = c3;
            while (c4 < fim && *c4 != ';')
                c4++;
            char *c5 = c4 < fim ? c4 + 1 : fim;

            memset(achado, 0, sizeof *achado);
            snprintf(achado->id, sizeof achado->id, "%s", id);
            copiar_limpo(achado->nome, sizeof achado->nome, c1, c2);
            copiar_limpo(achado->email, sizeof achado->email, c3, c4);
            copiar_limpo(achado->arquivo, sizeof achado->arquivo, c5, fim);
            achou = 1;
        }
        linha = (*fim == '\0') ? fim : fim + 1;
    }
    free(texto);
    return achou;
}

StatusRastreio rastreio_identificar(const Imagem *suspeita, const char *senha,
                                    const char *arquivo_lote, char id_saida[TAM_ID_COPIA + 1],
                                    Destinatario *achado)
{
    StatusExtracao st;
    Pacote *p = stego_extrair_ex(suspeita, senha, &st);
    if (p == NULL) {
        if (st == EXTRACAO_SENHA_NECESSARIA || st == EXTRACAO_CORROMPIDO)
            return RASTREIO_SENHA;
        return RASTREIO_SEM_ID;
    }

    StatusRastreio r = RASTREIO_SEM_ID;
    if (p->cab.tipo == TIPO_RASTREIO && p->cab.tamanho == TAM_ID_COPIA &&
        memcmp(p->dados, "GF-", 3) == 0) {
        memcpy(id_saida, p->dados, TAM_ID_COPIA);
        id_saida[TAM_ID_COPIA] = '\0';
        r = RASTREIO_OK;
        if (arquivo_lote != NULL && achado != NULL &&
            buscar_no_lote(arquivo_lote, id_saida, achado) != 1)
            r = RASTREIO_ID_DESCONHECIDO;
    }
    liberar_pacote(p);
    return r;
}
