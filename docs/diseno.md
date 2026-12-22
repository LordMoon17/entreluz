# Diseño

Estado: interpolador medido en macOS y en Windows; capa que genera probada en una partida, con la calidad en juego sin comprobar. Lo marcado como **[medido]** tiene datos en [resultados.md](resultados.md); lo marcado como **[estimado]** es un cálculo; el resto es diseño sin probar.

## Objetivo

Dar a Windows 11 ARM64 en Mac una función equivalente a la interpolación de fotogramas de MetalFX: mostrar un fotograma creado entre cada dos que dibuja el juego.

No es una adaptación de MetalFX. Ese código es cerrado y depende de Metal, que no existe en Windows. Aquí se busca el mismo efecto con AMD FSR 3, que es abierto, y código propio.

## Qué recibe cada sistema

| Entrada | MetalFX | FSR 3 en un juego integrado | Entreluz |
|---|:---:|:---:|:---:|
| Color anterior y actual | Sí | Sí | **Sí** |
| Profundidad | Sí | Sí | **Estimada** |
| Vectores de movimiento del juego | Sí | Sí, más flujo óptico | **Estimados** |
| Datos de cámara y tiempo entre fotogramas | Sí | Sí | Solo el tiempo |
| Interfaz por separado | Opcional | Opcional | No disponible |

MetalFX y FSR 3 se integran **dentro** del juego. Un juego sin integrar solo entrega la imagen terminada, así que el movimiento hay que deducirlo de los píxeles. Por eso la calidad esperable es menor, sobre todo en bordes, transparencias e interfaz.

## Decisión: FSR 3 como base

Se midieron los dos caminos con las mismas escenas **[medido]**:

| | FSR 3 con datos estimados | Algoritmo propio |
|---|---|---|
| Giros de cámara y patrones repetidos | **Aguanta** | Se rompe |
| Interfaz fija y cables finos | Pierde detalle | **Mejor** |
| Destellos | Los toma por un corte | **Los resuelve** |
| Coste a 1080p en Windows | 5,1 ms | **3,3 ms** |
| Requisitos de la GPU | Subgrupos de 32 o 64, operaciones atómicas en imágenes | **Vulkan 1.1** |

**Se elige FSR 3**, y el algoritmo propio queda como opción barata. Los dos se manejan igual desde el resto del programa, así que cambiar de uno a otro no afecta a la capa.

FSR 3 espera datos del juego. Sin ellos se comporta casi como una mezcla. Por eso Entreluz los estima en una pasada propia antes de empezar:

- **Movimiento:** el flujo óptico de AMD da un vector por bloque de 8×8. Cada píxel elige el que mejor le encaja entre los cuatro más cercanos y el vector cero.
- **Profundidad:** es una suposición. Lo que se mueve más se considera más cercano, y un píxel con textura que no cambia junto a un fondo en movimiento se considera interfaz y va delante.

## Decisión: capa de Vulkan

| | Capa de Vulkan | Dentro del WSI de Mesa |
|---|---|---|
| Sustituye el controlador | **No** | Sí |
| Se activa por juego | **Sí**, con variables de entorno | Hay que añadirlo |
| Se quita | **Borrando la carpeta** | Reinstalando el controlador |
| Sirve con otros controladores | **Sí** | No |
| Control del ritmo de presentación | Limitado a extensiones de Vulkan | **Completo** (DXGI) |
| Copias adicionales | Una por fotograma | **Ninguna** |
| Mantenimiento | **Independiente** | Hay que seguir cada versión de Mesa |

**Se elige la capa.** Un fallo en ella afecta a un solo juego y se quita sin tocar el controlador, algo decisivo en un sistema donde la GPU todavía es delicada. El núcleo no depende de la capa: si el ritmo de presentación no fuera bueno, se podría llevar al WSI sin reescribirlo.

La capa solo actúa en juegos que usen Vulkan, de forma nativa o a través de DXVK. Los juegos de Direct3D que usen su propio controlador quedan fuera.

## Arquitectura

```mermaid
flowchart LR
    J[Juego] -->|vkQueuePresentKHR| C[Capa Entreluz]
    C --> E[Copia del fotograma]
    E --> P[Flujo óptico de FSR 3]
    P --> D{¿Corte de escena?}
    D -->|No| F[Estimar movimiento y profundidad]
    F --> S[Interpolación de FSR 3]
    D -->|Sí| R[Repetir un fotograma real]
    S --> M[Presentar intermedio]
    R --> M
    M --> N[Presentar real]
```

### FSR 3 (hecho, es la base)

Los shaders son los de AMD sin cambios. La parte de CPU está escrita de nuevo en `src/fsr3`, con el mismo orden que el SDK:

1. **Flujo óptico:** luminancia, pirámide de 7 niveles, histogramas para detectar cortes, y búsqueda y filtrado por nivel.
2. **Estimación** de movimiento y profundidad, propia.
3. **Preparación:** proyecta la profundidad al fotograma anterior y al intermedio.
4. **Campos de vectores:** lleva los vectores estimados y los del flujo óptico al instante intermedio y marca lo que queda tapado.
5. **Interpolación y relleno** de los huecos con una versión reducida de la imagen.

Diferencia con el SDK: guarda los dos últimos fotogramas en huecos alternos, así que se ahorra una copia.

### Motor propio (hecho, alternativa)

