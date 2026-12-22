# Diseño

Estado: fase 1. Lo marcado como **[medido]** tiene datos en [resultados.md](resultados.md); lo marcado como **[estimado]** es un cálculo; el resto es diseño sin probar.

## Objetivo

Dar a Windows 11 ARM64 en Mac una función equivalente a la interpolación de fotogramas de MetalFX: mostrar un fotograma creado entre cada dos que dibuja el juego.

No es una adaptación de MetalFX. Ese código es cerrado y depende de Metal, que no existe en Windows. Aquí se busca el mismo efecto con una implementación propia.

## Qué recibe cada sistema

| Entrada | MetalFX | FSR 3 | Intercuadro |
|---|:---:|:---:|:---:|
| Color anterior y actual | Sí | Sí | **Sí** |
| Profundidad | Sí | Sí | No disponible |
| Vectores de movimiento del juego | Sí | Sí, más flujo óptico | No disponible |
| Datos de cámara y tiempo entre fotogramas | Sí | Sí | Solo el tiempo |
| Interfaz por separado | Opcional | Opcional | No disponible |

MetalFX y FSR 3 se integran **dentro** del juego. Un juego sin integrar solo entrega la imagen terminada, así que el movimiento hay que deducirlo de los píxeles. Por eso la calidad esperable es menor, sobre todo en bordes, transparencias e interfaz.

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
    J[Juego] -->|vkQueuePresentKHR| C[Capa Intercuadro]
    C --> E[Copia del fotograma]
    E --> P[Pirámide de luminancia]
    P --> F[Flujo simétrico]
    F --> D{¿Corte de escena?}
    D -->|No| S[Síntesis]
    D -->|Sí| R[Repetir el anterior]
    S --> M[Presentar intermedio]
    R --> M
    M --> N[Presentar real]
```

### Interpolador (hecho)

1. **Pirámide.** Luminancia a la mitad de resolución y sucesivas reducciones hasta que el lado corto baja de 64 píxeles.
2. **Flujo simétrico.** Para cada celda del fotograma *intermedio*, se busca el desplazamiento `h` que hace coincidir `anterior(p − h)` con `actual(p + h)`. Va del nivel más pequeño al más grande. No deja huecos, pero puede "esquivar" objetos finos.
3. **Brillo.** Se descuenta el cambio de brillo de cada bloque para que un destello no parezca movimiento.
4. **Mediana.** Elimina vectores sueltos sin inventar valores promedio.
5. **Corte.** Mide cuánta textura no ha podido explicar el flujo. Si es mucha, no interpola.
6. **Síntesis.** Cada píxel elige entre los vectores vecinos y el vector cero. El cero protege la interfaz fija.

### Capa (fase 3)

- Intercepta la creación de la cadena de imágenes, la adquisición y la presentación. Pide más imágenes y permiso de copia sobre ellas.
- Copia cada fotograma a imágenes propias, para que ninguna del juego quede retenida.
- Usa una cola de cómputo propia si el controlador la ofrece. Si comparte cola con el juego, protege cada envío con un cerrojo.
- Presenta desde un hilo propio: primero el intermedio y, medio intervalo después, el real.
- Ante cualquier error, tamaño no admitido o retraso, **deja pasar los fotogramas reales** y se desactiva.

Los juegos x64 corren traducidos por Prism. La capa puede ser x64 o ARM64EC; la segunda evita traducir su código y es la opción preferida.

## Coste

- A 1080p: **2,8 ms** por fotograma generado y 28 MiB **[medido en macOS]**. En Windows usa otro controlador y puede ser muy distinto.
- La GPU es la misma que dibuja el juego, así que **los FPS renderizados bajan**.

Ejemplo **[estimado]** para un juego limitado por la GPU y suponiendo en Windows el mismo coste que en macOS:

| Sin generación | Renderizados con generación | Mostrados |
|---:|---:|---:|
| 81 | 66 | 132 |
| 60 | 51 | 103 |
| 40 | 36 | 72 |

El límite real es la pantalla. Si Windows la usa a 60 Hz, mostrar más de 60 no aporta nada. Con 120 Hz, lo razonable es fijar el juego a 60 y mostrar 120.

## Latencia

Para crear el intermedio hay que esperar al siguiente fotograma real, y este se retrasa medio intervalo. La espera añadida ronda *medio intervalo + coste de generación*:

| FPS renderizados | Latencia añadida [estimado] |
|---:|---:|
| 60 | ≈ 11 ms |
| 40 | ≈ 15 ms |
| 30 | ≈ 19 ms |

La generación de fotogramas mejora la fluidez, **no la respuesta del mando**, que empeora un poco. Apple recomienda al menos 30 FPS antes de interpolar. Aquí se empezará con 50 o más, porque no hay vectores del juego.

## Defectos esperables

| Situación | Qué se verá | Estado |
|---|---|---|
| Rejas y patrones repetidos | Barrotes que desaparecen | **Confirmado** |
| Cables y cuerdas finos | Bordes mordidos | **Confirmado** |
| Humo, chispas, cristal | Deformaciones donde se cruzan | **Confirmado** |
| Giros rápidos | Columnas lejanas rotas | **Confirmado** |
| Borde de la pantalla | Contenido nuevo impreciso | Esperado |
| Interfaz animada | Posible temblor | Sin medir |
| Corte de cámara | Se repite un fotograma | Detectado en 2 de 2 escenas |

## Riesgos y medidas

| Riesgo | Medida |
|---|---|
| Un trabajo largo cuelga la GPU | Pasos cortos y de tamaño fijo; espera máxima de 5 s en la herramienta; primero se mide sin juego |
| Lectura de memoria no mapeada | Solo se leen imágenes, con muestreo recortado al borde; no hay punteros ni búferes en los shaders |
| Mal ritmo: más FPS pero a tirones | Medir intervalos, no solo la media; parar si empeora |
| Conflicto con antitrampas | No usar en juegos con antitrampas o en línea competitivos |
| Bloqueo entre hilos en la cola | Primera versión de la capa sin interpolar, solo de paso |

## Lo que no se promete

- Que un juego gane FPS renderizados: **los pierde**.
- Calidad igual a MetalFX, FSR 3 o DLSS, que reciben datos del juego.
- Menor latencia.
- Compatibilidad con cualquier juego, HDR o varias pantallas.
- Un buen resultado partiendo de 30 FPS o menos.
