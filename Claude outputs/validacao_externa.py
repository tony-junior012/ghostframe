"""Prova independente de que o Ghost Frame funciona.

Nada aqui usa o codigo C para decidir se esta certo: a leitura de BMP vem do
Pillow, o CRC vem do zlib e a extracao/embutimento de bits e reescrita em
Python. O programa C so e chamado como "caixa preta".

Uso (na pasta do projeto, depois de rodar `make`):
    python ferramentas/gerar_bmps.py
    python ferramentas/validacao_externa.py
"""
import os
import struct
import subprocess
import sys
import zlib
from PIL import Image

RAIZ = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
EXEMPLOS = os.path.join(RAIZ, "exemplos")
EXE = os.path.join(RAIZ, "ghostframe.exe" if os.name == "nt" else "ghostframe")
TESTES = os.path.join(RAIZ, "testes.exe" if os.name == "nt" else "testes")
FORMATO_CAB = "<4sBB12sII64s"          # assinatura, versao, tipo, nonce, tamanho, crc, nome
TAM_CAB = struct.calcsize(FORMATO_CAB)  # 90
falhas = 0


def confere(descricao, condicao, detalhe=""):
    global falhas
    print(("  OK     " if condicao else "  FALHOU ") + descricao + (f"  {detalhe}" if detalhe else ""))
    if not condicao:
        falhas += 1


def rgb(caminho):
    im = Image.open(caminho).convert("RGB")
    return im.size, bytearray(im.tobytes())     # ordem visual, R G B


def extrair_python(caminho):
    """Extracao feita em Python puro. Devolve (status, texto/bytes)."""
    _, dados = rgb(caminho)
    def ler(inicio_byte, n):
        saida = bytearray()
        for i in range(inicio_byte, inicio_byte + n):
            v = 0
            for k in range(8):
                v = (v << 1) | (dados[i * 8 + k] & 1)
            saida.append(v)
        return bytes(saida)
    if len(dados) // 8 < TAM_CAB:
        return "sem_mensagem", None
    ass, versao, tipo, nonce, tam, crc, nome = struct.unpack(FORMATO_CAB, ler(0, TAM_CAB))
    if ass != b"GFR1" or versao != 1:
        return "sem_mensagem", None
    if tam > len(dados) // 8 - TAM_CAB:
        return "tamanho_invalido", None
    payload = ler(TAM_CAB, tam)
    if zlib.crc32(payload) != crc:
        return "corrompido", None
    return "ok", payload


def embutir_python(origem, destino, payload):
    tam, dados = rgb(origem)
    cab = struct.pack(FORMATO_CAB, b"GFR1", 1, 0, bytes(12), len(payload), zlib.crc32(payload), bytes(64))
    bits = []
    for byte in cab + payload:
        bits.extend((byte >> (7 - k)) & 1 for k in range(8))
    for i, b in enumerate(bits):
        dados[i] = (dados[i] & 0xFE) | b
    Image.frombytes("RGB", tam, bytes(dados)).save(destino, format="BMP")


def menu(*linhas):
    """Roda o programa C como usuario: digita as linhas e devolve a saida.

    Caminhos absolutos viram relativos a pasta do projeto (cwd=RAIZ). Motivo:
    no Windows o fopen do C le caminhos na pagina de codigo ANSI, entao um
    caminho com acento (ex.: '2o PERIODO') enviado em UTF-8 nao seria achado."""
    ajustadas = []
    for a in linhas:
        if os.path.isabs(a):
            a = os.path.relpath(a, RAIZ).replace("\\", "/")
        ajustadas.append(a)
    r = subprocess.run([EXE], input="\n".join(ajustadas) + "\n", capture_output=True,
                       text=True, encoding="utf-8", errors="replace", cwd=RAIZ)
    return r.stdout + r.stderr


