#ifndef ARQUIVO_H
#define ARQUIVO_H

#include <stddef.h>
#include <stdio.h>

/* Utilidades de arquivo e de nomes. Tudo que vem de DENTRO de uma imagem
 * (como o nome de um arquivo escondido) e dado nao confiavel: antes de usar
 * como nome no disco, passe por arquivo_sanitizar_nome. */

/* fopen que entende caminhos em UTF-8. No Windows o fopen comum le o caminho
 * na pagina de codigo ANSI e nao acha pastas com acento ("2o PERIODO"); aqui o
 * caminho e convertido para UTF-16 e aberto com _wfopen. Se o texto nao for
 * UTF-8 valido, cai no fopen comum. Em outros sistemas e igual ao fopen. */
FILE *arquivo_abrir(const char *caminho, const char *modo);

/* Le o arquivo inteiro. Devolve um vetor alocado com malloc (o chamador faz
 * free) com 1 byte extra igual a '\0' depois do fim, ou NULL se falhar ou se
 * o arquivo passar de "limite" bytes. Grava o tamanho em *tamanho. */
unsigned char *arquivo_ler_tudo(const char *caminho, size_t limite, size_t *tamanho);

/* Grava n bytes em um arquivo novo (apaga o conteudo anterior). 0 = ok. */
int arquivo_gravar(const char *caminho, const unsigned char *dados, size_t n);

/* 1 se o arquivo existe e pode ser aberto para leitura, 0 caso contrario. */
int arquivo_existe(const char *caminho);

/* Caminho completo (a partir da pasta atual), em UTF-8. Se nao der para
 * calcular, copia o caminho como veio. */
void arquivo_caminho_absoluto(const char *caminho, char *destino, size_t capacidade);

/* 1 se os dois textos apontam para o mesmo arquivo, mesmo escritos de formas
 * diferentes (relativo ou completo, '/' ou '\'; no Windows, sem diferenciar
 * maiusculas). */
int arquivo_mesmo(const char *a, const char *b);

/* Parte do caminho depois da ultima '/' ou '\'. Nao copia: aponta para dentro. */
const char *arquivo_nome_base(const char *caminho);

/* Converte um texto qualquer em um nome de arquivo seguro: so letras sem
 * acento, digitos, '.', '-' e '_'; troca acentos comuns por letras simples;
 * remove pontos no inicio e '.'/'_' no fim; evita nomes reservados do
 * Windows (CON, NUL, COM1...). Nunca devolve texto vazio. */
void arquivo_sanitizar_nome(const char *entrada, char *saida, size_t capacidade);

/* Monta "<pasta>/<nome>" sem sobrescrever nada: se ja existir, tenta
 * "<pasta>/1_<nome>", "2_<nome>"... (ate 9999). */
void arquivo_caminho_livre(const char *pasta, const char *nome, char *destino, size_t capacidade);

/* Cria UMA pasta (nao cria pastas intermediarias). 0 se criou ou ja existia. */
int arquivo_criar_pasta(const char *caminho);
/* Apaga um arquivo ou uma pasta VAZIA (aceita acentos e caminhos longos).
 * 0 = ok, -1 = erro. */
int arquivo_remover(const char *caminho);

/* Torna 'caminho' (UTF-8) a pasta atual do programa. 0 = ok, -1 = falhou.
 * Usada para o programa sempre trabalhar na pasta do projeto, e nao na pasta
 * onde o CLion costuma executar (cmake-build-debug). */
int arquivo_entrar_pasta(const char *caminho);

/* Escreve em 'destino' a pasta atual do programa (UTF-8); vazio se nao der. */
void arquivo_pasta_atual(char *destino, size_t capacidade);

#endif /* ARQUIVO_H */
