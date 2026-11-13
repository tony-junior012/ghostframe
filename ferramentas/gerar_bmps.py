"""Gera BMPs de exemplo (24 bits, sem compressao) para testar o Ghost Frame.
Uso:  python ferramentas/gerar_bmps.py        (precisa de: pip install pillow)
"""
import math
import os
import random
from PIL import Image, ImageDraw, ImageFilter

PASTA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "exemplos")


def cena(largura, altura, semente):
    """Imagem com degrade, circulos e um pouco de ruido: parece uma foto."""
    rnd = random.Random(semente)
    img = Image.new("RGB", (largura, altura))
    px = img.load()
    for y in range(altura):
        for x in range(largura):
            px[x, y] = (int(255 * x / max(largura - 1, 1)),
                        int(255 * y / max(altura - 1, 1)),
                        int(128 + 100 * math.sin((x + y) / 23.0)))
    d = ImageDraw.Draw(img)
    for _ in range(12):
        cx, cy = rnd.randrange(largura), rnd.randrange(altura)
        r = rnd.randrange(max(largura, altura) // 12 + 2, max(largura, altura) // 4 + 3)
        cor = (rnd.randrange(256), rnd.randrange(256), rnd.randrange(256))
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=cor, width=3)
    img = img.filter(ImageFilter.GaussianBlur(1))
    px = img.load()
    for _ in range(largura * altura // 6):
        x, y = rnd.randrange(largura), rnd.randrange(altura)
        r, g, b = px[x, y]
        k = rnd.randrange(-12, 13)
        px[x, y] = (min(255, max(0, r + k)), min(255, max(0, g + k)), min(255, max(0, b + k)))
    return img


if __name__ == "__main__":
    os.makedirs(PASTA, exist_ok=True)
    for nome, w, h, s in [("foto_exemplo.bmp", 640, 480, 1),
                          ("pequena_64x64.bmp", 64, 64, 2),
                          ("impar_63x47.bmp", 63, 47, 3)]:
        caminho = os.path.join(PASTA, nome)
        cena(w, h, s).save(caminho, format="BMP")   # Pillow grava BMP 24 bits
        print("gerado", os.path.normpath(caminho), f"({w}x{h})")
