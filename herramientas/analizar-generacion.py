#!/usr/bin/env python3
"""Compara los tramos con y sin generacion de una partida en modo "prueba" o "auto".

Uso: analizar-generacion.py registro.tsv [--desde SEGUNDO]

Separa FPS dibujados (los que hace el juego) de mostrados (con los generados). Usa
medianas: guardar las capturas de prueba detiene el juego un instante.
"Mostrados" son imagenes entregadas a la pantalla. El retraso es calculado, no medido.
"""
import argparse, statistics as st

a = argparse.ArgumentParser()
a.add_argument("archivo")
a.add_argument("--desde", type=float, default=0, help="ignora lo anterior (menus, carga)")
a = a.parse_args()

# Un juego puede crear varias cadenas de imagenes; se usa la que mas duro.
cadenas, columnas = [], None
for l in open(a.archivo, encoding="utf-8", errors="replace"):
    v = l.rstrip("\n").split("\t" if "\t" in l else ",")
    if v[0] == "segundo":
        columnas = v
        cadenas.append([])
    elif columnas and len(v) == len(columnas) and v[0][:1].isdigit():
        cadenas[-1].append({c: x for c, x in zip(columnas, v)})
filas = max(cadenas, key=len, default=[])
if not filas or "generados" not in filas[0]:
    raise SystemExit("este registro no tiene datos de generacion")

con, sin, fin = [], [], 0.0
for r in filas:
    r = {c: float(x) for c, x in r.items() if c != "color"}
    n, fin = r["fps"] * (r["segundo"] - fin), r["segundo"]
    if fin <= a.desde:
        continue
    # Se descartan los segundos partidos entre dos turnos.
    if r["generados"] == 0:
        sin.append(r)
    elif r["generados"] >= 0.95 * n:
        con.append(r)

print(f"{'':12}{'segundos':>9}{'dibujados':>11}{'mostrados':>11}{'p95 ms':>8}{'GPU ms':>8}{'retraso ms':>12}{'freno ms':>10}")
for nombre, x in (("generando", con), ("sin generar", sin)):
    if x:
        m = lambda c: st.median(r[c] for r in x)
        print(f"{nombre:12}{len(x):9}{m('fps'):11.1f}{m('mostrados'):11.1f}{m('p95_ms'):8.1f}{m('generar_gpu_ms'):8.2f}{m('retraso_calculado_ms'):12.1f}{m('freno_ms'):10.1f}")
gen, cortes = sum(r["generados"] for r in con), sum(r["cortes"] for r in con)
print(f"generados {gen:.0f}; cortes de escena {cortes:.0f}; repetidos en vez de interpolados "
      + (f"{sum(r['repetidos'] for r in con):.0f}" if con and "repetidos" in con[0] else "sin contar en esta version"))
# Cuanto pierde el juego al generar solo se ve cuando el freno no lo limita.
x = [r["fps"] for r in con if r["freno_ms"] < 0.5]
y = [r["fps"] for r in sin if r["fps"] < 62]
if x and y:
    print(f"juego lento, menos de 62 FPS sin generar: {st.median(y):.1f} dibujados sin generar, {st.median(x):.1f} generando ({st.median(x) / st.median(y) - 1:+.1%})")