1. **Pirámide.** Luminancia a la mitad de resolución y sucesivas reducciones hasta que el lado corto baja de 64 píxeles.
2. **Flujo simétrico.** Para cada celda del fotograma *intermedio*, se busca el desplazamiento `h` que hace coincidir `anterior(p − h)` con `actual(p + h)`. Va del nivel más pequeño al más grande. No deja huecos, pero puede "esquivar" objetos finos.
3. **Brillo.** Se descuenta el cambio de brillo de cada bloque para que un destello no parezca movimiento.
4. **Mediana.** Elimina vectores sueltos sin inventar valores promedio.
5. **Corte.** Mide cuánta textura no ha podido explicar el flujo. Si es mucha, no interpola.
6. **Síntesis.** Cada píxel elige entre los vectores vecinos y el vector cero. El cero protege la interfaz fija.

### Capa (fase 3, hecha)

Detalles de uso en [capa.md](capa.md).

- Intercepta la creación de la cadena de imágenes, la adquisición y la presentación. Pide dos imágenes más, permiso de copia y sincronización vertical.
- Copia cada fotograma a imágenes propias, para que ninguna del juego quede retenida.
- Trabaja **dentro de la llamada de presentación del juego**, en su misma cola y sin hilos propios. Así no hay bloqueos entre hilos, a cambio de compartir la GPU con el juego.
- Entrega primero el intermedio y después el real. La pantalla los separa un refresco.
- Frena el juego a medio refresco al generar, para que no se forme una cola de imágenes y crezca el retraso.
- Ante cualquier error, tamaño no admitido o retraso, **deja pasar los fotogramas reales**.

Los juegos x64 corren traducidos por Prism. La capa puede ser x64 o ARM64EC; la segunda evita traducir su código y es la opción preferida.

## Coste

- A 1080p en Windows: **5,1 ms** por fotograma generado y 59 MiB con FSR 3; 3,3 ms y 28 MiB con el motor propio **[medido sin juego]**. En macOS son 4,3 y 2,8 ms.
- La copia de cada fotograma añade unos **0,1 ms** de GPU **[medido en PEAK]**. Al generar en PEAK, cada fotograma tarda 0,24 ms más aunque la GPU trabaje 5,1 ms más **[medido]**: allí el límite no era la cantidad de trabajo de GPU.
- La GPU es la misma que dibuja el juego, así que **los FPS renderizados bajan**.

Ejemplo **[estimado]** para un juego limitado por la GPU con FSR 3 y el coste medido en Windows:

| Sin generación | Renderizados con generación | Mostrados |
|---:|---:|---:|
| 87 | 60 | 120 |
| 81 | 57 | 114 |
| 60 | 46 | 92 |
| 55 | 43 | 86 |
| 40 | 33 | 66 |

Para llenar una pantalla de 120 Hz, el juego tiene que alcanzar por sí solo unos **87 FPS** con FSR 3 o **75** con el motor propio.

El límite real es la pantalla. Si Windows la usa a 60 Hz, mostrar más de 60 no aporta nada. Con 120 Hz, lo razonable es fijar el juego a 60 y mostrar 120.

## Latencia

Para crear el intermedio hay que esperar al siguiente fotograma real, y este se retrasa medio intervalo. La espera añadida ronda *medio intervalo + coste de generación*:

| FPS renderizados | Latencia añadida [estimado] |
|---:|---:|
| 60 | ≈ 13 ms |
| 40 | ≈ 18 ms |
| 30 | ≈ 22 ms |

La generación de fotogramas mejora la fluidez, **no la respuesta del mando**, que empeora un poco. Apple recomienda al menos 30 FPS antes de interpolar. El modo automático también usa ese mínimo; como aquí no hay vectores del juego, se verá peor cuanto más bajo vaya.

## Defectos esperables

| Situación | Qué se verá | Estado |
|---|---|---|
| Cables y cuerdas finos | Salen a trozos | **Confirmado** |
| Interfaz muy pequeña | Se pierde algún detalle, como el punto de una mira | **Confirmado** |
| Destellos | Unos fotogramas sin interpolar | **Confirmado** |
| Humo, chispas, cristal | Deformaciones donde se cruzan | **Confirmado** |
| Rejas y patrones repetidos | Barrotes con muescas | **Confirmado** |
| Borde de la pantalla | Contenido nuevo impreciso | Esperado |
| Interfaz animada | Posible temblor | Sin medir |
| Corte de cámara | Se repite un fotograma | Detectado en 2 de 2 escenas |

## Riesgos y medidas

| Riesgo | Medida |
|---|---|
| Un trabajo largo cuelga la GPU | Pasos cortos y de tamaño fijo; espera máxima de 5 s en la herramienta; primero se mide sin juego |
| Lectura de memoria no mapeada | Los shaders propios recortan al borde. Los de AMD **leen fuera de la imagen** en los bordes y esperan un cero, como garantiza Direct3D; `fgtool` activa `robustImageAccess` cuando el controlador lo ofrece |
| Esperas de más por el aviso `compute-no-scope` del controlador | Medir intervalos en la prueba B; ver [resultados](resultados.md) |
| Mal ritmo: más FPS pero a tirones | Medir intervalos, no solo la media; parar si empeora |
| Conflicto con antitrampas | No usar en juegos con antitrampas o en línea competitivos |
| Bloqueo entre hilos en la cola | La capa no crea hilos: trabaja en la cola y el hilo del juego |

## Lo que no se promete

- Que un juego gane FPS renderizados: **los pierde**.
- Calidad igual a MetalFX, DLSS o FSR 3 integrado en el juego, que reciben los datos de verdad.
- Menor latencia.
- Compatibilidad con cualquier juego, HDR o varias pantallas.
- Un buen resultado partiendo de 30 FPS o menos.
