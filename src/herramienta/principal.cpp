// fgtool: mide la calidad y el coste del interpolador sin ventana ni juego.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "escenas.h"
#include "gpu.h"
#include "metricas.h"

namespace {
struct Opciones {
    int vueltas = 300, pares = 3;
    double fps = 0;
    std::string carpeta, csv, solo, motor = "entreluz";
    std::vector<std::string> sueltos;
    Configuracion conf;
};

bool ajustar(Configuracion& c, const std::string& t) {
    fg::Ajustes& a = c.entreluz;
    const size_t i = t.find('=');
    if (i == std::string::npos) return false;
    const std::string k = t.substr(0, i);
    const float v = std::strtof(t.c_str() + i + 1, nullptr);
    if (k == "radioGrueso") a.radioGrueso = std::clamp(int(v), 0, 8);
    else if (k == "radioFino") a.radioFino = std::clamp(int(v), 0, 4);
    else if (k == "suavidad") a.suavidad = v;
    else if (k == "frenoMovimiento") a.frenoMovimiento = v;
    else if (k == "umbralQuieto") a.umbralQuieto = c.fsr3.umbralQuieto = v;
    else if (k == "margenFijo") c.fsr3.margenFijo = v;
    else if (k == "escala") c.fsr3.escala = uint32_t(std::clamp(int(v), 1, 4));
    else if (k == "umbralCorte") a.umbralCorte = v;
    else return false;
    return true;
}

bool elegirMotor(Configuracion& c, const std::string& n) {
    c.usarFsr3 = n.rfind("fsr3", 0) == 0;
    if (n == "entreluz" || n == "fsr3") return true;
    if (n == "fsr3-completo") c.fsr3.escala = 1;
    else if (n == "fsr3-plano") c.fsr3.profundidadPlana = true;
    else if (n == "fsr3-vacio") c.fsr3.vectores = fg::AjustesFsr3::Vacios, c.fsr3.profundidadPlana = true;
    else return false;
    return true;
}

bool guardar(const std::string& ruta, const Imagen& m) {
    FILE* f = std::fopen(ruta.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%u %u\n255\n", m.ancho, m.alto);
    std::vector<uint8_t> rgb;
    rgb.reserve(m.px.size() / 4 * 3);
    for (size_t i = 0; i < m.px.size(); i += 4) rgb.insert(rgb.end(), &m.px[i], &m.px[i] + 3);
    bool bien = std::fwrite(rgb.data(), 1, rgb.size(), f) == rgb.size();
    return std::fclose(f) == 0 && bien;
}

bool leer(const std::string& ruta, Imagen& m) {
    FILE* f = std::fopen(ruta.c_str(), "rb");
    if (!f) return false;
    unsigned w = 0, h = 0, maximo = 0;
    bool bien = std::fscanf(f, "P6 %u %u %u", &w, &h, &maximo) == 3 && std::fgetc(f) != EOF && maximo == 255 &&
                w >= 64 && h >= 64 && w <= 8192 && h <= 8192;
    if (bien) {
        std::vector<uint8_t> rgb(size_t(w) * h * 3);
        bien = std::fread(rgb.data(), 1, rgb.size(), f) == rgb.size();
        m = Imagen(w, h);
        for (size_t i = 0; i < size_t(w) * h; i++) std::copy_n(&rgb[i * 3], 3, &m.px[i * 4]);
    }
    std::fclose(f);
    return bien;
}

struct Notas { double psnr = 0, ssim = 0, peor = 0; };
Notas puntuar(const Imagen& a, const Imagen& ref) { return {psnr(a, ref), ssim(a, ref), psnrPeorBloque(a, ref)}; }

struct Resultado { Notas interpolado, mezcla, repetido; int cortes = 0; float medida = 0; };

bool evaluar(Gpu& g, const Escena& e, const Opciones& o, Resultado& r) {
    // En los cortes solo tiene sentido el par que cruza el cambio.
    const int pares = e.esCorte ? 1 : o.pares;
    auto sumar = [&](Notas& n, const Notas& x) { n.psnr += x.psnr / pares; n.ssim += x.ssim / pares; n.peor += x.peor / pares; };
    for (int i = 0; i < pares; i++) {
        const double t = i * 7.0;  // pares separados: contenido distinto
        Imagen a = dibujar(e.nombre, o.conf.ancho, o.conf.alto, t), b = dibujar(e.nombre, o.conf.ancho, o.conf.alto, t + 1);
        Imagen ref = dibujar(e.nombre, o.conf.ancho, o.conf.alto, t + 0.5), s;
        bool corte = false;
        float medida = 0;
        if (!g.interpolar(a, b, s, &corte, &medida)) return false;
        r.cortes += corte;
        r.medida = std::max(r.medida, medida);
        Imagen mz = mezclar(a, b);
        sumar(r.interpolado, puntuar(s, ref));
        sumar(r.mezcla, puntuar(mz, ref));
        sumar(r.repetido, puntuar(a, ref));
        if (!o.carpeta.empty() && i == 0) {
            const std::string p = o.carpeta + "/" + e.nombre;
            guardar(p + "-anterior.ppm", a); guardar(p + "-actual.ppm", b); guardar(p + "-real.ppm", ref);
            guardar(p + "-interpolado.ppm", s); guardar(p + "-mezcla.ppm", mz);
        }
    }
    return true;
}

int calidad(Gpu& g, const Opciones& o) {
    FILE* csv = o.csv.empty() ? nullptr : std::fopen(o.csv.c_str(), "w");
    if (csv) std::fprintf(csv, "escena,psnr_interpolado,psnr_mezcla,psnr_repetido,ssim_interpolado,ssim_mezcla,ssim_repetido,"
                               "peor_bloque_interpolado,peor_bloque_mezcla,cortes_detectados,medida_corte\n");
    std::printf("%-22s | %6s %6s %6s | %6s %6s %6s | %6s %6s | corte\n", "escena (PSNR|SSIM|peor)", "interp", "mezcla", "repet",
                "interp", "mezcla", "repet", "interp", "mezcla");
    for (const Escena& e : escenas()) {
        if (!o.solo.empty() && e.nombre != o.solo) continue;
        Resultado r;
        if (!evaluar(g, e, o, r)) return std::fprintf(stderr, "%s\n", g.error.c_str()), 1;
        std::printf("%-22s | %6.2f %6.2f %6.2f | %6.4f %6.4f %6.4f | %6.2f %6.2f | %d (%.3f)\n", e.nombre.c_str(),
                    r.interpolado.psnr, r.mezcla.psnr, r.repetido.psnr, r.interpolado.ssim, r.mezcla.ssim, r.repetido.ssim,
                    r.interpolado.peor, r.mezcla.peor, r.cortes, r.medida);
        if (csv) std::fprintf(csv, "%s,%.3f,%.3f,%.3f,%.5f,%.5f,%.5f,%.3f,%.3f,%d,%.4f\n", e.nombre.c_str(), r.interpolado.psnr,
                              r.mezcla.psnr, r.repetido.psnr, r.interpolado.ssim, r.mezcla.ssim, r.repetido.ssim, r.interpolado.peor,
                              r.mezcla.peor, r.cortes, r.medida);
    }
    if (csv) std::fclose(csv);
    return 0;
}

double centil(std::vector<double> v, double c) {
    if (v.empty()) return NAN;
    std::sort(v.begin(), v.end());
    return v[size_t(c * double(v.size() - 1) + 0.5)];
}

int tiempos(Gpu& g, const Opciones& o) {
    // Con imagenes vacias los atajos de los shaders darian un tiempo irreal.
    const std::string escena = o.solo.empty() ? "camara-3d-giro" : o.solo;
    Imagen nada;
    if (!g.interpolar(dibujar(escena, o.conf.ancho, o.conf.alto, 0), dibujar(escena, o.conf.ancho, o.conf.alto, 1), nada))
        return std::fprintf(stderr, "%s\n", g.error.c_str()), 1;
    Tiempos t;
    if (!g.medir(o.vueltas, o.fps, t)) return std::fprintf(stderr, "%s\n", g.error.c_str()), 1;
    std::printf("{\"motor\":\"%s\",\"gpu\":\"%s\",\"controlador\":\"%s\",\"escena\":\"%s\",\"ancho\":%u,\"alto\":%u,\"ritmo_fps\":%.0f,\"muestras\":%zu,"
                "\"gpu_ms\":{\"mediana\":%.3f,\"p95\":%.3f,\"max\":%.3f,\"preparar\":%.3f},\"pared_ms\":{\"mediana\":%.3f,\"p95\":%.3f,\"max\":%.3f},"
                "\"memoria_mib\":%.1f}\n",
                o.motor.c_str(), g.nombre.c_str(), g.controlador.c_str(), escena.c_str(), o.conf.ancho, o.conf.alto, o.fps, t.gpuMs.size(), centil(t.gpuMs, .5), centil(t.gpuMs, .95),
                centil(t.gpuMs, 1), centil(t.prepararMs, .5), centil(t.paredMs, .5), centil(t.paredMs, .95), centil(t.paredMs, 1), 
                double(g.motor->memoria()) / 1048576.0);
    return 0;
}

int fallos = 0;
void comprobar(bool bien, const std::string& que) {
    std::printf("%s %s\n", bien ? "[bien] " : "[FALLO]", que.c_str());
    fallos += !bien;
}

int probarMetricas() {
    Imagen a(128, 128), b(128, 128);
    for (size_t i = 0; i < a.px.size(); i++) a.px[i] = b.px[i] = uint8_t(i / 4 % 128 + 40);
    comprobar(psnr(a, b) == 99.0, "PSNR de imagenes identicas");
    comprobar(std::fabs(ssim(a, b) - 1) < 1e-4, "SSIM de imagenes identicas");
    for (auto& v : b.px) v = uint8_t(v + 5);
    comprobar(std::fabs(psnr(a, b) - 20 * std::log10(255.0 / 5)) < 1e-9, "PSNR con error constante de 5");
    b = a;
    b.px[0] = uint8_t(b.px[0] + 90);
    comprobar(psnrPeorBloque(a, b) < psnr(a, b), "el peor bloque delata un error local");
    Imagen m = mezclar(a, a);
    comprobar(psnr(m, a) == 99.0, "mezclar una imagen consigo misma");
    return fallos != 0;
}

int probar(Gpu& g, Opciones o) {
    o.pares = 1;
    for (const Escena& e : escenas()) {
        Resultado r;
        if (!evaluar(g, e, o, r)) return std::fprintf(stderr, "%s\n", g.error.c_str()), 1;
        char d[128];
        std::snprintf(d, sizeof d, " (%.2f dB; mezcla %.2f; corte %.3f)", r.interpolado.psnr, r.mezcla.psnr, r.medida);
        // Limites conocidos de cada motor: se informan, pero no son un fallo nuevo.
        const bool limite = o.conf.usarFsr3 ? e.nombre == "destello" : e.limiteConocido;
        if (limite) {
            std::printf("[limite] %s: fallo conocido, ver docs/resultados.md%s\n", e.nombre.c_str(), d);
            continue;
        }
        if (e.esCorte) {
            comprobar(r.cortes == 1, e.nombre + ": corte detectado" + d);
            continue;
        }
        comprobar(r.cortes == 0, e.nombre + ": sin falso corte" + d);
        if (e.nombre == "quieta") comprobar(r.interpolado.psnr == 99.0, "quieta: salida identica");
        else comprobar(r.interpolado.psnr > r.mezcla.psnr && r.interpolado.psnr > r.repetido.psnr, e.nombre + ": mejor que mezclar y que repetir");
    }
    Imagen a = dibujar("camara-3d", o.conf.ancho, o.conf.alto, 0), b = dibujar("camara-3d", o.conf.ancho, o.conf.alto, 1), s1, s2;
    comprobar(g.interpolar(a, b, s1) && g.interpolar(a, b, s2) && s1.px == s2.px, "dos pasadas dan el mismo resultado");
    if (o.conf.validacion) comprobar(g.mensajesValidacion == 0, "sin avisos de la capa de validacion de Vulkan");
    return fallos != 0;
}

int ayuda() {
    std::puts("fgtool <orden> [opciones]\n"
              "  calidad          PSNR y SSIM de cada escena frente al fotograma real\n"
              "  tiempos          coste de GPU por fotograma generado, en JSON\n"
              "  probar           pruebas automaticas (codigo 77 si no hay Vulkan)\n"
              "  probar-metricas  pruebas que no necesitan GPU\n"
              "  interpolar A.ppm B.ppm SALIDA.ppm [REAL.ppm]\n"
              "  dibujar ESCENA T SALIDA.ppm\n"
              "opciones: --tam 1920x1080  --pares N  --escena NOMBRE  --guardar CARPETA  --csv ARCHIVO\n"
              "          --vueltas N  --fps N (ritmo de juego simulado)  --validacion\n"
              "          --motor entreluz        algoritmo propio\n"
              "                  fsr3            AMD FSR 3 con vectores y profundidad estimados a media resolucion\n"
              "                  fsr3-completo   igual, a resolucion completa\n"
              "                  fsr3-plano      sin estimar la profundidad\n"
              "                  fsr3-vacio      sin estimar nada (referencia)\n"
              "          --ajuste nombre=valor (campos de fg::Ajustes; en fsr3: escala, margenFijo, umbralQuieto)");
    return 2;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return ayuda();
    const std::string orden = argv[1];
    Opciones o;
    if (orden == "probar") o.conf.ancho = 960, o.conf.alto = 540;
    for (int i = 2; i < argc; i++) {
        std::string k = argv[i];
        auto valor = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        if (k == "--tam") { if (std::sscanf(valor(), "%ux%u", &o.conf.ancho, &o.conf.alto) != 2) return ayuda(); }
        else if (k == "--pares") o.pares = std::max(1, std::atoi(valor()));
        else if (k == "--vueltas") o.vueltas = std::max(1, std::atoi(valor()));
        else if (k == "--fps") o.fps = std::atof(valor());
        else if (k == "--escena") o.solo = valor();
        else if (k == "--motor") { if (!elegirMotor(o.conf, o.motor = valor())) return ayuda(); }
        else if (k == "--guardar") o.carpeta = valor();
        else if (k == "--csv") o.csv = valor();
        else if (k == "--ajuste") { if (!ajustar(o.conf, valor())) return ayuda(); }
        else if (k == "--validacion") o.conf.validacion = true;
        else if (k.rfind("--", 0) == 0) return ayuda();
        else o.sueltos.push_back(k);
    }
    if (orden == "probar-metricas") return probarMetricas();
    if (orden == "dibujar") {
        if (o.sueltos.size() != 3) return ayuda();
        return !guardar(o.sueltos[2], dibujar(o.sueltos[0], o.conf.ancho, o.conf.alto, std::atof(o.sueltos[1].c_str())));
    }
    Imagen a, b;
    if (orden == "interpolar") {
        if (o.sueltos.size() < 3) return ayuda();
        if (!leer(o.sueltos[0], a) || !leer(o.sueltos[1], b)) return std::fprintf(stderr, "no se pueden leer las imagenes\n"), 1;
        o.conf.ancho = a.ancho; o.conf.alto = a.alto;
    }
    if (orden != "calidad" && orden != "tiempos" && orden != "probar" && orden != "interpolar") return ayuda();

    Gpu g;
    if (!g.iniciar(o.conf)) {
        std::fprintf(stderr, "Vulkan: %s\n", g.error.c_str());
        // 77 = prueba omitida. Si se pidio validar, no poder hacerlo es un fallo.
        return g.sinVulkan && orden == "probar" && !o.conf.validacion ? 77 : 1;
    }
    std::fprintf(stderr, "%s | %s | %s | %ux%u\n", o.motor.c_str(), g.nombre.c_str(), g.controlador.c_str(), o.conf.ancho, o.conf.alto);
    if (orden == "calidad") return calidad(g, o);
    if (orden == "tiempos") return tiempos(g, o);
    if (orden == "probar") return probar(g, o);
    Imagen s, real;
    bool corte = false;
    if (!g.interpolar(a, b, s, &corte)) return std::fprintf(stderr, "%s\n", g.error.c_str()), 1;
    if (corte) std::puts("corte de escena: se repite el fotograma anterior");
    if (!guardar(o.sueltos[2], s)) return std::fprintf(stderr, "no se puede escribir\n"), 1;
    if (o.sueltos.size() > 3 && leer(o.sueltos[3], real) && real.ancho == s.ancho && real.alto == s.alto) {
        Notas x = puntuar(s, real), m = puntuar(mezclar(a, b), real);
        std::printf("interpolado %.2f dB / %.4f   mezcla %.2f dB / %.4f\n", x.psnr, x.ssim, m.psnr, m.ssim);
    }
    return 0;
}
