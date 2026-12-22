# Resultados

Medidos el 21 y 22 de diciembre de 2026 en un M3 Pro, con **macOS** (MoltenVK 1.4.2) y con **Windows 11 ARM64** (controlador Borealis, Mesa 27.0.0-devel). Solo la prueba B es de un juego.

## Prueba A: Windows con la GPU de Apple

Los 13 pasos terminaron bien, con `fgtool.exe` ARM64 y sin ningún juego abierto. Los contadores del controlador, guardados después de la prueba, marcan 0 reinicios y 0 fallos de GPU en ese arranque. **Los dos motores cumplen los criterios para seguir** del [plan de prueba](prueba-windows.md).

**Calidad:** igual que en macOS. En las 16 escenas y los dos motores, el PSNR cambia como mucho 0,02 dB.

**Coste de GPU por fotograma generado:**

| Motor | Resolución | Ritmo | Mediana | Percentil 95 | Máximo | macOS, mediana |
|---|---|---|---:|---:|---:|---:|
| FSR 3 | 1280×720 | seguido | 2,68 ms | 2,70 ms | 2,70 ms | 2,02 ms |
| FSR 3 | 1920×1080 | seguido | 5,13 ms | 5,15 ms | 5,22 ms | 4,30 ms |
| FSR 3 | 1920×1080 | 60 por segundo | 5,13 ms | 5,14 ms | 5,30 ms | 10,04 ms |
| Propio | 1280×720 | seguido | 1,74 ms | 1,75 ms | 1,75 ms | 1,47 ms |
| Propio | 1920×1080 | seguido | 3,29 ms | 3,33 ms | 3,36 ms | 2,81 ms |
| Propio | 1920×1080 | 60 por segundo | 3,30 ms | 3,34 ms | 3,37 ms | 7,93 ms |

- A 1080p, Windows tarda **un 19 % más** que macOS con FSR 3 y un 17 % más con el motor propio.
- El tiempo es muy regular y no sube al trabajar a ritmo de juego, al contrario que en macOS.
- Los 5,13 ms de FSR 3 son el **total por fotograma**. Ya incluyen los 2,68 ms del flujo óptico, que en los datos aparece como `preparar`.
- **No se ha medido** generando fotogramas con un juego usando la GPU a la vez.

### Aviso del controlador

Todas las ejecuciones que usan la GPU muestran una vez este mensaje:

```text
agxw-v6: refused kind=write-set causes=compute-no-scope cs=cdm observed=1 ranges=0
```

A pesar de la palabra *refused*, **el trabajo no se rechaza**. Según el código del controlador, un cálculo normal de un programa no declara qué memoria de pantalla escribe. El controlador avisa una vez por programa y, por seguridad, declara que podría tocarlas todas. Los resultados correctos lo confirman.

Aquí no tiene efecto, porque no hay pantalla de por medio. **En la capa podría tenerlo:** cada fotograma generado podría esperar a la presentación sin necesidad. En la prueba B no crecieron las esperas, pero esa capa solo copia; falta comprobarlo con la interpolación.

## Prueba C: generando en PEAK

Dos partidas en Windows con un M3 Pro, el 22 de diciembre de 2026, a 1080p y con la pantalla a 120 Hz: una de 11 minutos **sin la capa** y otra de 15 en modo `prueba`, 10 segundos generando y 10 sin generar. Es la primera vez que Entreluz genera dentro de un juego.

**Funciona y casi no frena el juego, pero la calidad en PEAK sigue sin comprobarse.**

| En el mapa | Sin la capa | Capa sin generar | Generando |
|---|---:|---:|---:|
| FPS **dibujados** (mediana) | 54,4 | 54,3 | 53,8 |
| Imágenes **entregadas** a la pantalla por segundo | 54,4 | 54,3 | **107,4** |
| Intervalo entre fotogramas dibujados, p95 | — | 19,7 ms | 19,9 ms |
| Retraso añadido, **calculado** | 0 | 0 | 13,6 ms |

