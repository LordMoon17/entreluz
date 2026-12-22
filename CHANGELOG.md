# Cambios

Formato basado en [Keep a Changelog](https://keepachangelog.com/es-ES/1.1.0/).

## [Sin publicar]

### Corregido
- Al reanudar la generación tras una pausa, FSR 3 repetía tres fotogramas reales.
- Las capturas de prueba caían siempre en ese momento y no representaban la partida.

### Añadido
- Primera partida de PEAK generando y su comparación sin la capa.
- El registro cuenta los fotogramas repetidos.
- La capa genera fotogramas, con ritmo adaptado a la pantalla, modo automático, modo de prueba por turnos y medidas de FPS dibujados, mostrados y retraso calculado.
- Primera partida de PEAK con la capa de paso y prueba A en x64, con sus datos y un script para analizarlos.
- Capa de paso de Vulkan: mide y copia los fotogramas de un juego sin interpolar, con activador para Windows, registro y apagado ante cualquier error.
- Resultados en Windows 11 ARM64 con la GPU de un M3 Pro: misma calidad que en macOS y entre un 17 y un 19 % más de tiempo a 1080p.
- AMD FSR 3.1.4 como base: shaders originales, con el movimiento y la profundidad estimados a partir de la imagen.
- `fgtool --motor` para comparar FSR 3, sus variantes y el algoritmo propio.
- Interpolador en compute con flujo simétrico, corrección de brillo y detección de cortes.
- `fgtool`: calidad, tiempos, pruebas e interpolación de imágenes propias.
- Dieciséis escenas sintéticas con fotograma intermedio real.
- Compilación cruzada para Windows x64, ARM64 y ARM64EC.
- Diseño, resultados, plan de prueba y referencias.

### Problemas conocidos
- FSR 3: cables finos a trozos, detalles muy pequeños de la interfaz y destellos tomados por cortes.
- Motor propio: los patrones finos y repetidos, como una reja, pueden desaparecer.
- La capa solo se ha probado en un juego, y la calidad de imagen en él está sin comprobar.
- En giros rápidos se rompen los textos fijos y los bordes.
