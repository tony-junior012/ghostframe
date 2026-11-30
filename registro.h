#ifndef REGISTRO_H
#define REGISTRO_H

/* Historico de operacoes: um vetor de structs que cresce sob demanda e e
 * gravado em arquivo texto a cada operacao (uma linha por operacao):
 *     2026-11-24 09:47:12;esconder_texto;exemplos/foto.bmp;OK                  */

typedef struct {
    char data_hora[20];     /* "AAAA-MM-DD HH:MM:SS" */
    char operacao[32];
    char arquivo[128];
    int  sucesso;           /* 1 = deu certo, 0 = erro */
} RegistroLog;

typedef struct {
    RegistroLog *itens;     /* vetor dinamico */
    int          qtd, capacidade;
    char         caminho[256];   /* arquivo de log; vazio = so em memoria */
    int          avisou_erro;    /* ja avisou que nao conseguiu gravar? */
} Registro;

void registro_iniciar(Registro *r, const char *caminho_arquivo);   /* caminho pode ser NULL */
void registro_liberar(Registro *r);
/* Acrescenta uma entrada (e grava no arquivo, se houver). 0 = ok, -1 = sem memoria. */
int  registro_adicionar(Registro *r, const char *operacao, const char *arquivo, int sucesso);
/* Le um arquivo de log para dentro do vetor, sem gravar de volta. Devolve quantas
 * linhas leu, ou -1 se nao conseguiu abrir o arquivo. */
int  registro_carregar(Registro *r, const char *caminho);
/* Mostra as ultimas "n" entradas (n <= 0 mostra todas). */
void registro_imprimir(const Registro *r, int n);

#endif /* REGISTRO_H */
