#ifndef RAIZ_H
#define RAIZ_H

#include "arquivo.h"

/* Faz o programa trabalhar na pasta do projeto (onde ficam saida/ e exemplos/),
 * mesmo que o CLion o execute dentro de cmake-build-debug.
 *
 * - Se a pasta atual ja tem "exemplos", o usuario ja esta no lugar certo: nada muda.
 * - Senao, tenta a pasta do projeto (caminho gravado pelo CMake em raiz_gerada.h)
 *   e, como segunda tentativa, a pasta acima (caso de cmake-build-debug).
 * Devolve 1 se mudou de pasta, 0 se nao precisou ou nao conseguiu. */
int raiz_ajustar(void);

#endif /* RAIZ_H */
