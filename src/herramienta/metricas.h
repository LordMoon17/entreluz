#pragma once
#include "imagen.h"

// PSNR en dB sobre RGB. Imagenes identicas devuelven 99.
double psnr(const Imagen& a, const Imagen& b);
// SSIM de luminancia, ventana gaussiana 11x11 (sigma 1,5), media de la imagen.
double ssim(const Imagen& a, const Imagen& b);
// PSNR del peor bloque de 64x64: delata fallos locales que la media esconde.
double psnrPeorBloque(const Imagen& a, const Imagen& b);
Imagen mezclar(const Imagen& a, const Imagen& b);
