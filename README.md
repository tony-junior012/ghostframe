# Ghost Frame – Semana 1

Núcleo do projeto em C11: leitura/gravação de BMP 24 bits, esconder e extrair
texto nos bits menos significativos, cabeçalho com CRC-32 e menu de terminal.

## Compilar e usar (terminal MSYS2 UCRT64, Linux ou WSL)

    make                  # gera ./ghostframe
    ./ghostframe          # menu: abrir, informações, esconder, extrair, salvar
    make teste            # 680 verificações automáticas

Sem make:

    gcc -std=c11 -Wall -Wextra -pedantic -g main.c menu.c imagem.c bits.c checksum.c pacote.c stego.c -o ghostframe

## Verificar memória (Linux ou WSL)

    make valgrind         # esperado: "All heap blocks were freed" e 0 errors
    make debug            # AddressSanitizer + UBSan

## Validação independente (precisa de Python e Pillow: pip install pillow)

    python ferramentas/gerar_bmps.py
    python ferramentas/validacao_externa.py

## Arquivos

| Arquivo | Responsabilidade |
| --- | --- |
| `bits.h/.c` | inteiros little-endian, bit 0 de um byte, bits em vetor de bytes |
| `checksum.h/.c` | CRC-32 |
| `imagem.h/.c` | structs `Pixel`/`Imagem`, memória, BMP (carregar/salvar), acesso por canal |
| `pacote.h/.c` | `Cabecalho` + `Pacote`, serialização campo a campo |
| `stego.h/.c` | capacidade, `stego_embutir`, `stego_extrair` |
| `menu.h/.c` | menu de terminal (a interface gráfica virá na semana 3) |
| `main.c` | só chama o menu |
| `testes.c` | testes automáticos (tem a sua própria `main`) |
