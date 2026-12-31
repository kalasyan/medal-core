"""The pack's own artwork: draws the cards' pictures and the icon. usage: art.py ASSETS_DIR RES_DIR (needs resvg_py, pillow)"""
import io
import math
import sys
from pathlib import Path

import resvg_py
from PIL import Image

W, H = 900, 1200


def pt(cx, cy, r, deg):
    a = math.radians(deg)
    return cx + r * math.cos(a), cy + r * math.sin(a)


def poly(cx, cy, r, n, rot=0):
    return " ".join("%.1f,%.1f" % pt(cx, cy, r, rot + 360 * i / n) for i in range(n))


def hexgrid(size, color, op, seed=7):
    out, dy = [], size * 1.5
    for j in range(-1, int(H / dy) + 2):
        for i in range(-1, int(W / (size * 1.732)) + 2):
            x, y = (i + (j % 2) / 2) * size * 1.732, j * dy
            lit = (i * 73 + j * 151 + seed) % 11 == 0
            out.append(f'<polygon points="{poly(x, y, size * .96, 6, 30)}" fill="{color if lit else "none"}" fill-opacity="{op * .5}" '
                       f'stroke="{color}" stroke-opacity="{op}" stroke-width="2.5"/>')
    return "".join(out)


def rays(cx, cy, n, color, op, rot=0):
    d = ""
    for i in range(n):
        a, b = pt(cx, cy, 1800, rot + 360 * i / n), pt(cx, cy, 1800, rot + 360 * (i + .5) / n)
        d += f"M{cx},{cy}L{a[0]:.0f},{a[1]:.0f}L{b[0]:.0f},{b[1]:.0f}Z"
    return f'<path d="{d}" fill="{color}" fill-opacity="{op}"/>'


def mirror(body):
    return body + f'<g transform="scale(-1,1)">{body}</g>'


# Emblems, drawn round 0,0, about 400 high; `c`: light, mid, dark, line
def wings(c):
    return (f'<path d="M6,-20 C70,-26 128,14 130,84 C130,160 74,214 6,236 Z" fill="url(#shell)" stroke="{c[3]}" stroke-width="7"/>'
            f'<path d="M24,6 C70,6 104,40 104,88 C104,128 82,160 56,184 C76,120 66,54 24,6 Z" fill="{c[0]}" fill-opacity=".55"/>'
            f'<path d="M132,40 L196,4 L214,30 L236,24 M134,96 L206,96 L220,126 L244,128 M116,156 L176,190 L178,224 L202,238" '
            f'fill="none" stroke="{c[3]}" stroke-width="24" stroke-linejoin="round" stroke-linecap="round"/>'
            f'<path d="M132,40 L196,4 L214,30 L236,24 M134,96 L206,96 L220,126 L244,128 M116,156 L176,190 L178,224 L202,238" '
            f'fill="none" stroke="{c[1]}" stroke-width="11" stroke-linejoin="round" stroke-linecap="round"/>')


def thorax(c):
    return (f'<path d="M0,-112 C62,-112 112,-84 116,-34 C90,-20 40,-14 0,-14 Z" fill="url(#shell)" stroke="{c[3]}" stroke-width="7"/>'
            f'<path d="M14,-96 C54,-94 86,-78 94,-50 C66,-62 40,-66 14,-66 Z" fill="{c[0]}" fill-opacity=".6"/>')


def eyes(glow):
    return f'<path d="M20,-142 L62,-158 L54,-134 L26,-126 Z" fill="{glow}"/>'


def kabuto(c, glow):  # rhinoceros beetle: one forked horn
    head = f'<path d="M0,-108 L62,-112 L78,-146 L48,-176 L0,-180 Z" fill="url(#shell)" stroke="{c[3]}" stroke-width="7"/>'
    horn = (f'<path d="M-4,-168 L30,-176 L24,-262 L62,-300 L112,-306 L122,-350 L88,-332 L84,-348 L54,-326 L22,-296 L-4,-296 Z" '
            f'fill="url(#shell)" stroke="{c[3]}" stroke-width="7" stroke-linejoin="round"/>'
            f'<path d="M8,-186 L16,-262 L58,-314 L30,-276 L28,-190 Z" fill="{c[0]}" fill-opacity=".7"/>')
    return mirror(wings(c)) + mirror(thorax(c)) + mirror(horn) + mirror(head) + mirror(eyes(glow))


