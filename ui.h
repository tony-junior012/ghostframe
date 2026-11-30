#ifndef UI_H
#define UI_H

#include "raylib.h"
#include "imagem.h"

/* Mini biblioteca de interface em "modo imediato": a cada quadro o programa
 * redesenha tudo e as funcoes abaixo desenham E respondem ao mouse/teclado
 * ao mesmo tempo (ex.: ui_botao desenha o botao e devolve 1 se foi clicado). */

#define UI_TAM_CAMPO 1024

/* A interface e desenhada num quadro "logico" fixo de UI_L x UI_A e depois
 * ampliada/reduzida para caber na janela (que pode ser redimensionada). */
#define UI_L 1280
#define UI_A 800

/* ---- cores ----
 * Visual de "dossie": papel claro, tinta preta e um unico vermelho de carimbo
 * para o que pede atencao. Os nomes antigos foram mantidos para o resto do
 * codigo nao mudar: FUNDO = papel, SUPERF = folha, TEXTO = tinta. */
#define COR_FUNDO     CLITERAL(Color){ 236, 232, 224, 255 }   /* papel */
#define COR_SUPERF    CLITERAL(Color){ 248, 246, 241, 255 }   /* folha (campos, caixas) */
#define COR_SUPERF2   CLITERAL(Color){ 225, 220, 210, 255 }   /* papel mais escuro (hover, barras) */
#define COR_BORDA     CLITERAL(Color){ 196, 189, 176, 255 }   /* linhas finas */
#define COR_TEXTO     CLITERAL(Color){ 30, 29, 27, 255 }      /* tinta */
#define COR_SUAVE     CLITERAL(Color){ 112, 106, 96, 255 }    /* tinta fraca */
#define COR_DESTAQUE  CLITERAL(Color){ 178, 40, 32, 255 }     /* vermelho de carimbo */
#define COR_OK        CLITERAL(Color){ 38, 104, 62, 255 }     /* deu certo */
#define COR_ERRO      CLITERAL(Color){ 178, 40, 32, 255 }
#define COR_AVISO     CLITERAL(Color){ 156, 104, 12, 255 }    /* ocre */
#define COR_MESA      CLITERAL(Color){ 36, 35, 32, 255 }      /* "mesa de luz" atras da foto */

/* ---- fontes ----
 * Tres familias (no Windows): Segoe UI para o texto, Bahnschrift para titulos
 * e Consolas (monoespacada) para dados: IDs, tamanhos, caminhos. Se uma nao
 * existir, cai na seguinte da lista; no fim, na fonte pixelada da raylib. */
enum {
    EST_NORMAL = 0,
    EST_NEGRITO = 1,
    EST_TITULO = 2,          /* Bahnschrift, use em MAIUSCULAS */
    EST_MONO = 3,
    EST_MONO_NEGRITO = 4,
    EST_QTD
};
void  ui_fontes_carregar(void);
void  ui_fontes_descarregar(void);
/* "estilo" e um EST_*; 0 e 1 continuam significando normal e negrito. */
void  ui_texto(float x, float y, const char *texto, int tamanho, Color cor, int estilo);
float ui_largura(const char *texto, int tamanho, int estilo);
/* Texto girado em torno do proprio centro (usado no carimbo do selo). */
void  ui_texto_girado(float cx, float cy, const char *texto, int tamanho, Color cor, int estilo, float graus);

/* Um campo de texto de uma linha. O cursor fica sempre no fim do texto. */
typedef struct {
    char texto[UI_TAM_CAMPO];
    int  mascarar;            /* 1 = mostra bolinhas (senha) */
} CampoTexto;

void campo_definir(CampoTexto *c, const char *texto);

/* Janela redimensionavel que cabe na tela (e F11 alterna tela cheia). O desenho
 * entre ui_escala_comecar e ui_escala_terminar usa sempre as coordenadas 1280x800. */
void ui_janela_abrir(const char *titulo);
void ui_escala_comecar(void);
void ui_escala_terminar(void);
/* Chame uma vez no inicio e outra no fim de cada quadro. */
void ui_inicio_quadro(void);
void ui_fim_quadro(void);
/* Informa como o quadro logico foi posto na janela, para o recorte (scissor) acertar. */
void ui_definir_transformacao(float escala, float dx, float dy);
void ui_recorte_iniciar(float x, float y, float w, float h);
void ui_recorte_terminar(void);

enum { BTN_PRIMARIO = 0, BTN_SECUNDARIO = 1, BTN_DESATIVADO = 2 };

void ui_caixa(Rectangle r, Color fundo, Color borda);                   /* retangulo de canto reto */
void ui_cartao(Rectangle r);                                            /* folha com borda fina */
void ui_etiqueta(float x, float y, const char *texto);                  /* rotulo pequeno em maiusculas */
void ui_regua(float x1, float y1, float x2, float y2);                  /* linha fina */
int  ui_botao(Rectangle r, const char *rotulo, int estilo);             /* 1 = clicado */
/* Abas sublinhadas (ex.: Texto | Arquivo). 1 = mudou. */
int  ui_segmento(Rectangle r, const char *const *rotulos, int n, int *selecionado);
/* Item do indice lateral: numero ("01") + titulo. 1 = clicado. */
int  ui_item_menu(Rectangle r, const char *numero, const char *titulo, int selecionado);
/* Caixa de marcar [x] com rotulo e explicacao opcional. */
void ui_chave(Rectangle r, const char *rotulo, const char *subtitulo, int *valor);
/* Pequena "etiqueta de dado" em fonte monoespacada; devolve a largura. */
float ui_ficha(float x, float y, const char *texto, Color cor);
/* id > 0 e unico por campo; so o campo com o foco recebe o teclado. */
void ui_campo(int id, Rectangle r, CampoTexto *c, const char *dica);
/* Texto com quebra de linha, recortado na caixa e rolavel com a roda do mouse. */
void ui_texto_quebrado(Rectangle r, const char *texto, float *rolagem, Color cor);
/* Marcas de corte nos quatro cantos (como numa prova fotografica). */
void ui_marcas_de_corte(Rectangle r, float tamanho, Color cor);

/* Ponte entre o nosso tipo Imagem e a raylib: copia os canais (ordem visual
 * R,G,B) para a placa de video. Devolve textura com id 0 se faltar memoria.
 * O chamador faz UnloadTexture. */
Texture2D ui_textura(const Imagem *img);

#endif /* UI_H */
