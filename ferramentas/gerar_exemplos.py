"""Gera os arquivos extras de exemplos/ usados no "Teste geral" do Guia de defesa.

Uso:  python ferramentas/gerar_exemplos.py        (precisa de: pip install pillow)

  praia_640x480.bmp, cidade_noite_640x480.bmp, campo_640x480.bmp
        outras fotos para esconder, rastrear e selar (BMP 24 bits)
  documento.pdf, anotacoes.txt
        arquivos pequenos para a aba Arquivo (menos de 100 KB)
  foto_grande.png
        arquivo maior que 112 KB: nao cabe numa foto de 640x480
  foto.jpg
        foto JPG para arrastar para a janela (o programa so abre BMP)
  jpg_renomeado.bmp
        um JPG com nome de .bmp: o programa deve recusar com mensagem clara
  Fotos da viagem ... (cópia de segurança)/foto_exemplo.bmp
        a foto de exemplo dentro de uma pasta com acentos e nome comprido

As imagens sao sempre as mesmas (sementes fixas).
"""
import math
import os
import random
import shutil
import sys

from PIL import Image, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gerar_bmps import cena, misturar  # noqa: E402  (a paisagem ao entardecer)

PASTA = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "exemplos"))
PASTA_ACENTOS = "Fotos da viagem à praia — dezembro de 2026 (cópia de segurança)"


def com_ruido(img, rnd, forca=2.2):
    """Toda foto real tem ruido de sensor; e nele que os bits se escondem."""
    px = img.load()
    w, h = img.size
    for y in range(h):
        for x in range(w):
            k = rnd.gauss(0, forca)
            r, g, b = px[x, y]
            px[x, y] = tuple(int(min(255, max(0, c + k))) for c in (r, g, b))
    return img.filter(ImageFilter.GaussianBlur(0.6))


def praia(w, h, semente):
    """Ceu azul, sol alto, mar com ondas, areia e espuma."""
    rnd = random.Random(semente)
    img = Image.new("RGB", (w, h))
    px = img.load()
    mar, areia = int(h * 0.50), int(h * 0.74)
    sol_x, sol_y, sol_r = w * 0.22, h * 0.17, h * 0.06
    for y in range(h):
        for x in range(w):
            if y < mar:
                c = misturar((60, 120, 200), (175, 215, 240), y / mar)
                d = math.hypot(x - sol_x, y - sol_y)
                if d < sol_r:
                    c = (255, 250, 225)
                elif d < sol_r * 3:
                    c = misturar(c, (255, 248, 220), (1 - (d - sol_r) / (sol_r * 2)) * 0.6)
                nuvem = math.sin(x * 0.02 + 1.3) * math.sin(x * 0.007) + math.sin(y * 0.09 + x * 0.004)
                if y < mar * 0.55 and nuvem > 1.25:
                    c = misturar(c, (245, 248, 252), min(1.0, (nuvem - 1.25) * 2.5))
            else:
                borda = areia + 6 * math.sin(x * 0.03) + 4 * math.sin(x * 0.011 + 2)
                if y < borda:
                    t = (y - mar) / max(1, areia - mar)
                    c = misturar((30, 95, 150), (60, 160, 170), t)
                    onda = math.sin(y * 0.9 + 2 * math.sin(x * 0.02)) * 0.5 + 0.5
                    c = misturar(c, (210, 235, 240), onda * 0.25 * t)
                    if borda - y < 5:
                        c = (235, 240, 238)                 # espuma
                else:
                    t = (y - borda) / max(1, h - borda)
                    c = misturar((225, 200, 150), (200, 170, 120), t)
            px[x, y] = tuple(int(v) for v in c)
    return com_ruido(img, rnd)


def cidade_noite(w, h, semente):
    """Ceu escuro com estrelas, lua, predios com janelas acesas."""
    rnd = random.Random(semente)
    img = Image.new("RGB", (w, h))
    px = img.load()
    for y in range(h):
        c = misturar((8, 12, 35), (40, 40, 80), y / h)
        for x in range(w):
            px[x, y] = tuple(int(v) for v in c)
    for _ in range(140):                              # estrelas
        x, y = rnd.randrange(w), rnd.randrange(int(h * 0.6))
        px[x, y] = (230, 230, 255)
    lx, ly, lr = w * 0.78, h * 0.16, h * 0.055        # lua
    for y in range(int(ly - lr) - 1, int(ly + lr) + 2):
        for x in range(int(lx - lr) - 1, int(lx + lr) + 2):
            if math.hypot(x - lx, y - ly) < lr:
                px[x, y] = (240, 236, 210)
    x = 0
    while x < w:                                      # predios
        larg = rnd.randint(40, 90)
        alto = rnd.randint(int(h * 0.25), int(h * 0.7))
        cor = rnd.choice([(28, 30, 45), (35, 36, 52), (24, 26, 38)])
        for yy in range(h - alto, h):
            for xx in range(x, min(w, x + larg)):
                px[xx, yy] = cor
        for jy in range(h - alto + 8, h - 10, 16):    # janelas
            for jx in range(x + 6, x + larg - 10, 13):
                if rnd.random() < 0.45:
                    luz = rnd.choice([(255, 214, 120), (255, 236, 170), (180, 210, 255)])
                    for yy in range(jy, jy + 8):
                        for xx in range(jx, min(w, jx + 6)):
                            px[xx, yy] = luz
        x += larg + rnd.randint(0, 8)
    return com_ruido(img, rnd, 2.6)


