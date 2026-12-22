#!/usr/bin/env python3
"""Compara los tramos con y sin copia de una partida en modo "alterna".

Uso: analizar-capa.py partida.csv [--desde SEGUNDO] [--turno SEGUNDOS]

La media de toda la partida no sirve si la escena cambia: el menu puede ir a 370 FPS y
el mapa a 55. Por eso se compara dentro del mismo estado de rendimiento y a los dos
lados de cada cambio de turno. Los intervalos remuestrean tramos enteros, no segundos.
"""
import argparse, csv, math, random, statistics as st

a = argparse.ArgumentParser()
a.add_argument("archivo")
a.add_argument("--desde", type=float, default=0, help="ignora lo anterior (menus, carga)")
a.add_argument("--turno", type=float, default=10)
a = a.parse_args()
random.seed(1)

tramos, fin = {}, 0.0
for r in csv.DictReader(open(a.archivo)):
    t, fps = float(r["segundo"]), float(r["fps"])
    dur, medio, n, copias = t - fin, (t + fin) / 2, fps * (t - fin), int(r["copias"])
    fin = t
    # Se descartan los segundos partidos entre dos turnos.
    if t > a.desde and (copias == 0 or copias >= 0.98 * n):
        tramos.setdefault(int(medio // a.turno), []).append(dict(fps=fps, ms=1000 / fps, n=n, dur=dur, copia=copias > 0))
tramos = sorted(tramos.items())
con, sin = [x for k, x in tramos if k % 2 == 0], [x for k, x in tramos if k % 2]


def fps(bloques):
    s = [r for b in bloques for r in b]
    return sum(r["n"] for r in s) / sum(r["dur"] for r in s)


real = fps(con) / fps(sin) - 1
mezcla, extremos = con + sin, 0
for _ in range(5000):
    random.shuffle(mezcla)
    extremos += abs(fps(mezcla[:len(con)]) / fps(mezcla[len(con):]) - 1) >= abs(real)
print(f"media bruta: {fps(con):.1f} FPS con copia, {fps(sin):.1f} sin ella ({real:+.1%}); al azar sale igual o mayor el {extremos / 5000:.0%}")

for nombre, dentro in (("lento, menos de 62 FPS", lambda f: f < 62), ("rapido, mas de 115 FPS", lambda f: f > 115)):
    def ms(bloques):
        v = [r["ms"] for b in bloques for r in b if dentro(r["fps"])]
        return st.mean(v) if v else None
    if not ms(con) or not ms(sin):
        continue
    v = []
    for _ in range(4000):
        x, y = ms(random.choices(con, k=len(con))), ms(random.choices(sin, k=len(sin)))
        if x and y:
            v.append(x / y - 1)
    v.sort()
    print(f"estado {nombre}: {ms(con):.2f} ms con copia, {ms(sin):.2f} sin ella ({ms(con) / ms(sin) - 1:+.1%}; "
          f"IC 95 % de {v[len(v) // 40]:+.1%} a {v[-len(v) // 40]:+.1%})")

d = []
for (k, antes), (j, despues) in zip(tramos, tramos[1:]):
    x, y = [r["ms"] for r in antes[-3:]], [r["ms"] for r in despues[:3]]
    # Solo cambios de turno en los que la escena no cambio a la vez.
    if j == k + 1 and len(x) == len(y) == 3 and max(x + y) / min(x + y) < 1.2:
        d.append(math.log(st.mean(y) / st.mean(x)) * (1 if j % 2 == 0 else -1))
if len(d) > 2:
    error = 2.2 * st.stdev(d) / math.sqrt(len(d))
    print(f"alrededor de {len(d)} cambios de turno: {st.mean(d):+.1%} de tiempo con copia (+-{error:.1%})")
