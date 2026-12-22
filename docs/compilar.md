# Compilar y usar `fgtool`

## macOS

```bash
brew install cmake ninja glslang vulkan-headers vulkan-loader molten-vk
```

## Linux (Debian o Ubuntu)

```bash
sudo apt install cmake ninja-build g++ glslang-tools libvulkan-dev mesa-vulkan-drivers
```

## Compilar

```bash
cmake -B build -G Ninja
```
```bash
ninja -C build
```

## Para Windows, desde macOS o Linux

Con [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) en el `PATH`. `DESTINO` admite `x86_64`, `aarch64` y `arm64ec`. `VULKAN_CABECERAS` es la carpeta que contiene `vulkan/vulkan.h`.

```bash
cmake -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=windows.cmake -DDESTINO=aarch64 -DVULKAN_CABECERAS=/ruta/include
```
```bash
ninja -C build-win
```

El resultado es un único `fgtool.exe` que no se instala.

`capa`, `prueba_capa` y `entreluz` son la [capa de paso](capa.md), su prueba y el programa que la activa. Para un juego x64 en Windows ARM64, compila la capa con `DESTINO=arm64ec` y los dos programas con `x86_64`.

## Órdenes

| Orden | Qué hace |
|---|---|
| `fgtool ORDEN --motor fsr3` | Usa FSR 3 en vez del algoritmo propio. Sin argumentos, `fgtool` muestra las variantes |
| `fgtool calidad` | PSNR y SSIM de cada escena frente al fotograma real |
| `fgtool tiempos` | Coste de GPU por fotograma generado, en JSON |
| `fgtool probar` | Pruebas automáticas; devuelve 77 si no hay Vulkan |
| `fgtool probar-metricas` | Pruebas que no necesitan GPU |
| `fgtool interpolar A.ppm B.ppm SALIDA.ppm [REAL.ppm]` | Interpola tus imágenes |
| `fgtool dibujar ESCENA T SALIDA.ppm` | Guarda una escena en el instante `T` |

Con ffmpeg se extraen fotogramas de un vídeo en el formato necesario:

```bash
ffmpeg -i video.mp4 -frames:v 3 f%d.ppm
```

## Validación de Vulkan

```bash
./build/fgtool probar --validacion
```
```bash
./build/fgtool probar --motor fsr3 --validacion
```

Necesita la capa de validación de Khronos. En macOS con Homebrew puede hacer falta `DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib`.

## Pruebas automáticas

Las pruebas `capa-*` cargan la capa con un controlador simulado que falla a petición y con el Vulkan del equipo, sin ventana.

`ctest` prueba los dos motores. La prueba de FSR 3 **se omite** si la GPU no admite subgrupos de 32 o 64, como ocurre en la integración continua de GitHub, que usa Vulkan por CPU. Hay que ejecutarla en un equipo con GPU antes de publicar cambios.
