# Plan de prueba en Windows

**Prueba A: superada en ARM64 el 22 de diciembre de 2026** ([resultados](resultados.md)). **Superada también en x64**, con más variación. **Prueba B: cumplida, con el coste de copiar provisional**; la partida sin la capa ya está hecha. **Prueba C: rendimiento y estabilidad bien; calidad sin comprobar.**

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

La partida se hizo en modo `alterna`, que copia 10 segundos sí y 10 no. La que falta se juega con la línea normal de Steam, 5 minutos en la misma zona.

| Medida | Seguir | Revisar antes |
|---|---|---|
| Comprobación sin juego | Todo bien | Algún fallo |
| FPS copiando frente a sin copiar | Baja menos de un 3 % | Un 3 % o más |
| FPS con la capa frente a sin ella | Dentro de la variación entre partidas | Peor de forma repetida |
| Copias omitidas | Menos de un 1 % | Un 1 % o más |
| Cierres y reinicios de GPU | 0 | 1 o más |

Primera partida: comprobación, copias y estabilidad **bien**; coste de copiar **provisional**. La comparación sin la capa se hizo con la prueba C: **bien**. Detalles en [resultados](resultados.md).

La media de toda la partida no sirve para decidir, porque la escena cambia. También hay que mirar si `presentar_ms` o `adquirir_ms` crecen al copiar.

## Prueba C: capa generando

Todo en el mismo arranque y en la misma zona de PEAK, a 1080p y en una partida de un solo jugador.

1. Abre `Entreluz.cmd` y elige **1**. Mide los hercios reales y genera sin el juego. Sigue solo si las dos pruebas dicen `TODO BIEN`.
2. Juega 5 minutos **sin la capa**, con la línea normal de Steam. Es la partida que falta de la prueba B.
3. Elige **3**, después **5**, y pega la línea en Steam. Juega 5 minutos: genera 10 segundos sí y 10 no, con un cuadro verde mientras genera.
4. Elige **2** y después **6**, y pega la línea normal.

| Qué se mira | Por qué |
|---|---|
| FPS **dibujados** | Es el coste real para el juego |
| FPS **mostrados** | Es lo que se gana en fluidez |
| Percentil 95 del intervalo entre fotogramas | Delata los tirones que la media esconde |
| Defectos en interfaz, cuerdas y giros | Decide si compensa |
| Sensación de retraso | La interpolación siempre añade algo |

PEAK pasó dos tercios del tiempo en el mapa a unos 55 FPS y el resto a unos 135. Por eso hay un criterio para cada estado:

| Medida | Seguir | Revisar antes |
|---|---|---|
| Comprobación sin juego | Todo bien | Algún fallo |
| Mostrados con el juego lento | Al menos 80, y más que sin generar | Menos |
| Dibujados con el juego lento | Bajan como mucho un 25 % | Bajan más |
| Mostrados con el juego rápido | Al menos 110 | Menos |
| Cierres y reinicios de GPU | 0 | 1 o más |
| Imagen y retraso, a tu juicio | Mejor o igual que sin generar | Peor |

Resultado de la primera partida ([detalles](resultados.md)):

| Medida | Resultado | Decisión |
|---|---|---|
| Comprobación sin juego | Todo bien | Seguir |
| Mostrados con el juego lento | 107,4 frente a 54,3 | Seguir |
| Dibujados con el juego lento | Un 1,3 % menos | Seguir |
| Mostrados con el juego rápido | 119 | Seguir |
| Reinicios de GPU | 0 | Seguir |
| Imagen y retraso | Las capturas no eran representativas | **Repetir** |

Con el juego rápido se espera que generar **no** compense: baja de unos 120 FPS dibujados a unos 60. Para eso está el modo `auto`, que se prueba después si esta parte sale bien.

## Si algo va mal

- **Pantalla congelada:** espera 10 segundos. Si no vuelve, apaga manteniendo pulsado el botón de encendido.
- **Quitarlo todo:** borra la carpeta. En las pruebas B y C, quita además el lanzador de los parámetros del juego.
- **Registros:** revisa que no contengan tu nombre de usuario antes de compartirlos.
