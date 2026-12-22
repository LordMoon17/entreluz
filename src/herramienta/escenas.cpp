#include "escenas.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>

namespace {
struct V2 { float x, y; };
struct V3 { float x, y, z; };
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 norm(V3 a) { return a * (1.0f / std::sqrt(dot(a, a))); }
V3 mix(V3 a, V3 b, float t) { return a * (1 - t) + b * t; }
float sat(float v) { return std::clamp(v, 0.0f, 1.0f); }

float azar(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xffffff) / float(0xffffff);
}
float ruido(V2 p, uint32_t s) {
    float fx = std::floor(p.x), fy = std::floor(p.y);
    int x = int(fx), y = int(fy);
    float u = p.x - fx, v = p.y - fy;
    u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
    float a = azar(x, y, s), b = azar(x + 1, y, s), c = azar(x, y + 1, s), d = azar(x + 1, y + 1, s);
    return (a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v;
}
float fbm(V2 p, uint32_t s, int octavas = 5) {
    float r = 0, a = 0.5f, total = 0;
    for (int i = 0; i < octavas; i++) {
        r += a * ruido(p, s + uint32_t(i));
        total += a;
        a *= 0.6f;
        p = {p.x * 2.03f + 17.1f, p.y * 2.03f - 9.7f};
    }
    return r / total;
}

// Textura con detalle a varias escalas. Las unidades son pixeles a 1920.
V3 textura(V2 p, uint32_t s) {
    float n = fbm({p.x / 90, p.y / 90}, s), m = fbm({p.x / 31, p.y / 31}, s + 50, 4);
    V3 a = mix({0.10f, 0.16f, 0.12f}, {0.85f, 0.72f, 0.48f}, sat(n * 1.9f - 0.45f));
    V3 b{0.25f + 0.4f * azar(int(s), 1, 9), 0.25f + 0.4f * azar(int(s), 2, 9), 0.25f + 0.4f * azar(int(s), 3, 9)};
    return mix(a, b, sat(m * 2.4f - 0.8f));
}

// Letras inventadas: rejilla 5x7 con puntos al azar, parecida a un texto.
bool letra(V2 p, V2 origen, float tam, int columnas, uint32_t s) {
    float x = (p.x - origen.x) / tam, y = (p.y - origen.y) / tam;
    if (x < 0 || y < 0 || y >= 7 || x >= float(columnas * 6)) return false;
    int c = int(x) / 6, i = int(x) % 6;
    return i < 5 && azar(c * 8 + i, int(y), s) > 0.45f;
}

V3 interfaz(V2 p, V3 fondo, bool translucida) {
    auto caja = [&](float x0, float y0, float x1, float y1) { return p.x >= x0 && p.x < x1 && p.y >= y0 && p.y < y1; };
    if (caja(60, 60, 560, 200)) {
        fondo = translucida ? mix(fondo, {0.03f, 0.04f, 0.07f}, 0.55f) : V3{0.06f, 0.07f, 0.11f};
        if (caja(80, 150, 460, 174)) fondo = {0.85f, 0.20f, 0.18f};
    }
    if (letra(p, {80, 80}, 6, 11, 5)) fondo = {0.96f, 0.96f, 0.92f};
    if (letra(p, {1480, 980}, 5, 12, 6)) fondo = {0.98f, 0.86f, 0.35f};
    float dx = p.x - 960, dy = p.y - 540, r = std::sqrt(dx * dx + dy * dy);
    if ((r > 14 && r < 18) || r < 2.5f) fondo = {1, 1, 1};
    return fondo;
}

V3 capas(V2 p, float t) {
    V3 c = textura({p.x + 6 * t, p.y}, 1);
    struct Objeto { float x, y, r, vx, vy; } const o[] = {
        {420, 380, 150, 18, 5}, {1300, 300, 110, -22, 8}, {900, 760, 190, 30, -6}, {1600, 800, 90, -9, -16}, {250, 860, 70, 12, -20}};
    uint32_t s = 20;
    for (auto& k : o) {
        float x = p.x - k.x - k.vx * t, y = p.y - k.y - k.vy * t;
        bool dentro = (s & 1) ? std::max(std::fabs(x), std::fabs(y)) < k.r : x * x + y * y < k.r * k.r;
        if (dentro) c = textura({x + 1000, y + 1000}, s);
        s++;
    }
    return c;
}

// Trazado de rayos sencillo: suelo, columnas y esferas desde una camara que
// avanza y gira. Da perspectiva, oclusiones y movimiento distinto por pixel.
V3 tresD(V2 p, float t, float avance, float giro) {
    V3 o{0.25f * std::sin(t * 0.21f), 1.7f, t * avance};
    float a = 0.15f + t * giro, sa = std::sin(a), ca = std::cos(a);
    V3 d = norm({(p.x - 960) / 1000, (500 - p.y) / 1000, 1});
    d = {d.x * ca + d.z * sa, d.y, d.z * ca - d.x * sa};
    const V3 cielo = mix({0.75f, 0.83f, 0.92f}, {0.22f, 0.42f, 0.75f}, sat(d.y * 2.2f));
    const V3 luz = norm({0.5f, 0.8f, -0.4f});
    float mejor = 90;
    V3 color = mix(cielo, {0.95f, 0.95f, 0.97f}, sat(fbm({d.x / (d.y + 0.25f) * 3, d.z / (d.y + 0.25f) * 3}, 70) * 3 - 1.5f) * sat(d.y * 6));
    if (d.y < -1e-4f) {
        float k = -o.y / d.y;
        if (k < mejor) {
            mejor = k;
            V3 q = o + d * k;
            color = textura({q.x * 130, q.z * 130}, 3) * 0.9f;
        }
    }
    int base = int(std::floor(o.z / 5));
    for (int i = base - 1; i < base + 16; i++)
        for (int lado = -2; lado <= 2; lado++) {
            float cx = lado * 5.0f + 2.2f + azar(i, lado, 31) * 1.5f, cz = i * 5.0f + azar(i, lado, 32) * 2;
            if (azar(i, lado, 33) < 0.5f) {
                float r = 0.35f + 0.3f * azar(i, lado, 34);
                float A = d.x * d.x + d.z * d.z, B = (o.x - cx) * d.x + (o.z - cz) * d.z;
                float C = (o.x - cx) * (o.x - cx) + (o.z - cz) * (o.z - cz) - r * r, D = B * B - A * C;
                if (D < 0) continue;
                float k = (-B - std::sqrt(D)) / A;
                V3 q = o + d * k;
                if (k < 0.05f || k >= mejor || q.y < 0 || q.y > 4.5f) continue;
                mejor = k;
                V3 n{(q.x - cx) / r, 0, (q.z - cz) / r};
                color = textura({std::atan2(n.x, n.z) * r * 200, q.y * 200}, uint32_t(40 + (i + lado) % 5)) * (0.35f + 0.75f * sat(dot(n, luz)));
            } else {
                float r = 0.6f + 0.6f * azar(i, lado, 35);
                V3 e = o - V3{cx, r, cz};
                float B = dot(e, d), D = B * B - dot(e, e) + r * r;
                if (D < 0) continue;
                float k = -B - std::sqrt(D);
                if (k < 0.05f || k >= mejor) continue;
                mejor = k;
                V3 n = (e + d * k) * (1 / r);
                color = textura({std::atan2(n.x, n.z) * 120, n.y * 150}, uint32_t(50 + (i + lado) % 5)) * (0.35f + 0.75f * sat(dot(n, luz)));
            }
        }
    return mix(color, {0.75f, 0.83f, 0.92f}, sat(mejor / 90) * (mejor < 90 ? 1.0f : 0.0f));
}

V3 muestra(const std::string& e, V2 p, float t) {
    if (e == "quieta") return interfaz(p, textura(p, 1), true);
    if (e == "paneo-lento") return textura({p.x + 3.3f * t, p.y + 1.7f * t}, 1);
    if (e == "paneo-rapido") return textura({p.x + 62 * t, p.y - 14 * t}, 1);
    if (e == "zoom") {
        float k = std::pow(0.97f, t);
        return textura({960 + (p.x - 960) * k, 540 + (p.y - 540) * k}, 1);
    }
    if (e == "giro") {
        float a = 0.035f * t, c = std::cos(a), s = std::sin(a), x = p.x - 960, y = p.y - 540;
        return textura({c * x - s * y, s * x + c * y}, 1);
    }
    if (e == "capas") return capas(p, t);
    if (e == "interfaz") return interfaz(p, textura({p.x + 24 * t, p.y + 3 * t}, 1), false);
    if (e == "interfaz-translucida") return interfaz(p, textura({p.x + 24 * t, p.y + 3 * t}, 1), true);
    if (e == "reja") {
        float x = p.x + 11 * t;
        if (x - 48 * std::floor(x / 48) < 9) return {0.13f, 0.12f, 0.12f};
        return textura({p.x + 4 * t, p.y}, 1);
    }
    if (e == "cables") {
        V3 c = textura({p.x + 4 * t, p.y}, 1);
        for (int i = 0; i < 5; i++) {
            float x = p.x - 260 - i * 350.0f + 15 * t - (p.y - 540) * (0.12f * (i - 2)), g = 1.5f + i;
            if (std::fabs(x) < g) c = {0.12f, 0.10f, 0.09f};
        }
        return c;
    }
    if (e == "particulas") {
        V3 c = textura({p.x + 8 * t, p.y}, 1);
        for (int i = 0; i < 60; i++) {
            float x = p.x - azar(i, 0, 80) * 1920 - (azar(i, 1, 80) - 0.5f) * 50 * t;
            float y = p.y - azar(i, 2, 80) * 1080 + (8 + 26 * azar(i, 3, 80)) * t, r = 12 + 34 * azar(i, 4, 80);
            float f = sat(1 - (x * x + y * y) / (r * r));
            c = c + V3{0.95f, 0.55f, 0.2f} * (f * f * 0.7f);
        }
        return c;
    }
    if (e == "destello") return textura({p.x + 10 * t, p.y}, 1) * (1 + 0.25f * t);
    if (e == "camara-3d") return tresD(p, t, 0.09f, 0.004f);
    if (e == "camara-3d-giro") return tresD(p, t, 0.05f, 0.035f);
    if (e == "corte") return t < 0.75f ? tresD(p, t, 0.09f, 0.004f) : textura({p.x + 6 * t, p.y + 300}, 7);
    if (e == "corte-similar") return t < 0.75f ? tresD(p, t, 0.09f, 0.004f) : tresD(p, t + 400, 0.09f, 0.004f);
    return {1, 0, 1};
}
}  // namespace

