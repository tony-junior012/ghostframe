#include "selo.h"

#include <stdint.h>
#include <string.h>

#include "pacote.h"
#include "sha256.h"
#include "stego.h"

#define MODO_SHA   0
#define MODO_HMAC  1
#define TAM_PAYLOAD_SELO (1 + TAM_SHA256)   /* modo + impressao */

/* Canais ocupados pelo selo: cabecalho + payload, 1 bit por canal. */
#define CANAIS_DO_SELO ((size_t)(TAM_CABECALHO_SERIALIZADO + TAM_PAYLOAD_SELO) * 8u)

/* Impressao do conteudo: dimensoes + canais, com o bit 0 zerado
 * nos primeiros CANAIS_DO_SELO canais. Hash em blocos de 4 KiB. */
static void calcular_impressao(const Imagem *img, int modo, const char *senha,
                               unsigned char saida[TAM_SHA256])
{
    unsigned char bloco[4096];
    unsigned char dim[8];
    size_t total = imagem_total_canais(img);

    uint32_t l = (uint32_t)img->largura, a = (uint32_t)img->altura;
    for (int i = 0; i < 4; i++) {
        dim[i]     = (unsigned char)(l >> (8 * i));
        dim[4 + i] = (unsigned char)(a >> (8 * i));
    }

    Sha256 sha;
    HmacSha256 hmac;
    if (modo == MODO_HMAC) {
        hmac_sha256_iniciar(&hmac, (const unsigned char *)senha, strlen(senha));
        hmac_sha256_atualizar(&hmac, dim, sizeof dim);
    } else {
        sha256_iniciar(&sha);
        sha256_atualizar(&sha, dim, sizeof dim);
    }

    size_t usado = 0;
    for (size_t i = 0; i < total; i++) {
        unsigned char v = *imagem_canal(img, i);
        if (i < CANAIS_DO_SELO)
            v &= 0xFE;
        bloco[usado++] = v;
        if (usado == sizeof bloco || i + 1 == total) {
            if (modo == MODO_HMAC)
                hmac_sha256_atualizar(&hmac, bloco, usado);
            else
                sha256_atualizar(&sha, bloco, usado);
            usado = 0;
        }
    }

    if (modo == MODO_HMAC)
        hmac_sha256_finalizar(&hmac, saida);
    else
        sha256_finalizar(&sha, saida);
}

int selo_aplicar(Imagem *img, const char *senha)
{
    if (stego_capacidade_total(img) < (size_t)(TAM_CABECALHO_SERIALIZADO + TAM_PAYLOAD_SELO))
        return -1;

    int modo = (senha != NULL && senha[0] != '\0') ? MODO_HMAC : MODO_SHA;
    unsigned char payload[TAM_PAYLOAD_SELO];

    payload[0] = (unsigned char)modo;
    calcular_impressao(img, modo, senha, payload + 1);

    Pacote *p = criar_pacote(TIPO_SELO, "selo", payload, sizeof payload);
    if (p == NULL)
        return -1;
    int r = stego_embutir(img, p);          /* sem cifra: o selo e publico, a prova esta no HMAC */
    liberar_pacote(p);
    return r;
}

/* O CRC so protege o payload; campos do cabecalho que a leitura nao usa
 * (sal, nome) poderiam ter o bit 0 trocado sem ninguem perceber. Por isso
 * remontamos o cabecalho EXATO que selo_aplicar grava e comparamos com os
 * 720 bits que estao na imagem. 1 = identico. */
static int cabecalho_do_selo_intacto(const Imagem *img, const unsigned char payload[TAM_PAYLOAD_SELO])
{
    Pacote *esperado = criar_pacote(TIPO_SELO, "selo", payload, TAM_PAYLOAD_SELO);
    if (esperado == NULL)
        return 0;
    unsigned char bruto[TAM_CABECALHO_SERIALIZADO];
    serializar_cabecalho(&esperado->cab, bruto);
    liberar_pacote(esperado);

    for (size_t i = 0; i < (size_t)TAM_CABECALHO_SERIALIZADO * 8; i++) {
        int bit_esperado = (bruto[i / 8] >> (7 - i % 8)) & 1;   /* mesma ordem de stego.c */
        if ((*imagem_canal(img, i) & 1) != bit_esperado)
            return 0;
    }
    return 1;
}

StatusSelo selo_verificar(const Imagem *img, const char *senha)
{
    StatusExtracao st;
    Pacote *p = stego_extrair(img, &st);
    if (p == NULL)
        return st == EXTRACAO_SEM_MEMORIA ? SELO_ERRO : SELO_AUSENTE;

    StatusSelo resultado;
    if (p->cab.tipo != TIPO_SELO || p->cab.tamanho != TAM_PAYLOAD_SELO ||
        (p->cab.flags & (FLAG_CIFRADO | FLAG_ESPALHADO)) != 0) {
        resultado = SELO_AUSENTE;
    } else {
        int modo = p->dados[0];
        if (modo != MODO_SHA && modo != MODO_HMAC) {
            resultado = SELO_ALTERADO;
        } else if (modo == MODO_HMAC && (senha == NULL || senha[0] == '\0')) {
            resultado = SELO_SENHA_NECESSARIA;
        } else {
            unsigned char atual[TAM_SHA256];
            calcular_impressao(img, modo, senha, atual);
            /* Comparacao sem parar no primeiro byte diferente. */
            unsigned char dif = 0;
            for (int i = 0; i < TAM_SHA256; i++)
                dif |= (unsigned char)(atual[i] ^ p->dados[1 + i]);
            resultado = (dif == 0 && cabecalho_do_selo_intacto(img, p->dados))
                        ? SELO_VALIDO : SELO_ALTERADO;
        }
    }
    liberar_pacote(p);
    return resultado;
}

const char *selo_descricao(StatusSelo s)
{
    switch (s) {
    case SELO_VALIDO:           return "VALIDO: a imagem e exatamente a que foi selada.";
    case SELO_AUSENTE:          return "Nao ha selo nesta imagem.";
    case SELO_ALTERADO:         return "ALTERADO: a imagem foi modificada depois do selo (ou a senha esta errada).";
    case SELO_SENHA_NECESSARIA: return "Este selo usa senha; informe-a para verificar.";
    case SELO_ERRO:             return "Erro ao verificar (memoria).";
    }
    return "?";
}