- **Entregadas no es lo mismo que vistas.** El contador del controlador da la misma cifra que la capa, pero nadie ha medido la pantalla.
- **Coste:** 5,1 ms de GPU por fotograma generado. Dibuja un **1,3 % menos** (margen del 95 %: de 0,3 a 2,3 %), comparando 37 tramos con cada modo. En 73 cambios de turno, cada fotograma tarda 0,24 ms más (±0,22).
- **Estabilidad:** salida normal, 4 intermedios omitidos en toda la partida y ningún reinicio de GPU registrado.
- **Con el juego rápido empeora, como se esperaba:** en el menú y el aeropuerto pasó de 119 a 60 FPS dibujados para mostrar las mismas 119 imágenes.

### El estado lento no depende de la cantidad de trabajo de GPU

Añadir 5,1 ms de GPU a fotogramas de 18,3 ms solo los alarga 0,24 ms. Si PEAK estuviera limitado por la GPU, habría bajado a unos 43 FPS, que era la estimación previa. **Algo distinto fija esos 55 FPS**: el procesador, una espera o la frecuencia de la GPU. No se sabe cuál. Si se arregla, generar costará más FPS que ahora.

### Las capturas no sirvieron

Las seis capturas muestran un «generado» **idéntico** al fotograma real siguiente. No significa que toda la partida fuera así:

- Se tomaron cada 20 segundos, igual que el ciclo de turnos, y **todas cayeron justo al reanudar**. FSR 3 comparaba con una imagen de 10 segundos antes, lo tomaba por un corte y repetía el fotograma real.
- El fallo se reprodujo en macOS: 3 fotogramas repetidos en cada reanudación. En el mapa serían unos 110 de casi 20 000, un 0,6 % **[estimado]**.
- En el resto no hay ninguna señal de repetición: el motor no detectó cortes en el mapa, y en el mismo Windows el programa de prueba obtuvo intermedios correctos.

Está corregido: ya no repite al reanudar, el registro cuenta los fotogramas repetidos y las capturas se toman en marcha y más separadas. **Falta otra partida para ver la calidad real.**

### Defectos esperables

Cinco parejas de fotogramas de PEAK se interpolaron después en macOS con el mismo motor. No hay fotograma real con que compararlas, así que es una revisión a ojo, y ninguna es del mapa:

- **Movimiento normal:** sin defectos llamativos.
- **Giros rápidos:** los textos fijos se rompen, los bordes salen dentados y el lateral por el que entra imagen nueva se ensucia.

Los datos están en `resultados/windows-peak-generacion.csv` y `resultados/windows-peak-sin-capa.csv`:

```bash
python3 herramientas/analizar-generacion.py resultados/windows-peak-generacion.csv --desde 160
```

## Capa generando, en macOS

Programa de prueba con una textura que se desplaza, en un M3 Pro y simulando una pantalla de 120 Hz. **No es un juego ni Windows.** Cada prueba dura 5 segundos.

| Caso | FPS dibujados | FPS mostrados |
|---|---:|---:|
| Siempre generando | 59,5 | 118,9 |
| Automático, programa rápido | 118,9 | 118,9 (no genera) |
| Automático, programa lento | 52,9 | 105,8 |

- Generar costó entre 3,8 y 4,1 ms de GPU con FSR 3, a 540p y 720p.
- El retraso **calculado** fue de unos 14 ms. No está medido en una pantalla.
- El fotograma generado coincide con el desplazamiento a medio camino: 99 dB con FSR 3 y entre 37 y 41 dB con el motor propio. Los fotogramas vecinos dan unos 24 dB. Es un movimiento muy fácil: demuestra que la capa entrega la imagen correcta, no la calidad en un juego.

En una máquina virtual con Windows, sin GPU, el freno dejó 59,6 FPS dibujados y 119,3 mostrados.

## Prueba B: capa de paso en PEAK

Una partida de 6 minutos y 44 segundos en Windows, el 22 de diciembre de 2026, con la [capa de paso](capa.md) copiando 10 segundos sí y 10 no. **La capa no genera fotogramas.** Es la primera vez que Entreluz se ejecuta dentro de un juego.

**El criterio se cumple solo en parte:**

