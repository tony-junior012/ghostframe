#ifndef GUI_H
#define GUI_H

/* Interface grafica (raylib). Usa os mesmos modulos do menu de terminal:
 * a GUI so desenha, le o mouse/teclado e chama stego_*, rastreio_*, selo_*,
 * metricas_* e registro_*. Devolve o codigo de saida do programa. */
int gui_executar(int mostrar_abertura, const char *imagem_inicial);

#endif /* GUI_H */
