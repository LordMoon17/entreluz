# Hoja de ruta

Cada fase termina con una medida, no con una fecha.

## Fase 1: interpolador medible (hecha)

- [x] Flujo óptico y síntesis en compute
- [x] Escenas con fotograma intermedio real, PSNR y SSIM
- [x] Detección de cortes de escena
- [x] Compilación para Windows x64, ARM64 y ARM64EC

## Fase 2: medir en Windows, sin juego

- [ ] Ejecutar `fgtool` con la GPU de Apple en Windows
- [ ] Comparar calidad y coste con macOS
- [ ] Conservar objetos finos: buscar también desde cada fotograma real y dar prioridad a lo que ambos ven
- [ ] Probar con vídeo real de licencia libre

## Fase 3: capa de Vulkan

- [ ] Capa de paso, sin interpolar, que no cambie FPS ni estabilidad
- [ ] Hilo de presentación con ritmo regular
- [ ] Interpolación ×2 con desactivación automática
- [ ] Primera prueba en un juego

## Fase 4: uso diario

- [ ] Límite de FPS adaptado a la pantalla
- [ ] Tecla para activar y comparar
- [ ] Interfaz animada, transparencias y HDR
- [ ] Lista de juegos probados con sus medidas
