# Referencias y licencias

Consultado el 21 de diciembre de 2026. No es asesoramiento legal.

| Proyecto | Licencia comprobada | Uso aquí |
|---|---|---|
| Apple MetalFX | Cerrado | Solo documentación pública: qué entradas pide y qué recomienda. Ni SDK ni binarios |
| AMD FidelityFX SDK 1.1.4 (FSR 3.1) | MIT, con código de los shaders | Documentación. **No se ha copiado código**; se podría, conservando el aviso de AMD |
| AMD FSR SDK 2.x | Mixta: muestras MIT y otras partes solo redistribuibles en binario | No se usa |
| `lsfg-vk` | CC BY-NC-ND 4.0 (la v1 fue MIT y luego GPLv3) | Ninguno. No permite obras derivadas y necesita archivos de Lossless Scaling |
| Mesa | Mayormente MIT | Lectura del código para saber qué ofrece el controlador |

## Lo aprendido de cada uno

- **MetalFX:** pide color anterior y actual, profundidad, movimiento y datos de cámara. La interfaz se puede entregar de tres formas. Recomienda 30 FPS o más antes de interpolar y vigilar la regularidad de los intervalos.
- **FSR 3:** combina los vectores del juego con flujo óptico por bloques de 8×8 en 7 niveles, y detecta cortes de escena comparando histogramas.
- **`lsfg-vk`:** demuestra que una capa de Vulkan puede añadir fotogramas a juegos sin integración.

El flujo por bloques, las pirámides y la mediana vectorial son técnicas conocidas de compensación de movimiento. Su implementación en este repositorio es propia.

## Enlaces

- [MTLFXFrameInterpolatorBase](https://developer.apple.com/documentation/metalfx/mtlfxframeinterpolatorbase) y [WWDC25, sesión 211](https://developer.apple.com/videos/play/wwdc2025/211/)
- [FSR 3: interpolación](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/super-resolution-interpolation/) y [flujo óptico](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/optical-flow/)
- [Licencia de FidelityFX 1.1.4](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/LICENSE.txt) y [de la rama actual](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/main/docs/license.md)
- [lsfg-vk](https://lsfg-vk.dev) y [su cambio de licencia](https://lsfg-vk.dev/blog/important-changes-to-lsfg-vk/)
- [Capas en el cargador de Vulkan](https://github.com/KhronosGroup/Vulkan-Loader/blob/main/docs/LoaderLayerInterface.md)
- [ARM64EC](https://learn.microsoft.com/windows/arm/arm64ec)
