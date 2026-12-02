"""Prova independente de que o Ghost Frame funciona (semanas 1 e 2).

Nada aqui usa o codigo C para decidir se esta certo:
  - a leitura de BMP vem do Pillow;
  - CRC-32 vem do zlib; SHA-256, HMAC e PBKDF2 vem do hashlib/hmac;
  - o ChaCha20 vem da biblioteca `cryptography`;
  - o espalhamento (Fisher-Yates guiado pelo ChaCha20) e o selo sao
    reescritos aqui em Python a partir da especificacao.
O programa C so e chamado como "caixa preta", pelo menu, como um usuario.

Uso (na pasta do projeto, depois de compilar `ghostframe` e `testes`):
    pip install pillow cryptography
    python ferramentas/gerar_bmps.py
    python ferramentas/validacao_externa.py
"""
import hashlib
import hmac
import math
import os
import shutil
import struct
import subprocess
import sys
import zlib

from PIL import Image
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms

RAIZ = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
EXEMPLOS = os.path.join(RAIZ, "exemplos")
TMP = os.path.join(RAIZ, "exemplos", "tmp_validacao")
# Pasta de trabalho do programa C durante a validacao: a saida/ criada aqui e
# temporaria. A saida/ do projeto (suas copias e o lote.csv) nunca e tocada.
AREA = os.path.join(TMP, "area")
# Pasta dos executaveis: a raiz (make) ou a indicada em GHOSTFRAME_BIN
# (ex.: cmake-build-debug do CLion).
BIN = os.environ.get("GHOSTFRAME_BIN", RAIZ)
EXE = os.path.join(BIN, "ghostframe.exe" if os.name == "nt" else "ghostframe")
TESTES = os.path.join(BIN, "testes.exe" if os.name == "nt" else "testes")
FORMATO_CAB = "<4sBBB12sII63s"          # assinatura, versao, tipo, flags, sal, tamanho, crc, nome
TAM_CAB = struct.calcsize(FORMATO_CAB)  # 90
ITERACOES = 100000                      # o mesmo padrao do programa C
falhas = 0


def confere(descricao, condicao, detalhe=""):
    global falhas
    print(("  OK     " if condicao else "  FALHOU ") + descricao + (f"  {detalhe}" if detalhe else ""))
    if not condicao:
        falhas += 1


def rgb(caminho):
    im = Image.open(caminho).convert("RGB")
    return im.size, bytearray(im.tobytes())     # ordem visual, R G B


def salvar(tam, dados, caminho):
    Image.frombytes("RGB", tam, bytes(dados)).save(caminho, format="BMP")


# ---- Criptografia reescrita em Python ------------------------------------

def chacha_fluxo(chave, nonce12, contador, n):
    """Keystream do ChaCha20 (RFC 8439) via biblioteca `cryptography`."""
    c = Cipher(algorithms.ChaCha20(chave, struct.pack("<I", contador) + nonce12), mode=None)
    return c.encryptor().update(bytes(n))


def derivar(senha, sal):
    bruto = hashlib.pbkdf2_hmac("sha256", senha.encode("utf-8"), sal, ITERACOES, 56)
    return bruto[:32], bruto[32:44], bruto[44:56]       # chave, nonce_cifra, nonce_perm


def posicoes(chave, nonce_perm, livres, bits):
    """Fisher-Yates parcial guiado pelo keystream (contador 0, u32 little-endian,
    rejeicao do 'vies do modulo'). Tem que dar o mesmo resultado do C."""
    fluxo = chacha_fluxo(chave, nonce_perm, 0, 4 * (bits * 2 + 64))
    idx = 0
    def u32():
        nonlocal idx, fluxo
        if idx + 4 > len(fluxo):
            fluxo += chacha_fluxo(chave, nonce_perm, 0, len(fluxo) * 2)[len(fluxo):]
        v = struct.unpack_from("<I", fluxo, idx)[0]
        idx += 4
        return v
    def abaixo(n):
        if n <= 1:
            return 0
        limite = (1 << 32) - ((1 << 32) % n)
        while True:
            x = u32()
            if x < limite:
                return x % n
    pos = list(range(livres))
    for i in range(bits):
        j = i + abaixo(livres - i)
        pos[i], pos[j] = pos[j], pos[i]
    return pos


def bits_para_bytes(bits):
    saida = bytearray()
    for i in range(0, len(bits), 8):
        v = 0
        for b in bits[i:i + 8]:
            v = (v << 1) | b
        saida.append(v)
    return bytes(saida)


