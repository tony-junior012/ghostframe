# Ghost Frame

Programa em C11 que esconde dados dentro de imagens BMP de 24 bits (no bit menos
significativo de cada canal de cor) e usa essa técnica para três finalidades:

1. **Canal secreto**: esconder um texto ou um arquivo, com senha opcional (cifra
   ChaCha20, chave derivada por PBKDF2-HMAC-SHA256) e, se quiser, com os bits
   espalhados por posições pseudoaleatórias que só quem tem a senha recalcula.
2. **Rastreador de vazamentos**: uma cópia da imagem por destinatário, cada uma
   com um identificador invisível. O livro-razão (`saida/lote.csv`) liga o
   identificador à pessoa e acumula todos os lotes.
3. **Selo de integridade**: SHA-256 (ou HMAC-SHA256 com senha) do conteúdo da
   imagem, gravado na própria imagem; qualquer pixel alterado invalida o selo.

Além disso: PSNR/MSE, mapa de diferenças, plano de bits e histórico de operações.

Trabalho final de Algoritmos e Estruturas de Dados II (UTFPR, Santa Helena).

## Compilar

### CLion (Windows)

Abra a pasta do projeto, deixe o CMake carregar e escolha o alvo:

| Alvo | O que é |
| --- | --- |
| `ghostframe_gui` | interface gráfica |
| `ghostframe` | menu de terminal |
| `testes` | testes automáticos |

A biblioteca gráfica (raylib 5.5) vem em `externo/`: não é preciso internet.
O programa entra sozinho na pasta do projeto, então os caminhos relativos
(`exemplos/`, `saida/`) funcionam de qualquer alvo.

### Linha de comando (Linux, WSL ou MSYS2)

    make                  # menu de terminal: ./ghostframe
    make teste            # testes automáticos
    make gui              # interface gráfica (precisa da raylib instalada)
    make valgrind         # vazamentos de memória (Linux ou WSL)
    make contagem         # conta malloc/free e fopen/fclose nos testes (funciona no Windows)
    make debug            # AddressSanitizer + UBSan

## Usar a interface

Abra um BMP (botão, Ctrl+O ou arrastando para a janela) e escolha a ferramenta no
menu lateral: **Esconder**, **Rastrear**, **Selar**, **Analisar**, **Histórico**
ou **Limites**. Ctrl+S salva; Ctrl + e Ctrl − mudam o tamanho do texto; F11 usa a
tela cheia. O visor tem três visões: Normal, Raio-X do bit 0 e Diferença.

Arrastar um `.csv` escolhe a lista de destinatários (`nome;email`). Arrastar
outro arquivo o escolhe para ser escondido; uma foto JPG ou PNG só é aceita
assim na aba *Arquivo*, porque o programa abre apenas BMP de 24 bits.

O programa nunca sobrescreve a imagem original.

## Arquivos de exemplo

Em `exemplos/`: `foto_exemplo.bmp`, `praia_640x480.bmp`, `cidade_noite_640x480.bmp` e
`campo_640x480.bmp` (fotos para esconder, rastrear e selar), `pequena_64x64.bmp` e
`impar_63x47.bmp` (tamanhos diferentes), `destinatarios.csv` (lista do rastreador),
`documento.pdf` e `anotacoes.txt` (para esconder na aba *Arquivo*), `foto_grande.png`
(maior que a capacidade de uma foto 640x480), `foto.jpg` (para arrastar para a janela),
`jpg_renomeado.bmp` (um JPG com nome de BMP, que o programa recusa) e uma cópia da foto
numa pasta com acentos e nome comprido. Os extras são gerados por
`ferramentas/gerar_exemplos.py`.

## Validação independente (Python)

    pip install pillow cryptography
    python ferramentas/validacao_externa.py

O script reimplementa em Python o ChaCha20, o PBKDF2, o espalhamento e o selo e
confere byte a byte contra o programa C, nos dois sentidos. Ele trabalha numa
pasta temporária e não altera a sua `saida/`. Se os executáveis estiverem em
outra pasta, indique-a na variável `GHOSTFRAME_BIN` (no CLion,
`cmake-build-debug`).

## Arquivos

| Arquivo | Responsabilidade |
| --- | --- |
| `main.c` | início do programa de terminal (só chama o menu) |
| `menu.h/.c` | menu de terminal |
| `bits.h/.c` | inteiros little-endian, bit 0 de um byte, bits em vetor de bytes |
| `checksum.h/.c` | CRC-32 |
| `imagem.h/.c` | structs `Pixel`/`Imagem`, memória, leitura e escrita de BMP |
| `sha256.h/.c` | SHA-256, HMAC-SHA256, PBKDF2-HMAC-SHA256 |
| `aleatorio.h/.c` | bytes aleatórios (sal, identificadores) |
| `cifra.h/.c` | ChaCha20, derivação de chaves, gerador pseudoaleatório |
| `pacote.h/.c` | `Cabecalho` (90 bytes) e `Pacote`, serialização campo a campo |
| `stego.h/.c` | embutir e extrair: aberto, cifrado, espalhado |
| `arquivo.h/.c` | ler e gravar arquivos, caminhos com acentos, nomes seguros |
| `rastreio.h/.c` | CSV de destinatários, geração das cópias, identificação |
| `selo.h/.c` | selar e verificar |
| `metricas.h/.c` | MSE, PSNR, mapa de diferenças, plano de bits |
| `registro.h/.c` | histórico de operações (vetor dinâmico e arquivo) |
| `raiz.h/.c` | entra na pasta do projeto |
| `main_gui.c` | início da interface gráfica |
| `gui.h/.c` | telas, ações e arrastar e soltar |
| `ui.h/.c` | componentes da interface, fontes e escala |
| `dialogos.h/.c` | janelas "Abrir" e "Salvar" do sistema |
| `marca.h/.c` | logo: tela de abertura e emblema |
| `testes.c` | testes automáticos (tem a própria `main`) |
| `recursos/` | logo e ícone (gerados por `ferramentas/gerar_logo.py`) |
| `externo/` | raylib e tinyfiledialogs (bibliotecas de terceiros, licença zlib) |

## Limites

Somente BMP de 24 bits sem compressão. JPEG, print de tela, redimensionar ou
recortar destroem os dados escondidos e o selo. O LSB não resiste à análise
estatística: quem protege o conteúdo é a cifra, usada quando há senha.
