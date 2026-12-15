#!/usr/bin/env python3
"""Folha do Lio v9: variante A magra, pernas curtas, chapeu de cowboy
marrom do avo (sem gorro). Frente/lado/costas ampliado + tamanho do jogo.
Uso: python3 tools/lio_variantes.py [saida.png]
"""
import sys
from PIL import Image, ImageDraw, ImageFont

PAL = {
 'w':(255,255,255),'s':(240,190,150),'a':(247,237,210),'A':(201,168,106),
 'r':(217,79,92),'2':(158,43,63),'y':(255,210,63),'B':(46,95,158),
 'E':(255,224,189),'F':(244,177,131),'3':(246,196,83),'4':(217,154,53),
 '5':(184,119,36),'6':(116,220,126),'7':(47,174,78),'8':(28,122,56),
 't':(138,90,48),'T':(107,68,35),'U':(110,69,37),'V':(74,46,26),
 'J':(23,58,46),'K':(61,43,43),'m':(207,212,220),'n':(230,235,255),
}
OUT = (43,32,48)

# 14x18: chapeu de cowboy (aba larga curvada, copa com vinco, faixa),
# franja loira sob a aba, orelhas pontudas, corpo magro, pernas curtas.
DOWN=[
".....tttt.....",
"....tttttt....",
"....tTttTt....",
"...tttttttt...",
"...VVVyyVVV...",
"tUUUUUUUUUUUUt",
".VVUUUUUUUUVV.",
".s34KK343KK4s.",
".s3EJwEEwJE3s.",
".s4EEFEVEE4s..",
"..s776aa677s..",
"..s77777777s..",
"..s87777788s..",
"....UUyyUU....",
"...88888888...",
"....aA..Aa....",
"...UUU..UUU...",
"...VVV..VVV...",
]
UP=[
".....tttt.....",
"....tttttt....",
"....tTttTt....",
"...tttttttt...",
"...VVVyyVVV...",
"tUUUUUUUUUUUUt",
".VVUUUUUUUUVV.",
".s3333333333s.",
".sF433333334s.",
"..5333333335..",
"..s77mmmm77s..",
"..s77mnnnnm8s.",
"..s7mnynym88s.",
"....UUyyUU....",
"...88888888...",
"....aA..Aa....",
"...UUU..UUU...",
"...VVV..VVV...",
]
SIDE=[
".....tttt.....",
"....tttttt....",
"....tTttTt....",
"...tttttttt...",
"...VVVyyVVV...",
"tUUUUUUUUUUUUt",
".VVUUUUUUUUVV.",
"..3334343K43..",
"..333EEEJw3s..",
"..433EEEEVF...",
"...76aa778s...",
"...76aa778s...",
"...8777778s...",
"....UUyyUU....",
"...8888888....",
"....aA.Aa.....",
"...UUU.UUU....",
"...VVV.VVV....",
]

VARIANTS=[('Lio v9 - chapeu do avo',DOWN,SIDE,UP)]

def draw_map(img, rows, ox, oy, scale):
    d=ImageDraw.Draw(img)
    cells={(c,r) for r,row in enumerate(rows) for c,ch in enumerate(row) if ch!='.'}
    for c,r in cells:
        for dx,dy in ((1,0),(-1,0),(0,1),(0,-1)):
            if (c+dx,r+dy) not in cells:
                x,y=ox+(c+dx)*scale,oy+(r+dy)*scale
                d.rectangle([x,y,x+scale-1,y+scale-1],fill=OUT)
    for r,row in enumerate(rows):
        for c,ch in enumerate(row):
            if ch=='.': continue
            x,y=ox+c*scale,oy+r*scale
            d.rectangle([x,y,x+scale-1,y+scale-1],fill=PAL[ch])

def main():
    for name,down,side,up in VARIANTS:
        for rows in (down,side,up):
            assert len(rows)==18 and all(len(r)==14 for r in rows), [len(r) for r in rows]
    out=sys.argv[1] if len(sys.argv)>1 else 'variantes-lio.png'
    S=16
    img=Image.new('RGB',(3*15*S+32,44+19*S+110),(18,22,38))
    d=ImageDraw.Draw(img)
    try: font=ImageFont.load_default(size=22)
    except TypeError: font=ImageFont.load_default()
    d.text((16,10),'Lio v9 - chapeu de cowboy do avo, pernas curtas',fill=(255,210,63),font=font)
    for i,rows in enumerate((DOWN,SIDE,UP)):
        draw_map(img,rows,16+i*15*S,44,S)
    y=44+19*S+14
    for i,rows in enumerate((DOWN,SIDE,UP)):
        draw_map(img,rows,16+i*70,y,4)
        draw_map(img,rows,16+i*70+62,y,2)
    img.save(out)
    print(out,img.size)

if __name__=='__main__':
    main()
