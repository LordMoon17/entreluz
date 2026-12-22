# Capa para juegos

Se carga dentro de un juego de Vulkan y crea un fotograma entre cada dos. También puede limitarse a medir o copiar. **Está apagada de serie y es experimental.**

## Estado

| Comprobación de la generación | Resultado |
|---|---|
| Fallos provocados con un controlador simulado (macOS y Windows x64 y ARM64EC) | 72 de 72 comprobaciones bien |
| macOS con la GPU de Apple, programa de prueba | 59,5 FPS dibujados y 118,9 mostrados. Los intermedios quedan a medio camino |
| macOS con validación de Khronos, incluida la sincronización | Sin errores. Un error puesto a propósito sí se detecta |
| Windows en máquina virtual **sin GPU**, con programa x64 y capa ARM64EC | Funcionan el menú, la carga, el freno y los turnos. No dibuja, así que no dice nada de la imagen |
| Windows con la GPU de Apple, programa de prueba | 59,5 FPS dibujados y 119,0 mostrados. Los intermedios quedan a medio camino |
| PEAK en Windows, 15 minutos | De 54,3 a 53,8 FPS dibujados y 107,4 imágenes entregadas por segundo, sin cierres |
| Calidad en un juego | **Sin comprobar** |

La versión anterior, que solo copiaba, pasó una partida de PEAK de casi 7 minutos sin cierres ([resultados](resultados.md)).

## Modos

| Modo | Qué hace |
|---|---|
| `no` | El programa se abre sin la capa. Es el valor de serie |
| `auto` | Genera solo cuando el juego va lento y compensa |
| `prueba` | 10 segundos generando y 10 sin generar. Un cuadro verde arriba a la izquierda marca los fotogramas generados. Guarda hasta 18 imágenes para revisar la calidad |
| `genera` | Genera siempre |
| `paso` | Mide. No cambia ninguna llamada |
| `copia` y `alterna` | Copia los fotogramas sin generar, siempre o por turnos |

`entreluz.exe` lee el modo de `modo.txt` y abre el programa que recibe con la capa activada solo para él:

```text
"D:\Entreluz-capa\entreluz.exe" %command% -force-vulkan
```

No escribe en el registro ni toca el controlador o el juego. Para quitarla basta con recuperar la línea de Steam anterior y borrar la carpeta. `Entreluz.cmd` es un menú con todo esto.

## Cuándo ayuda y cuándo no

La pantalla enseña como mucho una imagen por refresco. A 120 Hz, generar obliga a dejar el juego en unos **60 FPS dibujados** para mostrar 120.

- Si el juego ya pasa de 90 FPS, generar **empeora**: se dibuja menos y se responde más tarde. `auto` no genera en ese caso.
- Si va entre 30 y 90 FPS, puede verse más fluido. Puede dibujar algo menos, porque generar también gasta GPU.
- Por debajo de 90 Hz no compensa. `auto` no genera nunca.

**Generar no hace que el juego responda antes.** Da fluidez, no rapidez.

## Ritmo y retraso

La capa muestra primero el fotograma generado y después el real, uno por refresco, con la sincronización vertical activada. Frena un poco el juego para que no se acumulen imágenes en espera.

Retener el fotograma real añade retraso. El registro lo **calcula** con un modelo de la pantalla: unos 14 ms en la prueba de macOS. No es una medida, porque Windows no dice cuándo se ve cada imagen.

## Qué hace si algo falla

- Si el controlador no permite copiar o generar, falta memoria o falla un envío, **se presenta lo que pidió el juego** y esa función se apaga.
- Si FSR 3 no puede funcionar, usa el algoritmo propio. Si tampoco, no genera.
- Si la GPU va retrasada, espera 8 ms como mucho y se salta ese fotograma generado.
- Si la imagen no es RGBA o BGRA de 8 bits, no genera.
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
| `generados` | Fotogramas creados por la capa |
| `mostrados` | FPS entregados a la pantalla: dibujados más generados |
| `generar_gpu_ms` | Tiempo de GPU de generar |
| `imagen_max` | Espera máxima por una imagen libre para el intermedio |
| `retraso_calculado_ms` | Tiempo estimado hasta que se ve el fotograma real |
| `freno_ms` | Pausa añadida para no acumular imágenes |
| `cortes` | Cambios de escena detectados |
| `repetidos` | Generados que repiten un fotograma real, por un corte reciente. Se incluyen en `mostrados` |

En este registro, `fps` son siempre los FPS **dibujados** por el juego.

Al cerrarse cada cadena de imágenes añade un resumen por modo. **Ese resumen mezcla menús, cargas y mapa: no sirve para comparar.** Usa `herramientas/analizar-generacion.py` para el modo `prueba` y `herramientas/analizar-capa.py` para `alterna`.

`partidas.tsv` guarda una línea por partida, con el código de salida. Solo el modo `prueba` guarda imágenes del juego, en una carpeta terminada en `-capturas`. Míralas antes de compartirlas.
