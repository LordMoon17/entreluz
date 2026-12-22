# Entreluz

**Generación de fotogramas experimental y abierta para Windows 11 ARM64 en Mac con GPU de Apple.**

*Entreluz* es la luz que hay entre dos fotogramas. Crea uno nuevo entre cada dos que dibuja el juego, para que el movimiento se vea más fluido. Funciona solo con las imágenes finales, así que está pensado para juegos que no tienen esta función.

> [!WARNING]
> **Fase 1 de 4: todavía no se puede usar en un juego.** Hoy existe el interpolador, medido fuera de línea en macOS. La capa que lo conecta con los juegos de Windows está diseñada, pero no programada.

![Mezcla simple, Entreluz y fotograma real](docs/imagenes/camara-3d-giro.jpg)
*Giro rápido de cámara. Izquierda: mezclar los dos fotogramas. Centro: Entreluz. Derecha: el fotograma real.*

## Resultados medidos

Escenas sintéticas a 1920×1080, comparadas con el fotograma intermedio **real**. Más dB es mejor.

| Escena | Entreluz | Mezcla simple | Repetir fotograma |
|---|---:|---:|---:|
| Primera persona, avanzando | **42,1 dB** | 31,6 dB | 28,1 dB |
| Primera persona, giro rápido | **33,6 dB** | 23,6 dB | 20,8 dB |
| Objetos que se tapan | **44,4 dB** | 32,8 dB | 29,2 dB |
| Interfaz fija sobre fondo móvil | **45,7 dB** | 27,7 dB | 24,7 dB |
| Cables finos | **34,3 dB** | 26,1 dB | 24,4 dB |
| Reja repetitiva | 18,1 dB | **19,0 dB** | 16,5 dB |

- **Coste:** 2,8 ms de GPU por fotograma generado a 1080p (mediana en un M3 Pro **con macOS y MoltenVK**).
- **Pierde en la reja:** los barrotes finos y repetidos desaparecen. Es el fallo más importante por resolver.

Tabla completa, método y límites en [docs/resultados.md](docs/resultados.md).

## Qué está comprobado

| | Estado |
|---|---|
| Interpolador en macOS sobre GPU de Apple | Medido, con pruebas automáticas |
| `fgtool.exe` para Windows x64, ARM64 y ARM64EC | Arranca en una máquina virtual con Windows 11 ARM64, sin GPU |
| Interpolador en Windows con la GPU de Apple | **Sin probar** |
| Capa de Vulkan para juegos | **Sin programar** |
| Mejora en un juego real | **Sin medir** |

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
./build/fgtool interpolar antes.ppm despues.ppm intermedio.ppm
```

Más órdenes y compilación para Windows en [docs/compilar.md](docs/compilar.md).

## Documentación

| Documento | Contenido |
|---|---|
| [Diseño](docs/diseno.md) | Arquitectura, coste, latencia, riesgos y lo que no se promete |
| [Resultados](docs/resultados.md) | Medidas completas y cómo repetirlas |
| [Plan de prueba en Windows](docs/prueba-windows.md) | Pasos y criterios para seguir o parar |
| [Hoja de ruta](docs/hoja-de-ruta.md) | Las cuatro fases del proyecto |
| [Referencias y licencias](docs/referencias.md) | Qué se ha consultado y qué se puede reutilizar |
| [Cambios](CHANGELOG.md) | Historial de versiones |

## Sobre el proyecto

Es una implementación propia con licencia [MIT](LICENSE). No contiene código, shaders ni modelos de Apple, AMD o Lossless Scaling. No está afiliado a Apple, AMD, Microsoft ni Aurora Silicon, y sus marcas pertenecen a sus dueños.

**English:** experimental, open-source frame generation for Windows 11 on ARM running on Apple GPUs. Stage 1 only: the Vulkan compute interpolator works offline and is measured against ground truth; the in-game Vulkan layer is designed but not written yet. Documentation is in Spanish.