def main():
    for exe in (EXE, TESTES):
        if not os.path.exists(exe):
            sys.exit(f"Compile antes (make): nao achei {os.path.basename(exe)}")
    if not os.path.isdir(EXEMPLOS) or not os.listdir(EXEMPLOS):
        sys.exit("Rode antes: python ferramentas/gerar_bmps.py")

    print("1) Leitor de BMP em C x Pillow (CRC-32 de todos os pixels RGB)")
    for nome in sorted(os.listdir(EXEMPLOS)):
        if not nome.endswith(".bmp") or nome.startswith("saida"):
            continue
        caminho = os.path.join(EXEMPLOS, nome)
        (w, h), dados = rgb(caminho)
        esperado = f"{w} {h} {zlib.crc32(bytes(dados)):08X}"
        obtido = subprocess.run([TESTES, "--hash", caminho], capture_output=True,
                                text=True).stdout.strip()
        confere(f"{nome}: {w}x{h}", obtido == esperado, f"C={obtido}  Pillow={esperado}")

    print("2) Esconder pelo programa C, extrair em Python independente")
    original = os.path.join(EXEMPLOS, "foto_exemplo.bmp")
    saida = os.path.join(EXEMPLOS, "saida_c.bmp")
    texto = "Reuniao as 23h, traga o pendrive. Acentuacao: ação, coração, ü."
    out = menu("1", original, "3", texto, "5", saida, "0")
    confere("programa C salvou a imagem", os.path.exists(saida))
    if not os.path.exists(saida):
        print("---- saida do programa C ----\n" + out + "-----------------------------")
        sys.exit("Sem a imagem salva nao da para continuar; veja a saida acima.")
    status, payload = extrair_python(saida)
    confere("Python extraiu exatamente o texto", status == "ok" and payload == texto.encode("utf-8"),
            f"status={status}")
    (_, a), (_, b) = rgb(original), rgb(saida)
    dif = max(abs(x - y) for x, y in zip(a, b))
    mudaram = sum(1 for x, y in zip(a, b) if x != y)
    confere("nenhum canal mudou mais que 1", dif <= 1, f"maior diferenca={dif}, canais alterados={mudaram}")
    confere("so os bits necessarios mudaram",
            mudaram <= (TAM_CAB + len(texto.encode('utf-8'))) * 8, f"{mudaram} <= {(TAM_CAB + len(texto.encode('utf-8'))) * 8}")

    print("3) Esconder em Python, extrair pelo programa C")
    saida2 = os.path.join(EXEMPLOS, "saida_py.bmp")
    msg = "Mensagem escrita pelo Python, lida pelo C."
    embutir_python(os.path.join(EXEMPLOS, "impar_63x47.bmp"), saida2, msg.encode())
    out = menu("1", saida2, "4", "0")
    confere("programa C leu o texto do Python", msg in out)

    print("4) Casos de erro vistos pelo usuario")
    out = menu("1", original, "4", "0")
    confere("imagem sem mensagem avisa", "Nenhuma mensagem encontrada" in out)
    out = menu("1", os.path.join(EXEMPLOS, "nao_existe.bmp"), "0")
    confere("arquivo inexistente avisa", "nao foi possivel abrir" in out)
    out = menu("1", os.path.join(EXEMPLOS, "pequena_64x64.bmp"), "3", "x" * 1500, "0")
    confere("mensagem grande demais avisa", "nao cabe" in out)
    out = menu("1", original, "5", original, "0")
    confere("recusa sobrescrever o original", "nao sobrescrevo" in out)
    # corrompe um bit do payload e confere o aviso de CRC
    (_, d) = rgb(saida)
    d[TAM_CAB * 8 + 3] ^= 1
    Image.frombytes("RGB", Image.open(saida).size, bytes(d)).save(os.path.join(EXEMPLOS, "saida_corrompida.bmp"), format="BMP")
    out = menu("1", os.path.join(EXEMPLOS, "saida_corrompida.bmp"), "4", "0")
    confere("bit adulterado acusa CRC", "corrompidos" in out)

    for lixo in ("saida_c.bmp", "saida_py.bmp", "saida_corrompida.bmp"):
        os.remove(os.path.join(EXEMPLOS, lixo))
    print("\nTudo certo." if falhas == 0 else f"\n{falhas} verificacao(oes) falharam.")
    sys.exit(0 if falhas == 0 else 1)


main()
