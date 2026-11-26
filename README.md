# Ghost Frame – Semanas 1, 2 e 3

Programa em C11 que esconde dados dentro de imagens BMP 24 bits (bit menos
significativo de cada canal de cor) e usa essa técnica para três finalidades:

1. **Canal secreto** – esconder texto ou um arquivo, com senha (cifra ChaCha20,
   chave derivada por PBKDF2-HMAC-SHA256) e, opcionalmente, bits espalhados por
   posições pseudoaleatórias que só quem tem a senha recalcula.
2. **Rastreador de vazamentos** – uma cópia da imagem por destinatário, cada uma
   com um identificador invisível; o "livro-razão" (`saida/lote.csv`) liga o ID à pessoa.
3. **Selo de integridade** – SHA-256 (ou HMAC-SHA256 com senha) do conteúdo da
   imagem, gravado na própria imagem; qualquer pixel alterado invalida o selo.

Além disso: PSNR/MSE, mapa de diferenças, plano de bits e histórico de operações.

## Interface gráfica (semana 3)

Alvo `ghostframe_gui` (raylib 5.5, baixada pelo CMake na primeira vez; precisa de internet).
Abre com uma abertura animada de ~12 s (qualquer tecla pula; `--sem-abertura` desliga).
Abas: Segredo, Rastreio, Selo, Análise, Histórico. Arraste para a janela um `.bmp`
(abre a imagem), um `.csv` (lista de destinatários) ou qualquer outro arquivo (vira o
arquivo a esconder). O visor tem três visões: Normal, Raio-X do bit 0 e Diferença.
O menu de terminal (`ghostframe`) continua existindo como plano B.

## Compilar e usar

    make                  # gera ./ghostframe
    ./ghostframe          # menu de terminal (12 opções)
    make teste            # 829 verificações automáticas

No CLion: recarregue o CMake (Tools > CMake > Reload CMake Project) e use os
alvos `ghostframe` e `testes`. Defina o diretório de trabalho como a pasta do
projeto (Run > Edit Configurations > Working directory), pois o programa usa
caminhos relativos (`exemplos/...`) e cria a pasta `saida/`.

## Verificar memória (Linux ou WSL)

    make valgrind         # esperado: "All heap blocks were freed" e 0 errors
    make debug            # AddressSanitizer + UBSan

## Validação independente (Python)

    pip install pillow cryptography
    python ferramentas/gerar_bmps.py
    python ferramentas/validacao_externa.py

O script reimplementa em Python o ChaCha20/PBKDF2/espalhamento/selo e confere
byte a byte contra o programa C, nos dois sentidos.

## Arquivos

| Arquivo | Responsabilidade |
| --- | --- |
| `bits.h/.c` | inteiros little-endian, bit 0 de um byte, bits em vetor de bytes |
| `checksum.h/.c` | CRC-32 |
| `imagem.h/.c` | structs `Pixel`/`Imagem`, memória, BMP, acesso por canal |
| `sha256.h/.c` | SHA-256, HMAC-SHA256, PBKDF2-HMAC-SHA256 |
| `aleatorio.h/.c` | bytes aleatórios (sal, identificadores) |
| `cifra.h/.c` | ChaCha20, derivação de chaves, gerador pseudoaleatório |
| `pacote.h/.c` | `Cabecalho` v2 (90 bytes) + `Pacote`, serialização campo a campo |
| `stego.h/.c` | embutir/extrair: aberto, cifrado, espalhado |
| `arquivo.h/.c` | ler/gravar arquivos, sanitizar nomes, criar pasta |
| `rastreio.h/.c` | CSV de destinatários, geração das cópias, identificação |
| `selo.h/.c` | selar e verificar |
| `metricas.h/.c` | MSE, PSNR, mapa de diferenças, plano de bits |
| `registro.h/.c` | histórico de operações (vetor dinâmico + arquivo) |
| `menu.h/.c` | menu de terminal (plano B) |
| `ui.h/.c` | widgets da interface (botão, campo de texto, aba, caixa de texto com rolagem) |
| `gui.h/.c` | aplicativo gráfico: abas, visor, ações, arrastar e soltar |
| `intro.h/.c` | abertura animada (usa os módulos reais, sem efeitos de mentira) |
| `main_gui.c` | entrada da interface gráfica |
| `main.c` | só chama o menu |
| `testes.c` | testes automáticos (tem a sua própria `main`) |

Observação: o formato do cabeçalho mudou na semana 2 (versão 2). Imagens
geradas pela semana 1 não são reconhecidas; gere-as de novo.
