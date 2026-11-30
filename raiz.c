#include "raiz.h"

#if defined(__has_include)
#if __has_include("raiz_gerada.h")
#include "raiz_gerada.h"
#endif
#endif

int raiz_ajustar(void)
{
    if (arquivo_existe("exemplos/destinatarios.csv"))
        return 0;
#ifdef GHOSTFRAME_RAIZ
    if (arquivo_entrar_pasta(GHOSTFRAME_RAIZ) == 0 && arquivo_existe("exemplos/destinatarios.csv"))
        return 1;
#endif
    return 0;
}
