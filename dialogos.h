#ifndef DIALOGOS_H
#define DIALOGOS_H

#include <stddef.h>

/* Janelas nativas "Abrir" e "Salvar como". Todos os textos sao UTF-8.
 *
 * Devolvem DIALOGO_OK (o caminho escolhido foi gravado em "caminho"),
 * DIALOGO_CANCELADO (o usuario fechou a janela) ou DIALOGO_ERRO (uma linha
 * explicando o motivo vai para stderr). "janela" e a janela dona do dialogo
 * (no Windows, o HWND); pode ser NULL. */

typedef enum { DIALOGO_OK = 0, DIALOGO_CANCELADO, DIALOGO_ERRO } ResultadoDialogo;

typedef enum {
    FILTRO_BMP,       /* imagens BMP (e "todos os arquivos") */
    FILTRO_CSV,       /* lista de destinatarios */
    FILTRO_TODOS
} FiltroDialogo;

ResultadoDialogo dialogo_abrir_arquivo(void *janela, const char *titulo, FiltroDialogo filtro,
                                       char *caminho, size_t capacidade);
ResultadoDialogo dialogo_salvar_bmp(void *janela, const char *titulo, const char *nome_sugerido,
                                    char *caminho, size_t capacidade);

#endif /* DIALOGOS_H */
