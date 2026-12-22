# Juegos que ya traen FSR 3

**Nada de esto está probado.** Es lo que se deduce del código de AMD FidelityFX 1.1.4 y del código del controlador.

Si un juego ya ofrece la generación de fotogramas de FSR 3, **es mejor usar la suya que Entreluz**: recibe del juego los vectores, la profundidad y la interfaz de verdad.

## Qué necesita

| Requisito | Situación |
|---|---|
| Direct3D 12 o Vulkan | El SDK 1.1.4 solo trae esas dos versiones. Un juego de Direct3D 11 no puede usarla |
| Que el controlador instalado incluya Direct3D 12 | **Por comprobar en cada equipo.** Es lo primero que hay que mirar, porque la mayoría de los juegos usan esa versión |
| Subgrupos de 32 o 64 | El controlador de Vulkan declara 32 en su código |
| Operaciones atómicas sobre imágenes de 32 bits | Funcionan en la misma GPU con macOS. En Windows, sin probar |
| Presentación con ritmo regular | FSR 3 usa su propia cadena de imágenes y un hilo aparte. **Es el punto con más riesgo** |
| Pantalla por encima de 60 Hz | Con 60 Hz no se ven más de 60 FPS |

Las pasadas de cálculo son las mismas que mide `fgtool --motor fsr3`. Si la [prueba A](prueba-windows.md) sale bien en Windows, esa parte queda comprobada en Vulkan. No dice nada de Direct3D 12 ni de la presentación.

## Cómo probarlo

1. Elige un juego sin antitrampas que tenga la opción de generación de fotogramas de FSR 3.
2. Juega 5 minutos sin ella y 5 con ella, en la misma zona.
3. Anota FPS renderizados, FPS mostrados y reinicios de la GPU.
4. Si la opción no aparece, anota qué versión de Direct3D usa el juego.

Un fallo aquí sería del controlador o del juego. Entreluz no interviene.
