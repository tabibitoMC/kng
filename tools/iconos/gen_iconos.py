#!/usr/bin/env python3
"""Convierte los iconos de tools/iconos/<estilo>/*.png en kernel/iconos_temas.h (64x64, ARGB con alfa premultiplicado).
Origen y licencias: ver tools/iconos/CREDITOS.md. Uso: python3 tools/iconos/gen_iconos.py"""
from PIL import Image
import os, zlib
B=os.path.dirname(os.path.abspath(__file__))
ESTILOS=['aero','windows11','mac']
APPS=['navegador','archivos','terminal','notas','calculadora','snake','ajustes','monitor','programas']   # dock 1..9
S=64
out=['/* Generado por tools/iconos/gen_iconos.py: iconos del dock por estilo (64x64, 0xAARRGGBB premultiplicado,',
     ' * comprimidos con deflate; gui.c los descomprime con viru_inflate al elegir el estilo). No editar. */',
     '#define ICO_S %d' % S]
tabla=[]
for si,st in enumerate(ESTILOS):
    raw=bytearray()
    for a in APPS:
        im=Image.open(os.path.join(B,st,a+'.png')).convert('RGBA').resize((S,S),Image.LANCZOS)
        for r,g,b,al in im.get_flattened_data() if hasattr(im,'get_flattened_data') else im.getdata():
            v=(al<<24)|((r*al//255)<<16)|((g*al//255)<<8)|(b*al//255)
            raw+=v.to_bytes(4,'little')
    co=zlib.compressobj(9,zlib.DEFLATED,-15); z=co.compress(bytes(raw))+co.flush()
    out.append('static const uint8_t ICO_Z%d[%d]={' % (si,len(z)))
    for i in range(0,len(z),32): out.append(' '+','.join(str(b) for b in z[i:i+32])+',')
    out.append('};'); tabla.append((si,len(z)))
out.append('static const uint8_t *const ICO_Z[3]={ICO_Z0,ICO_Z1,ICO_Z2};')
out.append('static const int ICO_ZN[3]={%s};' % ','.join(str(n) for _,n in tabla))
open(os.path.join(B,'..','..','kernel','iconos_temas.h'),'w').write('\n'.join(out)+'\n')
print('kernel/iconos_temas.h listo')