def stag(c, glow):  # stag beetle: two jaws
    head = f'<path d="M0,-106 L74,-110 L104,-140 L84,-182 L34,-172 L0,-178 Z" fill="url(#shell)" stroke="{c[3]}" stroke-width="7"/>'
    jaw = (f'<path d="M46,-168 C120,-196 150,-250 118,-318 C108,-342 84,-358 58,-360 C84,-336 92,-312 88,-290 L62,-306 L78,-262 '
           f'C74,-226 56,-206 24,-196 Z" fill="url(#shell)" stroke="{c[3]}" stroke-width="7" stroke-linejoin="round"/>'
           f'<path d="M60,-182 C116,-214 126,-262 104,-312 C108,-262 92,-222 52,-196 Z" fill="{c[0]}" fill-opacity=".7"/>')
    return mirror(wings(c)) + mirror(thorax(c)) + mirror(jaw) + mirror(head) + mirror(eyes(glow))


def medal(r, c, inner):
    return (f'<polygon points="{poly(0, 0, r, 6, 30)}" fill="{c[3]}"/><polygon points="{poly(0, 0, r * .96, 6, 30)}" fill="url(#rim)"/>'
            f'<polygon points="{poly(0, 0, r * .82, 6, 30)}" fill="{c[3]}"/><polygon points="{poly(0, 0, r * .8, 6, 30)}" fill="{inner}"/>'
            + "".join(f'<circle cx="{x:.0f}" cy="{y:.0f}" r="{r * .035:.0f}" fill="{c[3]}" fill-opacity=".7"/>'
                      for x, y in (pt(0, 0, r * .89, 30 + 60 * i) for i in range(6))))


def svg(c, bg, body, w=W, h=H):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}"><defs>'
            f'<radialGradient id="bg" cx=".5" cy=".42" r=".85"><stop offset="0" stop-color="{bg[0]}"/><stop offset=".55" stop-color="{bg[1]}"/><stop offset="1" stop-color="{bg[2]}"/></radialGradient>'
            f'<linearGradient id="shell" x1="0" y1="0" x2=".6" y2="1"><stop offset="0" stop-color="{c[0]}"/><stop offset=".45" stop-color="{c[1]}"/><stop offset="1" stop-color="{c[2]}"/></linearGradient>'
            f'<linearGradient id="rim" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{c[0]}"/><stop offset=".5" stop-color="{c[1]}"/><stop offset=".52" stop-color="{c[2]}"/><stop offset="1" stop-color="{c[1]}"/></linearGradient>'
            f'<radialGradient id="glow"><stop offset="0" stop-color="{c[0]}" stop-opacity=".55"/><stop offset="1" stop-color="{c[1]}" stop-opacity="0"/></radialGradient>'
            f'<linearGradient id="floor" x1="0" y1="0" x2="0" y2="1"><stop offset=".55" stop-color="{bg[2]}" stop-opacity="0"/><stop offset="1" stop-color="{bg[2]}"/></linearGradient>'
            f'</defs>{body}</svg>')


def medabots():
    c = ("#FFE9A8", "#FFB020", "#C25A00", "#3A1400")
    b = '<rect width="900" height="1200" fill="url(#bg)"/>' + hexgrid(74, "#FFD27A", .16) + rays(450, 500, 18, "#FFFFFF", .045)
    b += '<circle cx="450" cy="510" r="430" fill="url(#glow)"/>'
    b += f'<g transform="translate(450,510)">{medal(370, c, "#7A2600")}</g><g transform="translate(450,565) scale(1.02)">{kabuto(c, "#9CFF4A")}</g>'
    return svg(c, ("#FF9A2E", "#C2410C", "#2A0B02"), b + '<rect width="900" height="1200" fill="url(#floor)"/>')


