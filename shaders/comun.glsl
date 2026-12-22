// Declaraciones compartidas por todos los shaders.
// Todo se lee con muestreadores que recortan al borde: ningun acceso puede
// salirse de una imagen, algo importante en controladores sin fallos suaves.
layout(push_constant) uniform Parametros {
    ivec2 tamDestino;   // pixeles (o celdas) que escribe este paso
    ivec2 tamOrigen;    // pixeles de la imagen de origen
    ivec2 tamPadre;     // celdas de la rejilla del nivel mas grueso
    int   radio;        // radio de busqueda entera
    int   marcas;       // bits MARCA_*
    vec4  ajuste;       // constantes propias de cada paso
} pc;

const int MARCA_SIN_PADRE = 1;
const int MARCA_SUBPIXEL  = 2;
const int CELDA = 4;    // una celda de flujo cubre 4x4 pixeles de su nivel

float luminancia(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
