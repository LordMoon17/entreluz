# Entreluz

**Generación de fotogramas experimental y abierta para Windows 11 ARM64 en Mac con GPU de Apple.**

*Entreluz* es la luz que hay entre dos fotogramas. Crea uno nuevo entre cada dos que dibuja el juego, para que el movimiento se vea más fluido. Funciona solo con las imágenes finales, así que está pensado para juegos que no tienen esta función.

La interpolación se basa en **AMD FSR 3.1.4**, de código abierto. Entreluz estima los datos que normalmente le daría el juego: el movimiento y la profundidad.

> [!WARNING]
> **Experimental: probado en un solo juego.** Hoy existe el interpolador, medido fuera de línea en macOS y en Windows con la GPU de Apple. La capa que lo conecta con los juegos ya ha generado fotogramas en una partida de PEAK de 15 minutos, sin cierres. **La calidad de imagen dentro del juego está sin comprobar.**

![Motor propio, FSR 3 y fotograma real](docs/imagenes/comparacion-motores.jpg)
*Giro de cámara, reja y cables. Izquierda: primer algoritmo propio. Centro: FSR 3 con datos estimados. Derecha: el fotograma real.*

## Resultados medidos

Escenas sintéticas a 1920×1080, comparadas con el fotograma intermedio **real**. Más dB es mejor.

| Escena | FSR 3 estimado | Algoritmo propio | Mezcla simple |
|---|---:|---:|---:|
| Primera persona, giro rápido | **40,2 dB** | 33,6 dB | 23,6 dB |
| Primera persona, avanzando | 41,3 dB | **42,1 dB** | 31,6 dB |
| Reja repetitiva | **34,3 dB** | 18,1 dB | 19,0 dB |
| Objetos que se tapan | 42,3 dB | **44,4 dB** | 32,8 dB |
| Interfaz fija sobre fondo móvil | 43,1 dB | **45,7 dB** | 27,7 dB |
| Cables finos | 30,8 dB | **34,3 dB** | 26,1 dB |

- **Coste a 1080p en Windows:** 5,1 ms de GPU por fotograma generado con FSR 3 y 3,3 ms con el algoritmo propio (mediana en un M3 Pro, sin juego). En macOS son 4,3 y 2,8 ms.
- **Misma calidad en los dos sistemas:** la diferencia no pasa de 0,02 dB.
- **Por qué FSR 3 es la base:** aguanta mucho mejor los giros de cámara y los patrones repetidos, donde el algoritmo propio rompe la imagen.
- **Qué falla todavía:** los cables finos salen a trozos, puede perder detalles muy pequeños de la interfaz y un destello interrumpe la interpolación unos fotogramas.

Tabla completa, método y límites en [docs/resultados.md](docs/resultados.md).

## Qué está comprobado

| | Estado |
|---|---|
| FSR 3 y algoritmo propio en macOS sobre GPU de Apple | Medidos, con pruebas automáticas |
| `fgtool.exe` para Windows x64, ARM64 y ARM64EC | Arranca en una máquina virtual con Windows 11 ARM64, sin GPU |
| Los dos en Windows 11 ARM64 con la GPU de Apple (M3 Pro) | Medidos sin juego: 13 de 13 pasos bien |
| Versión x64 en Windows con la GPU | Medida sin juego: 13 de 13 pasos bien |
| [Capa](docs/capa.md) midiendo y copiando, sin generar | Una partida de PEAK en Windows sin cierres. [Coste pequeño, sin confirmar](docs/resultados.md) |
| Capa generando, en macOS con un programa de prueba | 59,5 FPS dibujados y 118,9 mostrados |
| Capa generando, en PEAK con Windows | De 54,3 a 53,8 FPS dibujados y 107,4 imágenes entregadas por segundo. [Detalles](docs/resultados.md) |
| Calidad de imagen dentro de un juego | **Sin comprobar** |

## Probarlo

Hacen falta CMake, Ninja, un compilador de C++20, `glslangValidator` y las cabeceras de Vulkan.

```bash
cmake -B build -G Ninja
```
```bash
ninja -C build
```
```bash
ctest --test-dir build --output-on-failure
```

Para interpolar tus propias imágenes en formato PPM:

```bash
./build/fgtool interpolar antes.ppm despues.ppm intermedio.ppm --motor fsr3
```

Más órdenes y compilación para Windows en [docs/compilar.md](docs/compilar.md).

## Documentación

| Documento | Contenido |
|---|---|
| [Diseño](docs/diseno.md) | Arquitectura, coste, latencia, riesgos y lo que no se promete |
| [Capa para juegos](docs/capa.md) | Modos, cuándo ayuda, retraso, registro y qué ocurre si algo falla |
| [Resultados](docs/resultados.md) | Medidas completas y cómo repetirlas |
| [Plan de prueba en Windows](docs/prueba-windows.md) | Pasos y criterios para seguir o parar |
| [Hoja de ruta](docs/hoja-de-ruta.md) | Las cuatro fases del proyecto |
| [Juegos que ya traen FSR 3](docs/juegos-con-fsr3.md) | Qué necesitan y qué falta por comprobar |
| [Referencias y licencias](docs/referencias.md) | Qué se ha consultado y qué se puede reutilizar |
| [Cambios](CHANGELOG.md) | Historial de versiones |

## Sobre el proyecto

El código propio tiene licencia [MIT](LICENSE). La carpeta [`terceros/fidelityfx`](terceros/fidelityfx) contiene shaders de AMD FidelityFX SDK 1.1.4 sin modificar, © Advanced Micro Devices, Inc., con su propia [licencia MIT](terceros/fidelityfx/LICENSE.txt). No contiene código, shaders ni modelos de Apple o Lossless Scaling. No está afiliado a Apple, AMD, Microsoft ni Aurora Silicon, y sus marcas pertenecen a sus dueños.

**English:** experimental, open-source frame generation for Windows 11 on ARM running on Apple GPUs. Tested in a single game, image quality in game not verified yet: AMD FSR 3.1.4 frame interpolation (unmodified MIT shaders) runs offline in Vulkan with motion vectors and depth estimated from the final images, and is measured against ground truth on macOS and on Windows 11 ARM64 with an M3 Pro GPU; the in-game Vulkan layer went from 54 rendered FPS to 107 delivered images per second in a 15-minute session. Documentation is in Spanish.
