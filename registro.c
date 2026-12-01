#include "registro.h"
#include "arquivo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void registro_iniciar(Registro *r, const char *caminho_arquivo)
{
    memset(r, 0, sizeof *r);
    if (caminho_arquivo != NULL)
        snprintf(r->caminho, sizeof r->caminho, "%s", caminho_arquivo);
}

void registro_liberar(Registro *r)
{
    free(r->itens);
    r->itens = NULL;
    r->qtd = r->capacidade = 0;
}

/* Troca ';' e quebras de linha por espaco: elas separam campos e linhas. */
static void copiar_campo(char *destino, size_t cap, const char *origem)
{
    snprintf(destino, cap, "%s", origem != NULL ? origem : "");
    for (char *p = destino; *p != '\0'; p++)
        if (*p == ';' || *p == '\n' || *p == '\r')
            *p = ' ';
}

/* Garante espaco para mais um item (dobra a capacidade quando enche). */
static int garantir_espaco(Registro *r)
{
    if (r->qtd < r->capacidade)
        return 0;

    int nova = r->capacidade == 0 ? 8 : r->capacidade * 2;
    RegistroLog *temp = realloc(r->itens, (size_t)nova * sizeof *temp);
    if (temp == NULL)
        return -1;                 /* r->itens continua valido */
    r->itens = temp;
    r->capacidade = nova;
    return 0;
}

int registro_adicionar(Registro *r, const char *operacao, const char *arquivo, int sucesso)
{
    if (garantir_espaco(r) != 0) {
        fprintf(stderr, "Erro: sem memoria para o historico.\n");
        return -1;
    }

    RegistroLog *novo = &r->itens[r->qtd];
    time_t agora = time(NULL);
    struct tm *t = localtime(&agora);

    if (t == NULL || strftime(novo->data_hora, sizeof novo->data_hora, "%Y-%m-%d %H:%M:%S", t) == 0)
        snprintf(novo->data_hora, sizeof novo->data_hora, "0000-00-00 00:00:00");
    copiar_campo(novo->operacao, sizeof novo->operacao, operacao);
    copiar_campo(novo->arquivo, sizeof novo->arquivo, arquivo);
    novo->sucesso = sucesso ? 1 : 0;
    r->qtd++;

    if (r->caminho[0] != '\0') {
        FILE *f = arquivo_abrir(r->caminho, "a");      /* "a": acrescenta ao fim */
        if (f != NULL) {
            fprintf(f, "%s;%s;%s;%s\n", novo->data_hora, novo->operacao,
                    novo->arquivo, novo->sucesso ? "OK" : "ERRO");
            fclose(f);
        } else if (!r->avisou_erro) {
            fprintf(stderr, "Aviso: nao foi possivel gravar o historico em '%s'.\n", r->caminho);
            r->avisou_erro = 1;                /* avisa uma vez so */
        }
    }
    return 0;
}

int registro_carregar(Registro *r, const char *caminho)
{
    size_t n = 0;
    unsigned char *texto = arquivo_ler_tudo(caminho, 8u * 1024u * 1024u, &n);
    if (texto == NULL)
        return -1;

    int lidas = 0;
    char *linha = (char *)texto;
    while (*linha != '\0') {
        char *fim = linha;
        while (*fim != '\0' && *fim != '\n')
            fim++;
        char guardado = *fim;
        *fim = '\0';
        if (fim > linha && fim[-1] == '\r')
            fim[-1] = '\0';

        /* data_hora;operacao;arquivo;OK|ERRO */
        char *campos[4];
        int achados = 0;
        char *ini = linha;
        for (char *p = linha; achados < 4; p++) {
            if (*p == ';' || *p == '\0') {
                int fim_linha = (*p == '\0');
                *p = '\0';
                campos[achados++] = ini;
                ini = p + 1;
                if (fim_linha)
                    break;
            }
        }
        if (achados == 4 && garantir_espaco(r) != 0) {
            fprintf(stderr, "Erro: sem memoria para carregar o historico.\n");
            break;
        }
        if (achados == 4) {
            RegistroLog *novo = &r->itens[r->qtd++];
            snprintf(novo->data_hora, sizeof novo->data_hora, "%s", campos[0]);
            snprintf(novo->operacao, sizeof novo->operacao, "%s", campos[1]);
            snprintf(novo->arquivo, sizeof novo->arquivo, "%s", campos[2]);
            novo->sucesso = strcmp(campos[3], "OK") == 0;
            lidas++;
        }

        if (guardado == '\0')
            break;
        linha = fim + 1;
    }
    free(texto);
    return lidas;
}

void registro_imprimir(const Registro *r, int n)
{
    int inicio = 0;
    if (n > 0 && r->qtd > n)
        inicio = r->qtd - n;
    if (r->qtd == 0) {
        printf("(nenhuma operacao registrada)\n");
        return;
    }
    for (int i = inicio; i < r->qtd; i++)
        printf("%s  %-18s %-5s %s\n", r->itens[i].data_hora, r->itens[i].operacao,
               r->itens[i].sucesso ? "OK" : "ERRO", r->itens[i].arquivo);
}