def extrair_python(caminho, senha=None):
    """Extracao completa em Python puro. Devolve (status, tipo, nome, payload)."""
    _, d = rgb(caminho)
    if len(d) // 8 < TAM_CAB:
        return "sem_mensagem", None, None, None
    cab = bits_para_bytes([x & 1 for x in d[:TAM_CAB * 8]])
    ass, versao, tipo, flags, sal, tam, crc, nome = struct.unpack(FORMATO_CAB, cab)
    if ass != b"GFR1" or versao != 2 or flags & ~3 or (flags & 2 and not flags & 1):
        return "sem_mensagem", None, None, None
    if tam > len(d) // 8 - TAM_CAB:
        return "tamanho_invalido", None, None, None
    nome = nome.split(b"\0")[0].decode("utf-8", "replace")
    base = TAM_CAB * 8
    if flags & 2:
        if not senha:
            return "senha", tipo, nome, None
        chave, nc, np_ = derivar(senha, sal)
        pos = posicoes(chave, np_, len(d) - base, tam * 8)
        bits = [d[base + p] & 1 for p in pos[:tam * 8]]
    else:
        bits = [x & 1 for x in d[base:base + tam * 8]]
    bruto = bits_para_bytes(bits)
    if flags & 1:
        if not senha:
            return "senha", tipo, nome, None
        chave, nc, _ = derivar(senha, sal)
        bruto = bytes(a ^ b for a, b in zip(bruto, chacha_fluxo(chave, nc, 1, len(bruto))))
    if zlib.crc32(bruto) != crc:
        return "corrompido", tipo, nome, None
    return "ok", tipo, nome, bruto


def embutir_python(origem, destino, payload, tipo=0, nome=b"", senha=None, espalhar=False):
    """Esconde em Python: o programa C precisa conseguir ler o resultado."""
    tam, d = rgb(origem)
    sal = os.urandom(12) if senha else bytes(12)
    flags = 0
    dados = payload
    if senha:
        chave, nc, np_ = derivar(senha, sal)
        dados = bytes(a ^ b for a, b in zip(payload, chacha_fluxo(chave, nc, 1, len(payload))))
        flags |= 1
        if espalhar:
            flags |= 2
    cab = struct.pack(FORMATO_CAB, b"GFR1", 2, tipo, flags, sal, len(payload), zlib.crc32(payload), nome)
    bits_cab = [(b >> (7 - k)) & 1 for b in cab for k in range(8)]
    bits_dad = [(b >> (7 - k)) & 1 for b in dados for k in range(8)]
    for i, b in enumerate(bits_cab):
        d[i] = (d[i] & 0xFE) | b
    base = len(bits_cab)
    if flags & 2:
        pos = posicoes(chave, np_, len(d) - base, len(bits_dad))
        for b, p in zip(bits_dad, pos):
            d[base + p] = (d[base + p] & 0xFE) | b
    else:
        for i, b in enumerate(bits_dad):
            d[base + i] = (d[base + i] & 0xFE) | b
    salvar(tam, d, destino)


def impressao_selo(caminho, senha=None):
    """SHA-256 (ou HMAC) de: largura, altura (u32 LE) + canais com o bit 0 zerado
    nos primeiros (90 + 33) * 8 canais."""
    (w, h), d = rgb(caminho)
    d = bytearray(d)
    for i in range((TAM_CAB + 33) * 8):
        d[i] &= 0xFE
    corpo = struct.pack("<II", w, h) + bytes(d)
    if senha:
        return hmac.new(senha.encode("utf-8"), corpo, hashlib.sha256).digest()
    return hashlib.sha256(corpo).digest()


# ---- Execucao do programa C como usuario ---------------------------------

def menu(*linhas):
    """Digita as linhas no menu e devolve a saida. O programa roda em AREA e os
    caminhos absolutos viram relativos a ela (curtos e sem acentos)."""
    ajustadas = []
    for a in linhas:
        if os.path.isabs(a):
            a = os.path.relpath(a, AREA).replace("\\", "/")
        ajustadas.append(a)
    r = subprocess.run([EXE], input="\n".join(ajustadas) + "\n", capture_output=True,
                       text=True, encoding="utf-8", errors="replace", cwd=AREA)
    return r.stdout + r.stderr


