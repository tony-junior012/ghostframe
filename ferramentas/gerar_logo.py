"""Gera as imagens do logo usadas pelo programa, a partir de recursos/logo.svg.

Saidas (em recursos/):
  logo_dados.h     os PNGs (logo completo e icone) como vetores de bytes em C
  ghostframe.ico   o icone em varios tamanhos
  ghostframe.res   o mesmo icone como recurso do Windows (executavel e janela)

Uso:  python ferramentas/gerar_logo.py        (precisa de: pip install pillow
e do Microsoft Edge, usado sem janela para desenhar o SVG)
Rode de novo somente se o logo mudar; as saidas ficam guardadas no projeto.
"""
import io
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

RAIZ = Path(__file__).resolve().parent.parent
RECURSOS = RAIZ / "recursos"
SVG = RECURSOS / "logo.svg"

LARGURA, ALTURA = 1588, 963          # tamanho do SVG
ICONE = (448, 0, 1139, 691)          # recorte do emblema (sem o texto "GhostFrame")


def achar_edge():
    for c in (os.environ.get("EDGE", ""),
              r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
              r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
              shutil.which("msedge") or ""):
        if c and os.path.exists(c):
            return c
    sys.exit("Nao achei o Microsoft Edge (defina a variavel EDGE com o caminho).")


def desenhar_svg():
    """Desenha o SVG com o Edge em dobro do tamanho, com fundo transparente."""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        tmp = Path(tmp)
        shutil.copy(SVG, tmp / "logo.svg")
        (tmp / "p.html").write_text(
            '<!doctype html><body style="margin:0;background:transparent">'
            f'<img src="logo.svg" width="{LARGURA}" height="{ALTURA}" style="display:block">',
            encoding="utf-8")
        saida = tmp / "logo.png"
        subprocess.run([achar_edge(), "--headless=new", "--disable-gpu",
                        f"--user-data-dir={tmp / 'perfil'}", "--hide-scrollbars",
                        "--default-background-color=00000000",
                        "--force-device-scale-factor=2",
                        f"--window-size={LARGURA},{ALTURA}",
                        f"--screenshot={saida}", (tmp / "p.html").as_uri()],
                       check=True, capture_output=True, timeout=60)
        with Image.open(saida) as im:
            return im.convert("RGBA")


def png_bytes(im):
    b = io.BytesIO()
    im.save(b, format="PNG", optimize=True)
    return b.getvalue()


def vetor_c(nome, dados):
    linhas = [f"static const unsigned char {nome}[{len(dados)}] = {{"]
    for i in range(0, len(dados), 20):
        linhas.append("    " + ",".join(str(v) for v in dados[i:i + 20]) + ",")
    linhas.append("};")
    return "\n".join(linhas)


def recurso_res(caminho_ico):
    """Monta um arquivo .res (formato binario de recursos do Windows) com o icone.

    Gerar o .res aqui evita o pre-processador do windres, que falha quando o
    compilador esta numa pasta com espacos (como "Program Files"). O nome
    GLFW_ICON faz a raylib usar o icone tambem na janela e na barra de tarefas."""
    ico = Path(caminho_ico).read_bytes()
    quantas = struct.unpack_from("<H", ico, 4)[0]

    def ordinal(n):
        return struct.pack("<HH", 0xFFFF, n)

    def entrada(tipo, nome, dados):
        ident = tipo + nome
        ident += b"\0" * (-len(ident) % 4)                       # alinha em 4 bytes
        sufixo = struct.pack("<IHHII", 0, 0x1030, 0x0409, 0, 0)    # versao, memoria, idioma
        cab = struct.pack("<II", len(dados), 8 + len(ident) + len(sufixo)) + ident + sufixo
        return cab + dados + b"\0" * (-len(dados) % 4)

    res = entrada(ordinal(0), ordinal(0), b"")                    # entrada vazia obrigatoria
    grupo = struct.pack("<HHH", 0, 1, quantas)
    for i in range(quantas):
        largura, altura, cores, r, planos, bits, tam, pos = struct.unpack_from("<BBBBHHII", ico, 6 + 16 * i)
        res += entrada(ordinal(3), ordinal(i + 1), ico[pos:pos + tam])          # RT_ICON
        grupo += struct.pack("<BBBBHHIH", largura, altura, cores, r, planos, bits, tam, i + 1)
    nome = "GLFW_ICON".encode("utf-16-le") + b"\0\0"
    res += entrada(ordinal(14), nome, grupo)                                   # RT_GROUP_ICON
    return res


def main():
    cheio = desenhar_svg()

    completo = cheio.resize((1100, round(1100 * ALTURA / LARGURA)), Image.LANCZOS)

    # Emblema: os "buracos" do desenho sao transparentes e foram pensados para um
    # fundo claro; pintamos de branco o interior da moldura para o icone ficar
    # igual em qualquer fundo (barra de tarefas escura, menu azul-marinho).
    recorte = cheio.crop(tuple(v * 2 for v in ICONE))
    fundo = Image.new("RGBA", recorte.size, (0, 0, 0, 0))
    ImageDraw.Draw(fundo).rectangle((8, 8, recorte.width - 9, recorte.height - 9), fill=(255, 255, 255, 255))
    fundo.alpha_composite(recorte)
    icone = fundo.resize((256, 256), Image.LANCZOS)

    partes = [
        "/* Gerado por ferramentas/gerar_logo.py a partir de recursos/logo.svg. Nao edite.\n"
        " * As imagens vao dentro do executavel: o programa nao depende de arquivos soltos. */",
        "#ifndef LOGO_DADOS_H", "#define LOGO_DADOS_H", "",
        vetor_c("LOGO_COMPLETO_PNG", png_bytes(completo)), "",
        vetor_c("LOGO_ICONE_PNG", png_bytes(icone)), "",
        "#endif /* LOGO_DADOS_H */", ""]
    (RECURSOS / "logo_dados.h").write_text("\n".join(partes), encoding="ascii", newline="\n")
    icone.save(RECURSOS / "ghostframe.ico", sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
    (RECURSOS / "ghostframe.res").write_bytes(recurso_res(RECURSOS / "ghostframe.ico"))
    print("gerados recursos/logo_dados.h, ghostframe.ico e ghostframe.res")


if __name__ == "__main__":
    main()
