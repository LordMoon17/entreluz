#pragma once
#include <string>
#include <vector>

#include "imagen.h"

// Escenas sinteticas deterministas. Se pueden dibujar en cualquier instante,
// asi que el fotograma intermedio de referencia es real, no una estimacion.
struct Escena {
    std::string nombre, descripcion;
    bool esCorte = false;
    bool limiteConocido = false;  // hoy sale mal; se mide, pero no rompe las pruebas
};
const std::vector<Escena>& escenas();
// t se mide en fotogramas renderizados: el intermedio de 0 y 1 esta en 0,5.
Imagen dibujar(const std::string& escena, uint32_t ancho, uint32_t alto, double t);