def navi():
    c = ("#E4FFFB", "#35D6C8", "#0B6E86", "#021F2E")
    b = '<rect width="900" height="1200" fill="url(#bg)"/>'
    b += "".join(f'<path d="M-50,{y} C200,{y - 90} 420,{y + 110} 950,{y - 40}" fill="none" stroke="#7FF5EA" stroke-opacity=".13" stroke-width="3"/>'
                 for y in range(40, 1240, 46))
    b += '<circle cx="450" cy="510" r="440" fill="url(#glow)"/><circle cx="450" cy="510" r="372" fill="#032B3C" fill-opacity=".78" stroke="#35D6C8" stroke-width="6"/>'
    for i in range(72):
        a, z = pt(450, 510, 362, i * 5), pt(450, 510, 318 if i % 18 == 0 else 334 if i % 6 == 0 else 348, i * 5)
        b += f'<line x1="{a[0]:.1f}" y1="{a[1]:.1f}" x2="{z[0]:.1f}" y2="{z[1]:.1f}" stroke="#A8FFF6" stroke-width="{7 if i % 6 == 0 else 3}"/>'
    for i in range(4):
        a, l, r = pt(450, 510, 436, i * 90 - 90), pt(450, 510, 376, i * 90 - 97), pt(450, 510, 376, i * 90 - 83)
        b += f'<path d="M{a[0]:.0f},{a[1]:.0f}L{l[0]:.0f},{l[1]:.0f}L{r[0]:.0f},{r[1]:.0f}Z" fill="{"#FF5A5A" if i == 0 else "#35D6C8"}"/>'
    b += f'<g transform="translate(450,560) scale(.86)">{stag(c, "#FFE066")}</g>'
    return svg(c, ("#1AA7B8", "#0A4C74", "#03101F"), b + '<rect width="900" height="1200" fill="url(#floor)"/>')


def ax():
    c = ("#FFFFFF", "#D9DEE8", "#6E7890", "#14060A")
    b = '<rect width="900" height="1200" fill="url(#bg)"/>'
    for i, (x, w, o) in enumerate(((-420, 120, .20), (-180, 40, .5), (40, 200, .14), (330, 60, .35), (560, 150, .16), (860, 30, .5), (980, 140, .2))):
        b += f'<path d="M{x},1200 L{x + 700},0 L{x + 700 + w},0 L{x + w},1200 Z" fill="{"#FFD23F" if i % 3 == 1 else "#FF5A4A"}" fill-opacity="{o}"/>'
    blade = ('<path d="M-46,470 L-46,-300 L0,-470 L46,-300 L46,470 Z" fill="#1B0509"/><path d="M-32,456 L-32,-296 L0,-420 L0,456 Z" fill="#FF6A4D"/>'
             '<path d="M0,456 L0,-420 L32,-296 L32,456 Z" fill="#A80F1E"/>')
    b += f'<circle cx="450" cy="510" r="460" fill="url(#glow)" fill-opacity=".6"/><g transform="translate(450,520) rotate(42)">{blade}</g><g transform="translate(450,520) rotate(-42)">{blade}</g>'
    b += f'<g transform="translate(450,560) scale(1.04)">{kabuto(c, "#FF3B30")}</g>'
    return svg(c, ("#E11D2E", "#7A0A18", "#14030A"), b + '<rect width="900" height="1200" fill="url(#floor)"/>')


for f in (medabots, navi, ax):
    png(f()).convert("RGB").resize((750, 1000), Image.LANCZOS).save(assets / f"{f.__name__}.webp", quality=90)
(res / "drawable-xxxhdpi").mkdir(parents=True, exist_ok=True)
png(icon()).save(res / "drawable-xxxhdpi" / "icon_fg.webp", lossless=True)
