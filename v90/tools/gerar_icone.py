#!/usr/bin/env python3
"""Icone GMenu2X 48x48 de A Lenda da Alvorada (v13).

Sofia crianca de chapeu de cowboy do avo, espada erguida e Cristal da
Aurora ao fundo, preenchendo o quadro todo para ler bem pequeno.
"""
from PIL import Image, ImageDraw
import pathlib

W = H = 48
im = Image.new("RGB", (W, H))
d = ImageDraw.Draw(im)

# ceu do amanhecer
for y in range(H):
    if y < 20:
        c = (18 + y, 24 + y * 2, 70 + y * 2)
    elif y < 38:
        t = y - 20
        c = (38 + t * 8, 64 + t * 3, 110 - t * 2)
    else:
        c = (214, 164, 62)
    d.line([(0, y), (W - 1, y)], fill=c)
# estrelas
for x, y in [(4, 4), (12, 2), (42, 6), (36, 2), (6, 10)]:
    d.point((x, y), fill=(255, 244, 190))

OUT = (38, 26, 18)

# Cristal da Aurora ao fundo (direita)
crystal = [(34, 2), (42, 14), (38, 30), (34, 36), (30, 30), (26, 14)]
d.polygon(crystal, fill=(64, 170, 225), outline=(235, 252, 255))
d.polygon([(34, 5), (39, 14), (36, 28), (34, 32), (32, 28), (29, 14)],
          fill=(150, 220, 250))
d.line([(34, 5), (34, 32)], fill=(255, 255, 255))
for x, y in [(24, 10), (44, 20), (27, 26)]:
    d.point((x, y), fill=(255, 255, 255))
    d.point((x - 1, y), fill=(160, 230, 255))
    d.point((x + 1, y), fill=(160, 230, 255))

# espada erguida (diagonal, ponta no alto a direita)
d.line([(29, 25), (43, 5)], fill=OUT, width=4)
d.line([(29, 25), (43, 5)], fill=(240, 248, 255), width=2)
d.line([(31, 24), (42, 8)], fill=(255, 255, 255), width=1)
d.line([(25, 22), (31, 28)], fill=(255, 196, 64), width=3)  # guarda
d.line([(25, 22), (31, 28)], fill=OUT, width=1)
d.ellipse([26, 25, 30, 29], fill=(198, 142, 94), outline=OUT)  # mao

# corpo: tunica verde, cinto, perninhas curtas e botas
d.rectangle([10, 29, 25, 41], fill=(34, 164, 74), outline=OUT)
d.rectangle([10, 36, 25, 38], fill=(116, 72, 32))
d.rectangle([16, 36, 19, 38], fill=(255, 196, 64))
d.rectangle([12, 42, 16, 45], fill=(240, 226, 190), outline=OUT)
d.rectangle([20, 42, 24, 45], fill=(240, 226, 190), outline=OUT)
d.rectangle([11, 45, 17, 47], fill=(92, 54, 28), outline=OUT)
d.rectangle([19, 45, 25, 47], fill=(92, 54, 28), outline=OUT)
# braco esquerdo + escudo azul com emblema
d.rectangle([7, 30, 10, 36], fill=(34, 164, 74), outline=OUT)
d.polygon([(2, 30), (10, 30), (10, 38), (6, 43), (2, 38)],
          fill=(52, 110, 220), outline=OUT)
d.polygon([(4, 32), (8, 32), (8, 37), (6, 40), (4, 37)],
          fill=(140, 200, 255))
d.point((6, 35), fill=(255, 214, 64))

# rosto de crianca determinada
d.rectangle([11, 18, 24, 29], fill=(198, 142, 94), outline=OUT)
d.rectangle([11, 18, 24, 20], fill=(110, 66, 34))          # franja castanha
for x in (12, 16, 20, 23):
    d.point((x, 21), fill=(110, 66, 34))
d.line([(13, 22), (15, 23)], fill=OUT, width=1)             # sobrancelhas
d.line([(22, 22), (20, 23)], fill=OUT, width=1)
d.rectangle([13, 24, 15, 26], fill=(24, 60, 44))            # olhos
d.rectangle([20, 24, 22, 26], fill=(24, 60, 44))
d.point((14, 24), fill=(255, 255, 255))
d.point((21, 24), fill=(255, 255, 255))
d.point((12, 27), fill=(255, 170, 150))                     # bochechas
d.point((23, 27), fill=(255, 170, 150))
d.line([(16, 28), (19, 28)], fill=(150, 84, 52), width=1)  # boquinha seria
d.point((10, 23), fill=(198, 142, 94))                     # orelhas
d.point((25, 23), fill=(198, 142, 94))

# cabelo comprido + tranca com lacinho vermelho
d.rectangle([9, 20, 10, 34], fill=(110, 66, 34), outline=OUT)
d.rectangle([25, 20, 26, 30], fill=(110, 66, 34), outline=OUT)
for i in range(4):
    d.rectangle([25 + (i % 2), 30 + i * 3, 27 - (i % 2), 32 + i * 3], fill=(96, 56, 28), outline=OUT)
d.rectangle([24, 29, 28, 31], fill=(220, 48, 48), outline=OUT)

# chapeu de cowboy do avo: copa com vinco, faixa e aba larga curvada
d.polygon([(12, 14), (13, 6), (17, 4), (21, 6), (23, 14)],
          fill=(146, 92, 44), outline=OUT)
d.polygon([(15, 12), (16, 7), (19, 7), (20, 12)], fill=(116, 70, 32))
d.rectangle([12, 12, 23, 14], fill=(84, 48, 24))
d.rectangle([16, 12, 19, 14], fill=(255, 196, 64), outline=OUT)
d.polygon([(3, 17), (7, 14), (28, 14), (32, 17), (28, 19), (7, 19)],
          fill=(164, 104, 50), outline=OUT)
d.line([(7, 15), (28, 15)], fill=(196, 136, 72))

out = pathlib.Path.home() / "workspace/your_files/lenda-de-auralia-v90/games/lenda-auralia/icon.png"
out.parent.mkdir(parents=True, exist_ok=True)
im.save(out)
big = im.resize((384, 384), Image.NEAREST)
big.save(pathlib.Path.home() /
         "workspace/games/lenda-auralia-v90/screenshots-jogo/icone.png")
print(out, im.size)
