# Resultados

Medidos el 21 de diciembre de 2026 en un M3 Pro con **macOS y MoltenVK 1.4.2**. **No son resultados de Windows ni de un juego.**

## Calidad

1920×1080, media de tres pares por escena. PSNR y peor bloque en dB; en todas las columnas, más es mejor. "Peor bloque" es la zona de 64×64 con más error: muestra los fallos locales que la media esconde.

| Escena | PSNR | Mezcla | Repetir | SSIM | Mezcla | Peor bloque | Mezcla |
|---|---:|---:|---:|---:|---:|---:|---:|
| quieta | idéntica | idéntica | idéntica | 1,0000 | 1,0000 | idéntica | idéntica |
| paneo-lento | 55,1 | 44,0 | 36,6 | 0,9989 | 0,9861 | 52,8 | 40,1 |
| paneo-rapido | 39,3 | 22,6 | 20,6 | 0,9920 | 0,7974 | 24,8 | 17,2 |
| zoom | 47,8 | 30,9 | 27,3 | 0,9978 | 0,9044 | 33,2 | 23,6 |
| giro | 48,0 | 28,8 | 25,6 | 0,9978 | 0,8607 | 32,5 | 21,6 |
| capas | 44,4 | 32,8 | 29,2 | 0,9953 | 0,9257 | 28,5 | 21,4 |
| interfaz | 45,7 | 27,7 | 24,7 | 0,9971 | 0,8407 | 27,7 | 22,1 |
| interfaz-translucida | 45,2 | 27,7 | 24,7 | 0,9967 | 0,8398 | 27,7 | 22,1 |
| reja | 18,1 | 19,0 | 16,5 | 0,7213 | 0,5329 | 13,4 | 14,9 |
| cables | 34,3 | 26,1 | 24,4 | 0,9872 | 0,9191 | 20,1 | 14,8 |
| particulas | 36,6 | 31,7 | 27,3 | 0,9874 | 0,9134 | 19,8 | 19,7 |
| destello | 40,8 | 32,4 | 27,2 | 0,9815 | 0,9217 | 32,0 | 23,8 |
| camara-3d | 42,1 | 31,6 | 28,1 | 0,9916 | 0,9263 | 26,0 | 17,1 |
| camara-3d-giro | 33,6 | 23,6 | 20,7 | 0,9688 | 0,8386 | 16,9 | 11,6 |

Intercuadro supera a la mezcla simple en todas las escenas con movimiento **menos en la reja**, donde pierde en PSNR y en el peor bloque.

Los datos completos están en [calidad-1080p.csv](../resultados/calidad-1080p.csv).

### Fallos que se ven

![Cables](imagenes/cables.jpg)
*Mezcla, Intercuadro y real. El cable de 3 píxeles sale mordido.*

![Partículas](imagenes/particulas.jpg)
*Las chispas que se cruzan con otra se deforman.*

**Por qué falla la reja.** La búsqueda parte del fotograma intermedio. Para un píxel donde debería haber un barrote, puede encontrar un vector que lo esquiva en los dos fotogramas reales y que encaja perfectamente. El barrote desaparece. La solución prevista es buscar también desde los fotogramas reales, donde el barrote sí existe.

## Cortes de escena

La medida vale entre 0,00 y 0,38 en las escenas continuas, y 0,79 y 1,10 en los dos cortes. El umbral es 0,5. Son pocas escenas: hará falta comprobarlo con contenido real.

## Coste de GPU

Escena `camara-3d-giro`, de las más exigentes. 200 fotogramas tras 20 de calentamiento.

| Resolución | Ritmo | Mediana | Percentil 95 | Máximo | Memoria |
|---|---|---:|---:|---:|---:|
| 1280×720 | seguido | 1,44 ms | 1,53 ms | 1,70 ms | 13 MiB |
| 1920×1080 | seguido | 2,79 ms | 2,98 ms | 3,16 ms | 28 MiB |
| 2560×1440 | seguido | 4,64 ms | 4,95 ms | 5,04 ms | 50 MiB |
| 1920×1080 | 60 por segundo | 5,45 ms | 10,34 ms | 11,81 ms | 28 MiB |
| 1920×1080 | 40 por segundo | 5,66 ms | 9,33 ms | 10,15 ms | 28 MiB |

- **Seguido** es la GPU trabajando sin pausa. Con pausas, el mismo trabajo tarda cerca del doble, probablemente porque la GPU baja de frecuencia al estar casi libre. Con un juego la GPU está ocupada, pero falta medirlo.
- Es el coste de la GPU sola. Compartida con un juego puede ser mayor.
- Medir con imágenes vacías daba 2,2 ms: un valor irreal, porque los shaders se saltan los vectores repetidos. Por eso `fgtool tiempos` carga siempre una escena.

## Límites de estas pruebas

- Las escenas son sintéticas: sin desenfoque de movimiento, ruido, compresión ni antialiasing temporal.
- El movimiento es uniforme entre los dos fotogramas, el caso más favorable.
- PSNR y SSIM no miden el parpadeo ni la fluidez, que solo se aprecian en movimiento.
- Las escenas también sirvieron para ajustar el algoritmo, así que no son una evaluación independiente.

## Repetir las medidas

```bash
./build/fgtool calidad --csv calidad.csv
```
```bash
./build/fgtool tiempos --vueltas 200
```

Añade `--guardar CARPETA` para obtener las imágenes. El PSNR se contrastó con el filtro `psnr` de ffmpeg y coincide (41,30 dB en `camara-3d`). El SSIM usa ventana gaussiana y difiere un poco del de ffmpeg (0,9901 frente a 0,9886).
