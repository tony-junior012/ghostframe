#ifndef UI_H
#define UI_H

#include "raylib.h"
#include "imagem.h"

/* Mini biblioteca de interface em "modo imediato": a cada quadro o programa
 * redesenha tudo e as funcoes abaixo desenham E respondem ao mouse/teclado
 * ao mesmo tempo (ex.: ui_botao desenha o botao e devolve 1 se foi clicado). */

#define UI_TAM_CAMPO 1024

/* ---- tamanho da tela ----
 * O desenho usa "unidades logicas". Uma unidade vale ui_escala() pixels: a
 * escala cresce com a janela (e com Ctrl + / Ctrl -), entao texto e botoes
 * acompanham o tamanho da tela. A area logica disponivel e ui_L() x ui_A(),
 * que muda quando a janela e redimensionada: o layout se recalcula a cada quadro. */
float ui_L(void);
float ui_A(void);
float ui_escala(void);
#define UI_L ui_L()
#define UI_A ui_A()

/* ---- cores ---- tiradas do logo: azul-marinho, azul-aco e ciano */
#define COR_MARINHO   CLITERAL(Color){ 2, 18, 50, 255 }       /* #021232: moldura do logo */
#define COR_ACO       CLITERAL(Color){ 62, 106, 135, 255 }    /* #3E6A87 */
#define COR_CINZA_AZUL CLITERAL(Color){ 162, 189, 202, 255 }  /* #A2BDCA: texto no menu */
#define COR_CIANO     CLITERAL(Color){ 12, 218, 232, 255 }    /* #0CDAE8: detalhes */
#define COR_FUNDO     CLITERAL(Color){ 241, 245, 248, 255 }   /* fundo da janela */
#define COR_SUPERF    CLITERAL(Color){ 255, 255, 255, 255 }   /* cartoes e campos */
#define COR_SUPERF2   CLITERAL(Color){ 230, 237, 242, 255 }   /* trilhos, hover, areas neutras */
#define COR_CAIXA     CLITERAL(Color){ 246, 249, 251, 255 }   /* caixa de resultado */
#define COR_BORDA     CLITERAL(Color){ 214, 224, 232, 255 }
#define COR_BORDA2    CLITERAL(Color){ 185, 200, 212, 255 }   /* borda de campos */
#define COR_TEXTO     CLITERAL(Color){ 14, 32, 58, 255 }
#define COR_SUAVE     CLITERAL(Color){ 86, 104, 124, 255 }    /* texto secundario */
#define COR_APAGADO   CLITERAL(Color){ 138, 154, 170, 255 }   /* dicas e desativados */
#define COR_DESTAQUE  CLITERAL(Color){ 12, 98, 124, 255 }     /* #0C627C: botoes principais */
#define COR_DESTAQUE2 CLITERAL(Color){ 7, 64, 92, 255 }       /* destaque com o mouse em cima */
#define COR_OK        CLITERAL(Color){ 28, 128, 88, 255 }
#define COR_ERRO      CLITERAL(Color){ 196, 52, 52, 255 }
#define COR_AVISO     CLITERAL(Color){ 172, 108, 12, 255 }
#define COR_MESA      CLITERAL(Color){ 226, 234, 240, 255 }   /* fundo atras da imagem */

/* ---- fontes ----
 * Segoe UI (texto), Segoe UI Semibold (destaques) e Consolas (dados como IDs).
 * Cada fonte e gerada no tamanho EXATO em pixels em que vai aparecer (tamanho
 * logico x escala) e guardada num cache: o texto sai nitido em qualquer escala. */
enum {
    EST_NORMAL = 0,
    EST_NEGRITO = 1,
    EST_TITULO = 2,          /* titulos (Segoe UI Semibold, maior) */
    EST_MONO = 3,
    EST_MONO_NEGRITO = 4,
    EST_QTD
};
void  ui_fontes_carregar(void);
void  ui_fontes_descarregar(void);
/* "estilo" e um EST_*; 0 e 1 continuam significando normal e negrito. */
void  ui_texto(float x, float y, const char *texto, int tamanho, Color cor, int estilo);
float ui_largura(const char *texto, int tamanho, int estilo);

/* Um campo de texto de uma linha. O cursor fica sempre no fim do texto. */
typedef struct {
    char texto[UI_TAM_CAMPO];
    int  mascarar;            /* 1 = mostra bolinhas (senha) */
} CampoTexto;

void campo_definir(CampoTexto *c, const char *texto);

/* Janela redimensionavel (F11 = tela cheia; Ctrl +, Ctrl -, Ctrl 0 = tamanho do texto). */
void ui_janela_abrir(const char *titulo);
void ui_escala_comecar(void);            /* layout que se adapta a janela */
void ui_escala_terminar(void);
/* Chame uma vez no inicio e outra no fim de cada quadro. */
void ui_inicio_quadro(void);
void ui_fim_quadro(void);
void ui_recorte_iniciar(float x, float y, float w, float h);
void ui_recorte_terminar(void);

enum { BTN_PRIMARIO = 0, BTN_SECUNDARIO = 1, BTN_DESATIVADO = 2 };

void ui_caixa(Rectangle r, float raio, Color fundo, Color borda);      /* retangulo arredondado */
void ui_cartao(Rectangle r);                                            /* cartao branco */
void ui_etiqueta(float x, float y, const char *texto);                  /* rotulo de um campo */
void ui_regua(float x1, float y1, float x2, float y2);                  /* linha fina */
int  ui_botao(Rectangle r, const char *rotulo, int estilo);             /* 1 = clicado */
/* Controle segmentado (ex.: Texto | Arquivo). 1 = mudou. */
int  ui_segmento(Rectangle r, const char *const *rotulos, int n, int *selecionado);
/* Item do menu lateral (fundo azul-marinho), com um icone desenhado. 1 = clicado. */
typedef enum {
    ICONE_CADEADO, ICONE_ALVO, ICONE_ESCUDO, ICONE_BARRAS, ICONE_RELOGIO, ICONE_INFO
} Icone;
int  ui_item_menu(Rectangle r, const char *titulo, Icone icone, int selecionado);
/* Caixa de marcar com rotulo e explicacao opcional. */
void ui_chave(Rectangle r, const char *rotulo, const char *subtitulo, int *valor);
/* Pequena etiqueta arredondada com um dado; devolve a largura. */
float ui_ficha(float x, float y, const char *texto, Color cor);
/* id > 0 e unico por campo; so o campo com o foco recebe o teclado. */
void ui_campo(int id, Rectangle r, CampoTexto *c, const char *dica);
/* Texto com quebra de linha, recortado na caixa e rolavel com a roda do mouse. */
void ui_texto_quebrado(Rectangle r, const char *texto, int tamanho, float *rolagem, Color cor);
/* Altura que o texto ocupa com quebra de linha numa largura dada. */
float ui_altura_texto(const char *texto, int tamanho, float largura);

/* Ponte entre o nosso tipo Imagem e a raylib: copia os canais (ordem visual
 * R,G,B) para a placa de video. Devolve textura com id 0 se faltar memoria.
 * O chamador faz UnloadTexture. */
Texture2D ui_textura(const Imagem *img);

#endif /* UI_H */
