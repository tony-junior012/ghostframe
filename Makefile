CC       = gcc
CFLAGS   = -std=c11 -Wall -Wextra -pedantic -g
NUCLEO   = bits.c checksum.c imagem.c pacote.c stego.c
OBJ_NUC  = $(NUCLEO:.c=.o)

# Programa principal: nucleo + menu + main
ghostframe: $(OBJ_NUC) menu.o main.o
	$(CC) $(CFLAGS) -o $@ $^

# Testes automaticos: nucleo + testes.c (tem a sua propria main)
testes: $(OBJ_NUC) testes.o
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Dependencias dos cabecalhos: se um .h mudar, recompila quem o usa
bits.o checksum.o: bits.h checksum.h
imagem.o: imagem.h bits.h
pacote.o: pacote.h bits.h checksum.h
stego.o: stego.h imagem.h pacote.h bits.h
menu.o: menu.h imagem.h pacote.h stego.h
testes.o: imagem.h bits.h checksum.h pacote.h stego.h

# Executa os testes
teste: testes
	./testes

# Versao com detector de erros de memoria (Linux, WSL ou clang)
debug:
	$(CC) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer \
	    -o testes_asan $(NUCLEO) testes.c
	./testes_asan

# Valgrind: prova que nao ha vazamento nem acesso invalido (Linux/WSL)
valgrind: testes
	valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1 ./testes

clean:
	rm -f *.o ghostframe testes testes_asan ghostframe.exe testes.exe

.PHONY: teste debug valgrind clean