| Medida | Resultado | ¿Cumple? |
|---|---|---|
| Comprobación sin juego | Todo bien en los dos modos | Sí |
| Copias omitidas | 0 de 17 572 | Sí |
| Cierres y reinicios de GPU | 0 | Sí |
| FPS copiando frente a sin copiar | Entre 0 y 2,5 % menos, con un margen que pasa del 3 % | Provisional |
| FPS con la capa frente a sin ella | 54,3 frente a 54,4 en el mapa, medido después en la [prueba C](#prueba-c-generando-en-peak) | Sí |

### Cuánto cuesta copiar

- **Directamente:** 0,10 ms de GPU y 0,09 ms de procesador por fotograma. Las esperas al pedir y presentar imágenes no crecen.
- **En los FPS:** la media bruta en el mapa es de 76,7 FPS copiando y 80,6 sin copiar, un 4,9 % menos. **Esa cifra no mide la copia.** Al repartir los tramos al azar, sale una diferencia igual o mayor el 72 % de las veces.

El motivo es que PEAK salta entre dos estados, con copia y sin ella: unos **55 FPS** el 65 % del tiempo y unos **135 FPS** el 26 %. La media depende de cuál toca en cada tramo. Dentro del mismo estado:

| Comparación | Tiempo por fotograma al copiar | Margen (95 %) |
|---|---:|---:|
| Estado lento | +2,5 % (18,57 frente a 18,12 ms) | de +0,4 a +4,3 % |
| Estado rápido | 0,0 % (7,56 ms en los dos) | de −5,0 a +5,1 % |
| Justo antes y después de 18 cambios de turno | +1,6 % | ±1,6 % |

Estas comparaciones se eligieron después de ver los datos, así que orientan pero no demuestran. Se repiten con:

```bash
python3 herramientas/analizar-capa.py resultados/windows-peak-capa-alterna.csv --desde 95
```

### El estado lento importa más que la copia

El salto de unos 7,5 a 18 ms por fotograma es brusco y también apareció en una partida anterior sin la capa. **No se conoce la causa.** Mientras dure, PEAK no llega a los 60 FPS que necesita la generación para llenar 120 Hz.

## Prueba A en x64

Los 13 pasos terminaron bien. La mediana a 1080p es de **5,15 ms** con FSR 3 y **3,50 ms** con el motor propio, casi igual que en ARM64, y el PSNR cambia menos de 0,03 dB. No hubo reinicios de GPU.

El percentil 95 sí subió: de 5,15 a 7,16 ms con FSR 3 y de 3,33 a 4,78 ms con el motor propio. Esta prueba se hizo justo después de jugar. No se sabe si se debe a eso, a la frecuencia de la GPU o a otra causa; Prism traduce el código del procesador, no el de la GPU.

## Medidas en macOS

Todo lo que sigue se midió en macOS. La calidad vale también para Windows; los tiempos, no.

## Comparación: FSR 3 frente al algoritmo propio

Se comparan dos motores que reciben lo mismo: solo las dos imágenes terminadas.

- **FSR 3:** los shaders de AMD FSR 3.1.4 sin modificar. Los vectores y la profundidad, que normalmente da el juego, los estima [`movimiento.comp`](../shaders/movimiento.comp).
- **Propio:** el primer algoritmo de este proyecto.
- **FSR 3 vacío:** FSR 3 sin estimar nada, con vectores a cero y profundidad plana.

PSNR en dB a 1920×1080, media de tres pares. Más es mejor.

| Escena | FSR 3 | Propio | FSR 3 vacío | Mezcla | Peor bloque, FSR 3 | Peor bloque, propio |
|---|---:|---:|---:|---:|---:|---:|
| paneo-lento | **55,4** | 55,1 | 45,1 | 44,0 | 53,8 | 52,8 |
| paneo-rapido | **44,1** | 39,3 | 24,2 | 22,6 | 25,6 | 24,8 |
| zoom | **54,6** | 47,8 | 32,0 | 30,9 | 41,4 | 33,2 |
| giro | **51,0** | 48,0 | 30,0 | 28,8 | 32,7 | 32,5 |
| capas | 42,3 | **44,4** | 34,2 | 32,8 | 25,9 | 28,5 |
| interfaz | 43,1 | **45,7** | 29,1 | 27,7 | 25,1 | 27,7 |
| interfaz-translucida | 40,7 | **45,2** | 29,1 | 27,7 | 23,0 | 27,7 |
| reja | **34,3** | 18,1 | 23,2 | 19,0 | 22,2 | 13,4 |
| cables | 30,8 | **34,3** | 27,9 | 26,1 | 16,8 | 20,1 |
| particulas | 34,1 | **36,6** | 32,5 | 31,7 | 18,0 | 19,8 |
| destello | 35,6 | **40,8** | 30,0 | 32,4 | 25,8 | 32,0 |
| camara-3d | 41,3 | **42,1** | 34,4 | 31,6 | 24,8 | 26,0 |
| camara-3d-giro | **40,2** | 33,6 | 27,0 | 23,6 | 24,5 | 16,9 |

Con la imagen quieta, los dos devuelven una copia exacta.

![Comparación de motores](imagenes/comparacion-motores.jpg)
*Izquierda: propio. Centro: FSR 3. Derecha: fotograma real.*

### Conclusión

**FSR 3 pasa a ser la base, aunque no gana en todo:** obtiene más PSNR en 6 de las 13 escenas. Se elige porque sus ventajas son grandes justo donde el motor propio rompe la imagen, y sus pérdidas son menores y casi siempre por encima de 40 dB.

Encaja en juegos sin soporte, con una condición: hay que darle vectores estimados. Con vectores vacíos se queda cerca de una mezcla simple.

| | Gana | Diferencia |
|---|---|---:|
| Giro de cámara en 3D | FSR 3 | +6,6 dB |
| Reja repetitiva | FSR 3 | +16,2 dB |
| Interfaz fija | Propio | +2,6 dB |
| Cables finos | Propio | +3,5 dB |
| Destellos | Propio | +5,2 dB |
| Coste a 1080p | Propio | 2,8 ms frente a 4,3 ms |

Pesa más el giro de cámara, porque es lo más frecuente en un juego en 3D. El motor propio se conserva como opción barata y como referencia.

### Lo que FSR 3 hace mal aquí

- **Interfaz pequeña:** puede borrar detalles de 2 o 3 píxeles, como el punto central de una mira.
- **Cables finos:** salen a trozos.
- **Destellos:** los toma por un cambio de escena. Entonces copia un fotograma real en lugar de interpolar, **en ese y en los tres siguientes**. Lo mismo ocurre tras un corte de verdad.

### Profundidad estimada

Con dos imágenes no se puede medir la profundidad. Se supone que lo que se mueve más está más cerca, y que un píxel con textura que no cambia junto a un fondo en movimiento es interfaz.

| Escena | Plana | Estimada |
|---|---:|---:|
| interfaz | 39,4 | **43,1** |
| interfaz-translucida | 36,2 | **40,7** |
| giro | 48,2 | **51,0** |
| capas | **43,8** | 42,3 |
| cables | **31,8** | 30,8 |

También se probó lo contrario, lo rápido lejos, y empeoró en 10 de 12 escenas (un par por escena a 960×540). Buscar vectores en 3×3 bloques en vez de 2×2 no aportó una mejora clara.

## Detalle del motor propio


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

El motor propio supera a la mezcla simple en todas las escenas con movimiento **menos en la reja**, donde pierde en PSNR y en el peor bloque.

Los datos completos de todos los motores están en la carpeta [resultados](../resultados).

### Fallos que se ven

![Cables](imagenes/cables.jpg)
*Mezcla, motor propio y real. El cable de 3 píxeles sale mordido.*

![Partículas](imagenes/particulas.jpg)
*Las chispas que se cruzan con otra se deforman.*

**Por qué falla la reja.** La búsqueda parte del fotograma intermedio. Para un píxel donde debería haber un barrote, puede encontrar un vector que lo esquiva en los dos fotogramas reales y que encaja perfectamente. El barrote desaparece. FSR 3 busca desde el fotograma actual, donde el barrote sí existe, y por eso lo conserva.

## Cortes de escena

Los dos motores detectan los dos cortes. En el propio, la medida vale entre 0,00 y 0,38 en las escenas continuas, y 0,79 y 1,10 en los dos cortes. El umbral es 0,5. Son pocas escenas: hará falta comprobarlo con contenido real.

## Coste de GPU

Escena `camara-3d-giro`, de las más exigentes. Entre 200 y 300 fotogramas tras 20 de calentamiento.

| Motor | Resolución | Ritmo | Mediana | Percentil 95 | Máximo | Memoria |
|---|---|---|---:|---:|---:|---:|
| FSR 3 | 1280×720 | seguido | 2,02 ms | 2,32 ms | 2,44 ms | 27 MiB |
| FSR 3 | 1920×1080 | seguido | 4,30 ms | 4,58 ms | 4,69 ms | 59 MiB |
| FSR 3 | 2560×1440 | seguido | 7,42 ms | 7,72 ms | 7,82 ms | 104 MiB |
| FSR 3 | 1920×1080 | 60 por segundo | 10,04 ms | 11,38 ms | 14,57 ms | 59 MiB |
| FSR 3 | 1920×1080 | 40 por segundo | 6,58 ms | 8,54 ms | 10,29 ms | 59 MiB |
| FSR 3 completo | 1280×720 | seguido | 3,17 ms | 3,49 ms | 3,55 ms | 56 MiB |
| FSR 3 completo | 1920×1080 | seguido | 6,75 ms | 7,06 ms | 7,19 ms | 120 MiB |
| FSR 3 completo | 2560×1440 | seguido | 11,69 ms | 12,00 ms | 12,05 ms | 216 MiB |
| FSR 3 completo | 1920×1080 | 60 por segundo | 6,83 ms | 6,96 ms | 7,34 ms | 120 MiB |
| FSR 3 completo | 1920×1080 | 40 por segundo | 7,06 ms | 8,23 ms | 9,71 ms | 120 MiB |
| Propio | 1280×720 | seguido | 1,47 ms | 1,59 ms | 1,79 ms | 13 MiB |
| Propio | 1920×1080 | seguido | 2,81 ms | 2,94 ms | 3,17 ms | 28 MiB |
| Propio | 2560×1440 | seguido | 4,64 ms | 4,94 ms | 5,09 ms | 50 MiB |
| Propio | 1920×1080 | 60 por segundo | 7,93 ms | 9,78 ms | 11,44 ms | 28 MiB |
| Propio | 1920×1080 | 40 por segundo | 6,83 ms | 9,40 ms | 10,87 ms | 28 MiB |

- **FSR 3** estima vectores y profundidad a media resolución. **Completo** lo hace a resolución completa: cuesta un 57 % más a 1080p y mejora como mucho 1 dB.
- En FSR 3, algo más de la mitad del coste (2,3 ms a 1080p) es el flujo óptico.
- **Seguido** es la GPU trabajando sin pausa. Con pausas, el mismo trabajo puede tardar más del doble y varía mucho entre repeticiones, probablemente porque la GPU baja de frecuencia al estar casi libre. Esas filas **no sirven para comparar motores**. Con un juego la GPU está ocupada, pero falta medirlo.
- Es el coste de la GPU sola. Compartida con un juego puede ser mayor.
- Medir con imágenes vacías daba 2,2 ms: un valor irreal, porque los shaders se saltan los vectores repetidos. Por eso `fgtool tiempos` carga siempre una escena.

## Límites de estas pruebas

- Las escenas son sintéticas: sin desenfoque de movimiento, ruido, compresión ni antialiasing temporal.
- El movimiento es uniforme entre los dos fotogramas, el caso más favorable.
- PSNR y SSIM no miden el parpadeo ni la fluidez, que solo se aprecian en movimiento.
- FSR 3 se mide en régimen normal: antes de cada par ve siete veces el primer fotograma, y se le indica que lleva muchos seguidos. Sin eso no usaría su flujo óptico.
- Las escenas también sirvieron para ajustar los dos motores, así que no son una evaluación independiente.

## Repetir las medidas

```bash
./build/fgtool calidad --motor fsr3 --csv calidad.csv
```
```bash
./build/fgtool tiempos --motor fsr3
```

Sin `--motor` se mide el algoritmo propio. Añade `--guardar CARPETA` para obtener las imágenes. El PSNR se contrastó con el filtro `psnr` de ffmpeg y coincide (41,30 dB en `camara-3d`). El SSIM usa ventana gaussiana y difiere un poco del de ffmpeg (0,9901 frente a 0,9886).
