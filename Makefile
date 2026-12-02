CC       = gcc
CFLAGS   = -std=c11 -Wall -Wextra -pedantic -g
LDLIBS   = -lm $(shell uname -s | grep -qi -e mingw -e msys && echo -lbcrypt)
NUCLEO   = bits.c checksum.c imagem.c sha256.c aleatorio.c cifra.c pacote.c stego.c \
           arquivo.c registro.c metricas.c selo.c rastreio.c raiz.c
OBJ_NUC  = $(NUCLEO:.c=.o)

# Programa principal: nucleo + menu + main
ghostframe: $(OBJ_NUC) menu.o main.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

# Interface grafica: precisa da raylib instalada (no CLion o CMake baixa sozinho).
# MSYS2: pacman -S mingw-w64-ucrt-x86_64-raylib   |   Linux: veja o pacote raylib da sua distro
GUI_SRC  = main_gui.c gui.c ui.c marca.c dialogos.c
GUI_LIBS = $(shell pkg-config --libs raylib 2>/dev/null || echo -lraylib)
GUI_DLG  = $(shell uname -s | grep -qi -e mingw -e msys && echo -lcomdlg32 -lole32 -lshell32)
tinyfd.o: externo/tinyfiledialogs.c externo/tinyfiledialogs.h
	$(CC) -O1 -w -c -o $@ externo/tinyfiledialogs.c
ghostframe_gui: $(OBJ_NUC) $(GUI_SRC) tinyfd.o gui.h ui.h marca.h dialogos.h recursos/logo_dados.h
	$(CC) $(CFLAGS) -o $@ $(OBJ_NUC) $(GUI_SRC) tinyfd.o $(GUI_LIBS) $(GUI_DLG) $(LDLIBS)

gui: ghostframe_gui

# Testes automaticos: nucleo + testes.c (tem a sua propria main)
testes: $(OBJ_NUC) testes.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Dependencias dos cabecalhos: se um .h mudar, recompila quem o usa
bits.o checksum.o: bits.h checksum.h
imagem.o: imagem.h bits.h
sha256.o: sha256.h
aleatorio.o: aleatorio.h sha256.h
cifra.o: cifra.h sha256.h
pacote.o: pacote.h bits.h checksum.h cifra.h
stego.o: stego.h imagem.h pacote.h bits.h cifra.h aleatorio.h
arquivo.o: arquivo.h
registro.o: registro.h arquivo.h
metricas.o: metricas.h imagem.h
selo.o: selo.h imagem.h pacote.h sha256.h stego.h
rastreio.o: rastreio.h imagem.h pacote.h stego.h arquivo.h aleatorio.h
menu.o: menu.h imagem.h pacote.h stego.h arquivo.h metricas.h rastreio.h registro.h selo.h
testes.o: imagem.h bits.h checksum.h pacote.h stego.h sha256.h cifra.h aleatorio.h arquivo.h registro.h \
          metricas.h selo.h rastreio.h

# Executa os testes
teste: testes
	./testes

# Versao com detector de erros de memoria (Linux, WSL ou clang)
debug:
	$(CC) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer \
	    -o testes_asan $(NUCLEO) testes.c $(LDLIBS)
	./testes_asan

# Valgrind: prova que nao ha vazamento nem acesso invalido (Linux/WSL)
valgrind: testes
	valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1 ./testes

# Contador de memoria e arquivos (alternativa ao Valgrind, que nao roda no Windows).
# Compila os testes com ferramentas/contador_memoria.h incluido a forca, o que troca
# malloc, calloc, realloc, free, fopen e fclose por versoes que contam. So os testes
# sao compilados assim; os programas entregues nao mudam.
contagem:
	$(CC) $(CFLAGS) -c -o contador_memoria.o ferramentas/contador_memoria.c
	$(CC) $(CFLAGS) -include ferramentas/contador_memoria.h -o testes_contagem \
	    $(NUCLEO) testes.c contador_memoria.o $(LDLIBS)
	./testes_contagem

clean:
	rm -f *.o ghostframe ghostframe_gui testes testes_asan testes_contagem ghostframe.exe ghostframe_gui.exe testes.exe testes_contagem.exe

.PHONY: teste debug valgrind contagem clean gui