const std::vector<Escena>& escenas() {
    static const std::vector<Escena> e = {
        {"quieta", "Nada se mueve; debe salir identica"},
        {"paneo-lento", "Camara lateral, 3,7 px por fotograma"},
        {"paneo-rapido", "Camara lateral, 64 px por fotograma"},
        {"zoom", "Avance de camara plano, 3 % por fotograma"},
        {"giro", "Giro de 2 grados por fotograma"},
        {"capas", "Cinco objetos que se tapan entre si"},
        {"interfaz", "Interfaz opaca fija sobre fondo a 24 px"},
        {"interfaz-translucida", "Panel semitransparente sobre fondo a 24 px"},
        {"reja", "Barrotes repetidos a distinta velocidad que el fondo", false, true},
        {"cables", "Cinco cables de 3 a 11 px a distinta velocidad que el fondo"},
        {"particulas", "60 chispas transparentes a velocidades distintas"},
        {"destello", "Paneo con subida de brillo del 25 %"},
        {"camara-3d", "Primera persona avanzando"},
        {"camara-3d-giro", "Primera persona girando rapido (unos 35 px)"},
        {"corte", "Cambio a un plano totalmente distinto", true},
        {"corte-similar", "Cambio a otro punto del mismo mundo", true},
    };
    return e;
}

Imagen dibujar(const std::string& e, uint32_t ancho, uint32_t alto, double t) {
    Imagen r(ancho, alto);
    const float k = 1920.0f / float(ancho);
    std::atomic<uint32_t> fila{0};
    auto trabajo = [&] {
        for (uint32_t y; (y = fila++) < alto;)
            for (uint32_t x = 0; x < ancho; x++) {
                V3 s{0, 0, 0};
                for (int i = 0; i < 4; i++) {  // 4 muestras por pixel
                    V3 c = muestra(e, {(x + 0.25f + 0.5f * (i & 1)) * k, (y + 0.25f + 0.5f * (i >> 1)) * k}, float(t));
                    s = s + V3{sat(c.x), sat(c.y), sat(c.z)} * 0.25f;
                }
                uint8_t* p = &r.px[(size_t(y) * ancho + x) * 4];
                p[0] = uint8_t(s.x * 255 + 0.5f); p[1] = uint8_t(s.y * 255 + 0.5f); p[2] = uint8_t(s.z * 255 + 0.5f);
            }
    };
    std::vector<std::thread> h;
    for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency()); i++) h.emplace_back(trabajo);
    for (auto& x : h) x.join();
    return r;
}
