#ifndef SELO_H
#define SELO_H

#include "imagem.h"

/* Selo de integridade: grava dentro da propria imagem uma impressao digital
 * (SHA-256, ou HMAC-SHA256 se houver senha) do conteudo visual dela.
 * Se alguem mudar qualquer pixel, ou cortar/redimensionar, a verificacao falha.
 *
 * A impressao e calculada com o bit menos significativo ZERADO nos canais onde
 * o proprio selo mora; por isso gravar o selo nao muda o proprio calculo.
 *
 * O selo usa o mesmo espaco do pacote: uma imagem guarda UM pacote por vez
 * (mensagem, arquivo, ID de copia OU selo). */

typedef enum {
    SELO_VALIDO = 0,
    SELO_AUSENTE,          /* nao ha selo nesta imagem */
    SELO_ALTERADO,         /* ha selo, mas a imagem mudou (ou a senha esta errada) */
    SELO_SENHA_NECESSARIA, /* o selo foi feito com senha e nenhuma foi informada */
    SELO_ERRO              /* sem memoria / imagem pequena demais */
} StatusSelo;

/* Aplica o selo. senha NULL ou "" = SHA-256 (qualquer um verifica);
 * com senha = HMAC (so quem tem a senha verifica ou refaz o selo).
 * Devolve 0 se ok, -1 se erro. */
int selo_aplicar(Imagem *img, const char *senha);

StatusSelo selo_verificar(const Imagem *img, const char *senha);

const char *selo_descricao(StatusSelo s);

#endif /* SELO_H */
