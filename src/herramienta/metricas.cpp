#include "metricas.h"

#include <algorithm>
#include <cmath>

namespace {
double aDb(double mse) { return mse <= 0 ? 99.0 : std::min(99.0, 10.0 * std::log10(255.0 * 255.0 / mse)); }

double mse(const Imagen& a, const Imagen& b, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1) {
    double s = 0;
    for (uint32_t y = y0; y < y1; y++)
        for (uint32_t x = x0; x < x1; x++)
            for (int c = 0; c < 3; c++) {
                size_t i = (size_t(y) * a.ancho + x) * 4 + c;
                double d = double(a.px[i]) - b.px[i];
                s += d * d;
            }
    return s / (3.0 * (x1 - x0) * (y1 - y0));
}

using Plano = std::vector<float>;

Plano desenfocar(const Plano& e, int w, int h) {
    float k[11], total = 0;
    for (int i = 0; i < 11; i++) total += k[i] = std::exp(-float((i - 5) * (i - 5)) / (2 * 1.5f * 1.5f));
    for (float& v : k) v /= total;
    // Solo la zona donde la ventana cabe entera, como en el articulo original.
    Plano t(e.size()), s(e.size());
    for (int y = 0; y < h; y++)
        for (int x = 5; x < w - 5; x++) {
            float v = 0;
            for (int i = 0; i < 11; i++) v += k[i] * e[size_t(y) * w + x + i - 5];
            t[size_t(y) * w + x] = v;
        }
    for (int y = 5; y < h - 5; y++)
        for (int x = 5; x < w - 5; x++) {
            float v = 0;
            for (int i = 0; i < 11; i++) v += k[i] * t[size_t(y + i - 5) * w + x];
            s[size_t(y) * w + x] = v;
        }
    return s;
}
}  // namespace

double psnr(const Imagen& a, const Imagen& b) { return aDb(mse(a, b, 0, 0, a.ancho, a.alto)); }

double psnrPeorBloque(const Imagen& a, const Imagen& b) {
    double peor = 0;
    for (uint32_t y = 0; y < a.alto; y += 64)
        for (uint32_t x = 0; x < a.ancho; x += 64)
            peor = std::max(peor, mse(a, b, x, y, std::min(x + 64, a.ancho), std::min(y + 64, a.alto)));
    return aDb(peor);
}

double ssim(const Imagen& a, const Imagen& b) {
    const int w = int(a.ancho), h = int(a.alto);
    const size_t n = size_t(w) * h;
    Plano x(n), y(n), xx(n), yy(n), xy(n);
    for (size_t i = 0; i < n; i++) {
        auto l = [i](const Imagen& m) { return 0.299f * m.px[i * 4] + 0.587f * m.px[i * 4 + 1] + 0.114f * m.px[i * 4 + 2]; };
        x[i] = l(a); y[i] = l(b);
        xx[i] = x[i] * x[i]; yy[i] = y[i] * y[i]; xy[i] = x[i] * y[i];
    }
    x = desenfocar(x, w, h); y = desenfocar(y, w, h);
    xx = desenfocar(xx, w, h); yy = desenfocar(yy, w, h); xy = desenfocar(xy, w, h);
    const double c1 = 6.5025, c2 = 58.5225;
    double suma = 0;
    size_t cuenta = 0;
    for (int j = 5; j < h - 5; j++)
        for (int i = 5; i < w - 5; i++) {
            size_t p = size_t(j) * w + i;
            double mx = x[p], my = y[p], vx = xx[p] - mx * mx, vy = yy[p] - my * my, v = xy[p] - mx * my;
            suma += (2 * mx * my + c1) * (2 * v + c2) / ((mx * mx + my * my + c1) * (vx + vy + c2));
            cuenta++;
        }
    return suma / double(cuenta);
}

Imagen mezclar(const Imagen& a, const Imagen& b) {
    Imagen r(a.ancho, a.alto);
    for (size_t i = 0; i < a.px.size(); i++) r.px[i] = uint8_t((a.px[i] + b.px[i] + 1) / 2);
    return r;
}
