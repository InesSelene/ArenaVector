#!/usr/bin/env python3
"""Compara capturas: web a la izquierda, nativo a la derecha, en un solo PNG con etiquetas.
Uso: python3 tools/sidebyside.py web.png nativo.png salida.png"""
import sys
from PIL import Image, ImageDraw

web, nat, out = sys.argv[1:4]
a, b = Image.open(web).convert('RGB'), Image.open(nat).convert('RGB')
h = max(a.height, b.height)
img = Image.new('RGB', (a.width + b.width + 12, h + 22), (20, 20, 20))
img.paste(a, (0, 22)); img.paste(b, (a.width + 12, 22))
d = ImageDraw.Draw(img)
d.text((8, 5), 'WEB', fill=(255, 255, 255)); d.text((a.width + 20, 5), 'NATIVO', fill=(255, 255, 255))
img.save(out)
