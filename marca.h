#ifndef MARCA_H
#define MARCA_H

#include "raylib.h"

/* O logo do programa. As imagens ficam dentro do executavel (recursos/logo_dados.h),
 * entao nao ha arquivos soltos para perder. Chame marca_carregar depois de abrir
 * a janela e marca_descarregar antes de fecha-la. */
void marca_carregar(void);
void marca_descarregar(void);

/* So o emblema (sem o texto), no quadrado "destino". */
void marca_icone(Rectangle destino, float alfa);
/* Logo completo (emblema + "GhostFrame"), com "largura" unidades, centrado em (cx, cy). */
void marca_completa(float cx, float cy, float largura, float alfa);

#endif /* MARCA_H */