def campo(w, h, semente):
    """Morros verdes, arvores, ceu com nuvens e um caminho de terra."""
    rnd = random.Random(semente)
    img = Image.new("RGB", (w, h))
    px = img.load()
    morros = [(h * 0.55, h * 0.05, 0.010, (110, 160, 95)),
              (h * 0.63, h * 0.06, 0.016, (80, 140, 70)),
              (h * 0.72, h * 0.05, 0.022, (60, 120, 50))]
    fases = [rnd.uniform(0, 6.28) for _ in morros]
    for y in range(h):
        for x in range(w):
            c = misturar((120, 170, 230), (215, 230, 245), y / (h * 0.6))
            n = math.sin(x * 0.015 + y * 0.05) + math.sin(x * 0.006 - 1)
            if y < h * 0.35 and n > 1.3:
                c = misturar(c, (250, 250, 250), min(1.0, (n - 1.3) * 2))
            for (base, amp, f, cor), fase in zip(morros, fases):
                if y > base - amp * math.sin(x * f + fase):
                    c = misturar(cor, (40, 70, 30), (y - base) / h * 0.8)
            meio = w * 0.5 + (y - h * 0.72) * 0.6
            larg = max(0, (y - h * 0.72)) * 0.35
            if y > h * 0.72 and abs(x - meio) < larg:
                c = (170, 135, 95)                    # caminho
            px[x, y] = tuple(int(min(255, max(0, v))) for v in c)
    for _ in range(18):                               # arvores
        tx, base = rnd.randrange(w), rnd.uniform(h * 0.6, h * 0.8)
        r = rnd.uniform(9, 18)
        for y in range(int(base - 3 * r), int(base) + 1):
            for x in range(int(tx - r), int(tx + r) + 1):
                if 0 <= x < w and 0 <= y < h:
                    if math.hypot(x - tx, y - (base - 2 * r)) < r:
                        px[x, y] = (35, 85 + int(rnd.random() * 20), 35)
                    elif abs(x - tx) < 2 and y > base - r:
                        px[x, y] = (90, 60, 35)
    return com_ruido(img, rnd)


def pdf(linhas):
    """PDF de uma pagina escrito a mao (Helvetica, texto em latin-1)."""
    texto = "BT /F1 22 Tf 72 770 Td (" + linhas[0] + ") Tj /F1 12 Tf"
    for l in linhas[1:]:
        texto += " 0 -20 Td (" + l.replace("(", "\\(").replace(")", "\\)") + ") Tj"
    fluxo = (texto + " ET").encode("latin-1")
    objetos = [
        b"<< /Type /Catalog /Pages 2 0 R >>",
        b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Contents 4 0 R "
        b"/Resources << /Font << /F1 5 0 R >> >> >>",
        b"<< /Length " + str(len(fluxo)).encode() + b" >>\nstream\n" + fluxo + b"\nendstream",
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>",
    ]
    saida = bytearray(b"%PDF-1.4\n")
    posicoes = []
    for i, obj in enumerate(objetos, 1):
        posicoes.append(len(saida))
        saida += str(i).encode() + b" 0 obj\n" + obj + b"\nendobj\n"
    xref = len(saida)
    saida += b"xref\n0 6\n0000000000 65535 f \n" + b"".join(("%010d 00000 n \n" % p).encode() for p in posicoes)
    saida += b"trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n" + str(xref).encode() + b"\n%%EOF\n"
    return bytes(saida)


def gravar(nome, dados):
    with open(os.path.join(PASTA, nome), "wb") as f:
        f.write(dados)
    print("gerado", nome, f"({len(dados) // 1024} KB)")


def salvar(img, nome, **opcoes):
    img.save(os.path.join(PASTA, nome), **opcoes)
    print("gerado", nome, f"({os.path.getsize(os.path.join(PASTA, nome)) // 1024} KB)")


def main():
    salvar(praia(640, 480, 31), "praia_640x480.bmp", format="BMP")
    salvar(cidade_noite(640, 480, 32), "cidade_noite_640x480.bmp", format="BMP")
    salvar(campo(640, 480, 33), "campo_640x480.bmp", format="BMP")

    foto = cena(640, 480, 1)                          # a mesma cena da foto_exemplo.bmp
    salvar(foto, "foto.jpg", format="JPEG", quality=90)
    salvar(foto, "foto_grande.png", format="PNG")
    foto.save(os.path.join(PASTA, "jpg_renomeado.bmp"), format="JPEG", quality=90)
    print("gerado jpg_renomeado.bmp (um JPG com nome de .bmp)")

    gravar("documento.pdf", pdf([
        "Relatório de teste do Ghost Frame",
        "Este PDF existe para ser escondido dentro de uma foto BMP.",
        "Depois de extraído, ele deve abrir igual ao original.",
        "",
        "Projeto final de Algoritmos e Estruturas de Dados II - UTFPR.",
    ]))
    texto = ("Anotações do teste geral\n"
             "\n"
             "- Esconder e extrair: a mensagem volta igual, com acentos (ç, ã, é).\n"
             "- Rastrear: 4 cópias em saida/copias e o livro-razão em saida/lote.csv.\n"
             "- Selar: \"Imagem íntegra\"; depois de pintar um pixel, \"Imagem alterada\".\n")
    gravar("anotacoes.txt", texto.encode("utf-8"))

    pasta = os.path.join(PASTA, PASTA_ACENTOS)
    os.makedirs(pasta, exist_ok=True)
    shutil.copyfile(os.path.join(PASTA, "foto_exemplo.bmp"), os.path.join(pasta, "foto_exemplo.bmp"))
    print("gerado", PASTA_ACENTOS + "/foto_exemplo.bmp")


if __name__ == "__main__":
    main()
