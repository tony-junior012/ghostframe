"""Gera BMPs de exemplo (24 bits, sem compressao) para testar o Ghost Frame.
Uso:  python ferramentas/gerar_bmps.py        (precisa de: pip install pillow)
"""
import math
import os
import random
from PIL import Image, ImageFilter

PASTA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "exemplos")


def misturar(a, b, t):
    """Interpola duas cores (t = 0 -> a, t = 1 -> b)."""
    t = min(1.0, max(0.0, t))
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def cena(largura, altura, semente):
    """Paisagem ao entardecer: ceu em degrade, sol, tres cordilheiras, um lago com
    reflexo e ruido de sensor (toda foto real tem ruido; e nele que os bits se escondem)."""
    rnd = random.Random(semente)
    W, H = largura, altura
    horizonte = int(H * 0.68)                     # onde o lago comeca
    sol_x, sol_y, sol_r = W * 0.68, H * 0.50, max(4, H * 0.075)

    def ceu(y):
        t = y / max(horizonte, 1)
        if t < 0.55:
            return misturar((38, 44, 92), (196, 104, 110), t / 0.55)
        return misturar((196, 104, 110), (250, 178, 112), (t - 0.55) / 0.45)

    # tres cordilheiras: (altura media, amplitude, frequencias, fase, cor), da mais distante para a mais proxima
    serras = []
    for k, (base, amp, cor) in enumerate([(0.52, 0.06, (122, 84, 118)),
                                          (0.58, 0.07, (78, 52, 86)),
                                          (0.64, 0.05, (40, 30, 52))]):
        serras.append((H * base, H * amp, rnd.uniform(0.006, 0.012) * 640 / W,
                       rnd.uniform(0.02, 0.04) * 640 / W, rnd.uniform(0, 6.28), cor))

    def cor_em(x, y):
        c = ceu(y)
        d = math.hypot(x - sol_x, y - sol_y)
        if d < sol_r:
            c = (255, 222, 150)
        elif d < sol_r * 2.6:                        # brilho em volta do sol
            c = misturar(c, (255, 210, 140), (1 - (d - sol_r) / (sol_r * 1.6)) * 0.55)
        for base, amp, f1, f2, fase, cor in serras:
            topo = base - amp * (math.sin(x * f1 + fase) + 0.35 * math.sin(x * f2 + 2 * fase))
            if y > topo:
                nevoa = 0.25 * (1 - (y - topo) / (H * 0.25))   # perto do cume, mais clara
                c = misturar(cor, ceu(topo), max(0.0, nevoa))
        return c

    img = Image.new("RGB", (W, H))
    px = img.load()
    for y in range(H):
        for x in range(W):
            if y < horizonte:
                r, g, b = cor_em(x, y)
            else:                                     # lago: reflexo ondulado e mais escuro
                prof = (y - horizonte) / max(1, H - horizonte)        # 0 no horizonte, 1 embaixo
                rx = x + (1 + 5 * prof) * math.sin(y * 0.8 + x * 0.004)  # ondas horizontais
                ry = 2 * horizonte - y
                r, g, b = misturar(cor_em(rx, max(0, min(horizonte - 1, ry))), (20, 24, 40), 0.30 + 0.2 * prof)
            k = rnd.gauss(0, 2.2)                     # ruido de sensor
            px[x, y] = (int(min(255, max(0, r + k))), int(min(255, max(0, g + k))),
                        int(min(255, max(0, b + k))))
    return img.filter(ImageFilter.GaussianBlur(0.6))


if __name__ == "__main__":
    os.makedirs(PASTA, exist_ok=True)
    for nome, w, h, s in [("foto_exemplo.bmp", 640, 480, 1),
                          ("pequena_64x64.bmp", 64, 64, 2),
                          ("impar_63x47.bmp", 63, 47, 3)]:
        caminho = os.path.join(PASTA, nome)
        cena(w, h, s).save(caminho, format="BMP")   # Pillow grava BMP 24 bits
        print("gerado", os.path.normpath(caminho), f"({w}x{h})")
