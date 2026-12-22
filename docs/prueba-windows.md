# Plan de prueba en Windows

**Prueba A: superada en ARM64 el 22 de diciembre de 2026** ([resultados](resultados.md)). **Superada también en x64**, con más variación. **Prueba B: cumplida en parte**; falta una partida sin la capa. La C todavía no se puede hacer.

Son tres pruebas y cada una decide si se pasa a la siguiente. Ninguna sustituye el controlador, cambia el registro ni toca la instalación del juego.

## Antes de empezar

- Guarda el trabajo abierto: un fallo de GPU puede obligar a reiniciar.
- Comprueba en *Configuración > Sistema > Pantalla > Pantalla avanzada* a cuántos hercios va la pantalla. **Con 60 Hz no se pueden ver más de 60 FPS** y la prueba C pierde sentido hasta poder usar 120 Hz.
- Usa la corriente y el mismo modo de energía en todas las pruebas.

## Prueba A: interpolador solo, sin juego

**Necesita un arranque. Dura unos dos minutos.** Mide los dos motores: primero el propio, más ligero, y después FSR 3. Responde a la pregunta principal: ¿cuánto cuesta con el controlador de Windows?

1. Copia en una carpeta `fgtool.exe` (ARM64) y [`prueba-a.cmd`](../windows/prueba-a.cmd).
2. Activa la GPU como siempre.
3. Abre `prueba-a.cmd`. Avanza de menos a más y **se para en el primer fallo**.
4. Conserva la carpeta `resultados-a`.

Si el equipo usa un controlador de Vulkan distinto para los juegos, define antes `VK_DRIVER_FILES` con la ruta de su archivo `.json`, para medir el mismo.

| Medida a 1080p | Seguir | Optimizar antes | Parar |
|---|---|---|---|
| Pruebas automáticas | Todas bien | — | Algún fallo |
| Mediana de GPU, FSR 3 | Hasta 6 ms | De 6 a 9 ms | Más de 9 ms |
| Mediana de GPU, motor propio | Hasta 4 ms | De 4 a 7 ms | Más de 7 ms |
| Máximo de GPU | Hasta 20 ms | De 20 a 100 ms | Más de 100 ms |
| Reinicios de GPU | 0 | — | 1 o más |
| Diferencia de PSNR con macOS | Hasta 0,5 dB | Más de 0,5 dB | — |

Si solo falla o va lento FSR 3, se puede seguir con el motor propio.

Después se repite con el `fgtool.exe` x64 para confirmar que el coste no cambia con Prism.

Resultado con ARM64 en un M3 Pro:

| Medida a 1080p | FSR 3 | Motor propio | Decisión |
|---|---:|---:|---|
| Pruebas automáticas | Todas bien | Todas bien | Seguir |
| Mediana de GPU | 5,13 ms | 3,29 ms | Seguir |
| Máximo de GPU | 5,30 ms | 3,37 ms | Seguir |
| Reinicios de GPU | 0 | 0 | Seguir |
| Diferencia de PSNR con macOS | 0,02 dB | 0,00 dB | Seguir |

## Prueba B: capa de paso

La [capa de paso](capa.md) está programada y ya se ha ejecutado en PEAK. Se carga en el juego y copia los fotogramas, pero **no interpola**. Separa los problemas de la capa de los del algoritmo.

Juego de referencia: PEAK, con Vulkan, a 1080p y gráficos bajos, en una partida de un solo jugador.

1. Abre `Entreluz.cmd` y elige **1** para comprobar la capa sin el juego. Sigue solo si las dos pruebas dicen `TODO BIEN`.
2. Elige **2** para activarla y **4** para copiar la línea de Steam. Pégala en los parámetros de lanzamiento del juego.
3. Juega 5 minutos en la misma zona. La capa copia 10 segundos sí y 10 no.
4. Cierra el juego, elige **3** y juega otros 5 minutos en esa zona, ya sin la capa.
5. Elige **5** y pega la línea normal.

En el mismo arranque, la opción **6** hace la prueba A en x64.

| Medida | Seguir | Revisar antes |
|---|---|---|
| Comprobación sin juego | Todo bien | Algún fallo |
| FPS copiando frente a sin copiar | Baja menos de un 3 % | Un 3 % o más |
| FPS con la capa frente a sin ella | Dentro de la variación entre partidas | Peor de forma repetida |
| Copias omitidas | Menos de un 1 % | Un 1 % o más |
| Cierres y reinicios de GPU | 0 | 1 o más |

Primera partida: comprobación, copias y estabilidad **bien**; coste de copiar **provisional**; comparación sin la capa **pendiente**. Detalles en [resultados](resultados.md).

La media de toda la partida no sirve para decidir, porque la escena cambia. También hay que mirar si `presentar_ms` o `adquirir_ms` crecen al copiar.

## Prueba C: capa interpolando

En la prueba B, PEAK pasó dos tercios del tiempo en el mapa a unos 55 FPS. Mientras siga así, no puede cumplir el objetivo de esta prueba. Hay que usar una zona que se mantenga por encima de 87 FPS o resolver antes ese estado.

Juego limitado a 60 FPS y pantalla a 120 Hz. Tres partidas de 5 minutos en la misma zona:

1. Sin la capa y sin límite de FPS.
2. Sin la capa, limitado a 60.
3. Con la capa, limitado a 60 y mostrando 120.

| Qué se anota | Por qué |
|---|---|
| FPS **renderizados** | Es el coste real para el juego |
| FPS **mostrados** | Es lo que se gana en fluidez |
| Percentil 95 y 99 del intervalo entre imágenes | Delata los tirones que la media esconde |
| Defectos en interfaz, cuerdas y giros | Decide si compensa |
| Sensación de retraso | La interpolación siempre añade algo |

**Es un éxito si** se muestran al menos 110 FPS, los renderizados no bajan de 55, el percentil 99 del intervalo no pasa de 12 ms y no hay reinicios de GPU.

## Si algo va mal

- **Pantalla congelada:** espera 10 segundos. Si no vuelve, apaga manteniendo pulsado el botón de encendido.
- **Quitarlo todo:** borra la carpeta. En las pruebas B y C, quita además el lanzador de los parámetros del juego.
- **Registros:** revisa que no contengan tu nombre de usuario antes de compartirlos.
