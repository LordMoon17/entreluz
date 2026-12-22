# Hoja de ruta

Cada fase termina con una medida, no con una fecha.

## Fase 1: interpolador medible (hecha)

- [x] Flujo óptico y síntesis en compute
- [x] Escenas con fotograma intermedio real, PSNR y SSIM
- [x] Detección de cortes de escena
- [x] AMD FSR 3.1.4 con vectores y profundidad estimados, comparado con el algoritmo propio
- [x] Compilación para Windows x64, ARM64 y ARM64EC

## Fase 2: medir en Windows, sin juego

- [x] Ejecutar `fgtool` ARM64 con la GPU de Apple en Windows
- [x] Comparar calidad y coste con macOS
- [x] Ejecutar la versión x64
- [ ] Conservar cables e interfaz pequeña con FSR 3
- [ ] No confundir destellos con cortes de escena: usar la medida de corte del motor propio
- [ ] Abaratar FSR 3: 16 bits, reutilizar memoria y menos esperas entre pasadas
- [ ] Probar con vídeo real de licencia libre

## Fase 3: capa de Vulkan

- [x] Capa de paso, sin interpolar, con registro y apagado ante errores
- [x] Primera partida en un juego, sin cierres ni reinicios de GPU
- [ ] Comparar con una partida sin la capa
- [ ] Turnos de 2 segundos en vez de 10, para medir con menos ruido
- [ ] Hilo de presentación con ritmo regular
- [ ] Interpolación ×2 con desactivación automática
- [ ] Primera prueba en un juego

## Fase 4: uso diario

- [ ] Límite de FPS adaptado a la pantalla
- [ ] Tecla para activar y comparar
- [ ] Interfaz animada, transparencias y HDR
- [ ] Lista de juegos probados con sus medidas
