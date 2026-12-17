# Genera los iconos de los botones táctiles (client/public/icons/*.svg, blanco relleno, viewBox 64). Uso: OUT=client/public/icons python3 tools/icons_gen.py
import os
H='<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">'
F='fill="#fff"'
I={}
# bala grande (fuego)
I['fire']=f'<path {F} d="M24 22c0-8 4-15 8-19 4 4 8 11 8 19v26H24z"/><rect {F} x="22" y="51" width="20" height="9" rx="1.5"/><rect x="24" y="44" width="16" height="2.5" fill="rgba(0,0,0,.35)"/>'
# fusil con mira (apuntar): silueta de fusil + retícula
I['aim']=f'<path {F} d="M2 32h36l3-3h10v3h11v5H50l-2 3H38l-2 3h-6l3 10h-8l-4-10H12l-6 6H2z"/><rect {F} x="20" y="22" width="16" height="6" rx="2"/><circle cx="48" cy="14" r="9" fill="none" stroke="#fff" stroke-width="3"/><path d="M48 2v7M48 19v7M36 14h7M53 14h7" stroke="#fff" stroke-width="3"/>'
# cargador + flecha circular (recargar)
I['reload']=f'<circle cx="32" cy="32" r="24" fill="none" stroke="#fff" stroke-width="4" stroke-dasharray="58 18" stroke-linecap="round"/><path {F} d="M52 12l4 14-14-3z"/><path {F} d="M12 52l-4-14 14 3z"/><path {F} d="M25 18h14v6l-2 2 3 20H24l3-20-2-2z"/><path d="M26 32h12M26 38h12" stroke="rgba(0,0,0,.4)" stroke-width="2"/>'
# cambiar arma: pistola + fusil con flechas
I['swap']=f'<path {F} d="M6 20h30l2-2h8v3h12v4H46l-2 3H36l-2 3h-5l2 6h-6l-2-6H14l-5 4H4v-8z"/><path {F} d="M30 46h22v6H42l-3 8h-7l2-8h-4z"/><path d="M8 50h14M8 50l5-4M8 50l5 4" stroke="#fff" stroke-width="3.5" fill="none" stroke-linecap="round"/>'
# granada de fragmentación con anilla y arco de lanzamiento
I['grenade']=f'<ellipse {F} cx="28" cy="40" rx="15" ry="18"/><path d="M14 34h28M14 46h28M28 22v36" stroke="rgba(0,0,0,.4)" stroke-width="2.5"/><rect {F} x="21" y="14" width="14" height="8" rx="2"/><path {F} d="M33 14l14-6 2 4-14 5z"/><circle cx="16" cy="12" r="5" fill="none" stroke="#fff" stroke-width="3"/><path d="M44 30c6-10 12-14 16-14" stroke="#fff" stroke-width="3" fill="none" stroke-dasharray="3 3" stroke-linecap="round"/>'
# cuchillo de combate (golpe)
I['melee']=f'<path {F} d="M6 58l12-12 6 6-12 12z"/><path {F} d="M14 40l10 10 4-4-10-10z"/><path {F} d="M24 40L52 6c5-1 7 1 6 6L28 44z"/><path d="M30 36l20-24" stroke="rgba(0,0,0,.35)" stroke-width="2.5"/>'
# soldado agachado con fusil
I['crouch']=f'<circle {F} cx="22" cy="10" r="6.5"/><path {F} d="M16 18h10l6 8h26v5H34l-4-2-1 11 9 2c3 1 4 3 4 6v12h-7V49l-12-2c-4-1-6-4-6-8l1-10-5 4-3-4z"/><path {F} d="M14 46l12 3-2 7H10z"/>'
# saltar: figura saltando + flecha
I['jump']=f'<circle {F} cx="36" cy="14" r="6"/><path {F} d="M30 21l10 2 6 10-4 2-5-7-2 10 8 6-3 4-9-7-6 12-6-2 7-14-6-1-5 6-4-3 7-9z"/><path {F} d="M10 14l6-8 6 8h-4v10h-4V14z"/>'
# recoger arma: mano + fusil + flecha abajo
I['use']=f'<path {F} d="M6 40h32l2-2h8v3h10v4H48l-2 3H38l-2 3h-6l2 6h-7l-2-6H14l-5 4H4v-9z"/><path {F} d="M28 4h8v14h7l-11 12-11-12h7z"/>'
I['board']=f'<rect {F} x="10" y="14" width="44" height="6" rx="2"/><rect {F} x="10" y="29" width="44" height="6" rx="2"/><rect {F} x="10" y="44" width="44" height="6" rx="2"/>'
I['pause']=f'<rect {F} x="18" y="14" width="9" height="36" rx="2"/><rect {F} x="37" y="14" width="9" height="36" rx="2"/>'
out=os.environ['OUT']
for k,v in I.items(): open(f'{out}/{k}.svg','w').write(H+v+'</svg>')
