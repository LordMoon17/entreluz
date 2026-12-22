# Capa de paso

Primera etapa de la capa para juegos. Se carga dentro del juego, mide el ritmo y puede copiar cada fotograma. **Todavía no genera ninguno**, así que no puede mejorar los FPS. Sirve para comprobar que estar ahí no quita rendimiento ni estabilidad.

## Estado

| Comprobación | Resultado |
|---|---|
| Fallos provocados con un controlador simulado (macOS y Windows x64 y ARM64EC) | 24 de 24 bien |
| Vulkan real en macOS, con validación de Khronos | Sin errores; la copia contiene la imagen dibujada |
| Cargador de Vulkan de Windows, programa x64 y capa ARM64EC, en máquina virtual **sin GPU** | Carga, mide y se cierra bien |
| Windows con la GPU de Apple, sin juego | Todo bien |
| PEAK, una partida de casi 7 minutos | 17 572 copias, ninguna omitida, sin cierres ni reinicios de GPU |
| PEAK con la capa frente a sin ella | **Sin medir** |

Coste y dudas pendientes en [resultados](resultados.md).

## Modos

| Modo | Qué hace |
|---|---|
| `no` | El programa se abre sin la capa |
| `paso` | Mide. No cambia ninguna llamada |
| `copia` | Copia cada fotograma antes de presentarlo |
| `alterna` | 10 segundos copiando y 10 sin copiar, para comparar en la misma partida |

`entreluz.exe` lee el modo de `modo.txt` y abre el programa que recibe con la capa activada solo para él:

```text
"D:\Entreluz-capa\entreluz.exe" %command% -force-vulkan
```

No escribe en el registro ni toca el controlador o el juego. Para quitarla basta con recuperar la línea de Steam anterior y borrar la carpeta. `Entreluz.cmd` es un menú con todo esto.

## Qué hace si algo falla

- Si el controlador no permite copiar, falta memoria o falla un envío, **se presenta lo que pidió el juego** y la copia se apaga.
- Si la GPU va retrasada, espera 5 ms como mucho y se salta esa copia.
- No crea hilos ni retiene imágenes del juego.
- Si el programa se abre **como administrador**, el cargador de Vulkan ignora la capa.

Evítala en juegos con sistema antitrampas: pueden no aceptar capas.

## Si dice que la capa no se cargó

El código `0x4d` con `CAPA NO CARGADA` significa que el programa de prueba no encontró una GPU con Vulkan. Suele pasar si se abre antes de activar la GPU y reiniciar. No indica un fallo de la capa.

## Registro

Cada partida crea un archivo en `registros`, con una línea por segundo:

| Columna | Significado |
|---|---|
| `fps`, `p50_ms`, `p95_ms`, `peor_ms` | Ritmo e intervalos entre fotogramas |
| `capa_ms`, `capa_max` | Tiempo de procesador que añade la capa |
| `adquirir_ms`, `presentar_ms` y sus máximos | Espera del juego al pedir y al presentar una imagen |
| `copias`, `omitidas` | Fotogramas copiados y saltados |
| `copia_gpu_ms` | Tiempo de GPU de la copia, medido en uno de cada 30 |
| `color` | Color medio del centro de la copia; demuestra que no está vacía |

Al cerrarse cada cadena de imágenes añade un resumen con copia y sin copia. **Ese resumen mezcla menús, cargas y mapa: no sirve para comparar.** Usa `herramientas/analizar-capa.py`, que compara dentro de la misma escena.

`partidas.tsv` guarda una línea por partida, con el código de salida. No se guardan imágenes ni datos personales.
