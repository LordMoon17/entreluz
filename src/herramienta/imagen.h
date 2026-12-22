#pragma once
#include <cstdint>
#include <vector>

struct Imagen {
    uint32_t ancho = 0, alto = 0;
    std::vector<uint8_t> px;  // RGBA, 8 bits por canal
    Imagen() = default;
    Imagen(uint32_t a, uint32_t h) : ancho(a), alto(h), px(size_t(a) * h * 4, 255) {}
};