def main():
    for exe in (EXE, TESTES):
        if not os.path.exists(exe):
            sys.exit(f"Compile antes: nao achei {os.path.basename(exe)}")
    if not os.path.isdir(EXEMPLOS) or not os.listdir(EXEMPLOS):
        sys.exit("Rode antes: python ferramentas/gerar_bmps.py")
    shutil.rmtree(TMP, ignore_errors=True)
    # o programa so permanece em AREA se houver exemplos/destinatarios.csv nela
    os.makedirs(os.path.join(AREA, "exemplos"))
    shutil.copy(os.path.join(EXEMPLOS, "destinatarios.csv"), os.path.join(AREA, "exemplos"))
    saida_dir = os.path.join(AREA, "saida")
    original = os.path.join(EXEMPLOS, "foto_exemplo.bmp")

    print("1) Leitor de BMP em C x Pillow (CRC-32 de todos os pixels RGB)")
    for nome in sorted(os.listdir(EXEMPLOS)):
        if not nome.endswith(".bmp"):
            continue
        caminho = os.path.join(EXEMPLOS, nome)
        (w, h), dados = rgb(caminho)
        esperado = f"{w} {h} {zlib.crc32(bytes(dados)):08X}"
        obtido = subprocess.run([TESTES, "--hash", caminho], capture_output=True,
                                text=True, cwd=RAIZ).stdout.strip()
        confere(f"{nome}: {w}x{h}", obtido == esperado, f"C={obtido}  Pillow={esperado}")

    print("2) Texto aberto: C esconde, Python extrai")
    saida = os.path.join(TMP, "aberto.bmp")
    texto = "Reuniao as 23h, traga o pendrive. Acentuacao: ação, coração, ü."
    out = menu("1", original, "3", texto, "", "12", saida, "0")
    if not os.path.exists(saida):
        print("---- saida do programa C ----\n" + out + "-----------------------------")
        sys.exit("Sem a imagem salva nao da para continuar.")
    st, tipo, _, payload = extrair_python(saida)
    confere("Python extraiu exatamente o texto", st == "ok" and payload == texto.encode("utf-8"), f"status={st}")
    (_, a), (_, b) = rgb(original), rgb(saida)
    dif = max(abs(x - y) for x, y in zip(a, b))
    mudaram = sum(1 for x, y in zip(a, b) if x != y)
    confere("nenhum canal mudou mais que 1", dif <= 1, f"alterados={mudaram}")
    mse = sum((x - y) ** 2 for x, y in zip(a, b)) / len(a)
    psnr = 10 * math.log10(255 ** 2 / mse)
    confere("PSNR do Python bate com o do programa C",
            f"{psnr:.2f} dB" in out, f"Python={psnr:.2f} dB")

    print("3) Texto cifrado + espalhado: C esconde, Python decifra com PBKDF2/ChaCha20 proprios")
    saida = os.path.join(TMP, "cifrado.bmp")
    senha = "senha forte: ção"
    out = menu("1", original, "3", texto, senha, "s", "12", saida, "0")
    st, _, _, payload = extrair_python(saida, senha)
    confere("Python extraiu com a senha certa", st == "ok" and payload == texto.encode("utf-8"), f"status={st}")
    confere("sem senha, o Python nao enxerga nada", extrair_python(saida)[0] == "senha")
    confere("senha errada nao devolve o texto", extrair_python(saida, "outra")[0] == "corrompido")
    (_, a), (_, b) = rgb(original), rgb(saida)
    mudaram = sum(1 for x, y in zip(a, b) if x != y)
    ultimo = max((i for i, (x, y) in enumerate(zip(a, b)) if x != y), default=0)
    confere("os bits foram espalhados pela imagem", ultimo > (TAM_CAB + 4 * len(texto)) * 8, f"ultimo canal={ultimo}")
    confere("mudou no maximo 1 nivel", max(abs(x - y) for x, y in zip(a, b)) <= 1)
    out = menu("1", saida, "5", senha, "0")
    confere("o proprio programa C le de volta", texto in out)
    out = menu("1", saida, "5", "errada", "0")
    confere("senha errada avisa", "senha incorreta" in out)
    out = menu("1", saida, "5", "", "0")
    confere("sem senha avisa", "Informe a senha" in out)

    print("4) Python esconde (cifrado, espalhado), C extrai")
    for senha_py, esp in ((None, False), ("abc123", False), ("abc123", True)):
        destino = os.path.join(TMP, f"py_{bool(senha_py)}_{esp}.bmp")
        msg = f"Mensagem do Python (senha={bool(senha_py)}, espalhado={esp})."
        embutir_python(os.path.join(EXEMPLOS, "impar_63x47.bmp"), destino, msg.encode(), senha=senha_py, espalhar=esp)
        out = menu("1", destino, "5", senha_py or "", "0")
        confere(f"C leu: senha={bool(senha_py)} espalhado={esp}", msg in out)

    print("5) Arquivo escondido: ida e volta byte a byte")
    binario = bytes((i * 37 + i // 251) % 256 for i in range(900))
    arq = os.path.join(TMP, "dados.bin")
    open(arq, "wb").write(binario)
    saida = os.path.join(TMP, "com_arquivo.bmp")
    shutil.rmtree(saida_dir, ignore_errors=True)
    out = menu("1", original, "4", arq, "pw", "s", "12", saida, "0")
    st, tipo, nome, payload = extrair_python(saida, "pw")
    confere("Python recuperou o arquivo identico", st == "ok" and tipo == 1 and payload == binario and nome == "dados.bin")
    out = menu("1", saida, "5", "pw", "0")
    rec = os.path.join(saida_dir, "dados.bin")
    confere("C recuperou o arquivo identico", os.path.exists(rec) and open(rec, "rb").read() == binario)
    # nome malicioso vindo de dentro da imagem nao escapa da pasta de saida
    mal = os.path.join(TMP, "malicioso.bmp")
    embutir_python(original, mal, b"conteudo", tipo=1, nome=b"../../fora.txt")
    out = menu("1", mal, "5", "", "0")
    confere("nome com ../ e neutralizado", not os.path.exists(os.path.join(AREA, "..", "fora.txt"))
            and any(f.endswith("fora.txt") for f in os.listdir(saida_dir)))

    print("6) Selo de integridade")
    saida = os.path.join(TMP, "selada.bmp")
    out = menu("1", original, "8", "", "12", saida, "0")
    st, tipo, _, payload = extrair_python(saida)
    confere("o selo e um pacote do tipo 3 com 33 bytes", st == "ok" and tipo == 3 and len(payload) == 33)
    confere("SHA-256 do Python igual ao do selo gravado pelo C", payload[1:] == impressao_selo(saida))
    out = menu("1", saida, "9", "", "0")
    confere("verificacao pelo programa C: valida", "VALIDO" in out)
    (tam, d) = rgb(saida)
    d[5000] ^= 0x01                                       # 1 bit de 1 canal, longe do selo
    alterada = os.path.join(TMP, "selada_alterada.bmp")
    salvar(tam, d, alterada)
    out = menu("1", alterada, "9", "", "0")
    confere("1 bit alterado e detectado", "ALTERADO" in out)
    out = menu("1", saida, "8", "chave", "12", os.path.join(TMP, "selada_hmac.bmp"), "0")
    hm = os.path.join(TMP, "selada_hmac.bmp")
    st, _, _, payload = extrair_python(hm)
    confere("HMAC-SHA256 do Python igual ao do C", payload[0] == 1 and payload[1:] == impressao_selo(hm, "chave"))
    confere("senha certa valida", "VALIDO" in menu("1", hm, "9", "chave", "0"))
    confere("senha errada acusa", "ALTERADO" in menu("1", hm, "9", "errada", "0"))
    confere("sem senha pede a senha", "usa senha" in menu("1", hm, "9", "", "0"))
    # converter para PNG e voltar a BMP (o que um "print" ou conversao faz) destroi so o que muda pixels
    png = os.path.join(TMP, "s.png")
    Image.open(saida).save(png)
    Image.open(png).convert("RGB").save(os.path.join(TMP, "s_png.bmp"), format="BMP")
    confere("PNG sem perdas preserva o selo", "VALIDO" in menu("1", os.path.join(TMP, "s_png.bmp"), "9", "", "0"))
    jpg = os.path.join(TMP, "s.jpg")
    Image.open(saida).save(jpg, quality=95)
    Image.open(jpg).convert("RGB").save(os.path.join(TMP, "s_jpg.bmp"), format="BMP")
    confere("JPEG destroi o selo (e avisa)", "ALTERADO" in menu("1", os.path.join(TMP, "s_jpg.bmp"), "9", "", "0")
            or "Nao ha selo" in menu("1", os.path.join(TMP, "s_jpg.bmp"), "9", "", "0"))

    print("7) Rastreador de vazamentos")
    csv = os.path.join(TMP, "dest.csv")
    open(csv, "w", encoding="utf-8").write("nome;email\nHenry Gabriel;henry@exemplo.com\nBreno Miano;breno@exemplo.com\nNicolli Yamada;nicolli@exemplo.com\n")
    shutil.rmtree(saida_dir, ignore_errors=True)
    out = menu("1", original, "6", csv, "", "0")
    lote = os.path.join(saida_dir, "lote.csv")
    confere("livro-razao criado", os.path.exists(lote))
    linhas = [l.split(";") for l in open(lote, encoding="utf-8").read().strip().splitlines()[1:]]
    confere("3 copias, IDs distintos", len(linhas) == 3 and len({l[0] for l in linhas}) == 3)
    todas = True
    for id_, nome, email, arq_copia in linhas:
        caminho = os.path.join(AREA, arq_copia)
        st, tipo, _, payload = extrair_python(caminho)
        if not (st == "ok" and tipo == 2 and payload.decode() == id_):
            todas = False
    confere("Python le o mesmo ID gravado em cada copia", todas)
    # "vazou" a copia do Breno
    vazada = os.path.join(AREA, linhas[1][3])
    out = menu("1", vazada, "7", "", "", "0")
    confere("o programa aponta Breno como origem", "Breno Miano" in out and linhas[1][0] in out)
    out = menu("1", original, "7", "", "", "0")
    confere("o original nao tem ID", "nao tem identificador" in out)
    (_, c0), (_, c1) = rgb(original), rgb(vazada)
    confere("as copias sao quase identicas ao original", max(abs(x - y) for x, y in zip(c0, c1)) <= 1)
    c2 = rgb(os.path.join(AREA, linhas[0][3]))[1]
    confere("as copias sao diferentes entre si", c1 != c2)

    shutil.rmtree(saida_dir, ignore_errors=True)
    out = menu("1", original, "6", csv, "lote2026", "s", "0")
    linhas = [l.split(";") for l in open(os.path.join(saida_dir, "lote.csv"), encoding="utf-8").read().strip().splitlines()[1:]]
    ok = all(extrair_python(os.path.join(AREA, l[3]), "lote2026")[3] == l[0].encode() for l in linhas)
    confere("com senha, Python decifra todos os IDs", ok)
    confere("sem a senha, o ID nao aparece", extrair_python(os.path.join(AREA, linhas[0][3]))[0] == "senha")
    out = menu("1", os.path.join(AREA, linhas[2][3]), "7", "lote2026", "", "0")
    confere("identifica Nicolli com a senha do lote", "Nicolli Yamada" in out)

    print("8) Casos de erro vistos pelo usuario")
    out = menu("1", original, "5", "", "0")
    confere("imagem sem mensagem avisa", "Nenhuma mensagem encontrada" in out)
    out = menu("1", os.path.join(EXEMPLOS, "nao_existe.bmp"), "0")
    confere("arquivo inexistente avisa", "nao foi possivel abrir" in out)
    out = menu("1", os.path.join(EXEMPLOS, "pequena_64x64.bmp"), "3", "x" * 1500, "", "0")
    confere("mensagem grande demais avisa", "nao cabe" in out)
    out = menu("1", original, "12", original, "0")
    confere("recusa sobrescrever o original", "nao sobrescrevo" in out)
    out = menu("1", original, "6", os.path.join(TMP, "nao_existe.csv"), "0")
    confere("CSV inexistente avisa", "Nao consegui ler" in out)
    (tam, d) = rgb(os.path.join(TMP, "aberto.bmp"))
    d[TAM_CAB * 8 + 3] ^= 1
    salvar(tam, d, os.path.join(TMP, "corrompida.bmp"))
    out = menu("1", os.path.join(TMP, "corrompida.bmp"), "5", "", "0")
    confere("bit adulterado acusa CRC", "nao foi possivel valida-la" in out)
    out = menu("1", original, "3", "oi", "", "12", os.path.join(TMP, "h.bmp"), "11", "0")
    confere("historico lista as operacoes", "esconder_texto" in out and "salvar" in out)
    confere("historico gravado em arquivo", os.path.exists(os.path.join(saida_dir, "historico.log")))

    shutil.rmtree(TMP, ignore_errors=True)
    print("\nTudo certo." if falhas == 0 else f"\n{falhas} verificacao(oes) falharam.")
    sys.exit(0 if falhas == 0 else 1)


main()
