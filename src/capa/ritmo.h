// Decide cuando generar y cuanto debe esperar el juego. Sin Vulkan y sin reloj
// propio, para poder probarlo con tiempos inventados.
//
// La pantalla muestra una imagen por refresco, en orden. Si el juego entrega mas
// de las que caben, se forma cola y cada imagen llega mas tarde. Por eso se le
// frena un poco por debajo: a medio refresco si se genera, a uno si no.
#pragma once
#include <algorithm>
#include <cstdint>

namespace capa {

class Ritmo {
public:
    enum Regla { Siempre, Auto, Turnos };
    static constexpr double kHolgura = 1.005;    // cuanto por debajo del refresco
    static constexpr double kBasta = 0.75;       // con esta parte de los Hz no hace falta generar
    static constexpr double kMinimo = 30;        // por debajo, las imagenes distan demasiado
    static constexpr int64_t kSeg = 1'000'000'000;

    Ritmo(Regla regla = Siempre, double hz = 0, int64_t turno = 10 * kSeg) : regla_(regla), hz_(hz), turno_(turno) {
        generando_ = regla != Auto;
    }
    double hz() const { return hz_; }
    bool generando() const { return generando_; }

    // Al empezar a presentar el fotograma t. Devuelve si toca generar.
    bool decidir(int64_t t) {
        if (!inicio_) inicio_ = ventana_ = t;
        if (regla_ == Turnos) generando_ = ((t - inicio_) / turno_) % 2 == 0;
        if (regla_ == Auto) automatico(t);
        ++fotogramas_;
        return generando_;
    }

    // Despues de presentar, en t. Devuelve los nanosegundos que debe esperar el juego.
    int64_t espera(int64_t t) {
        if (hz_ <= 0) return 0;
        const int64_t paso = int64_t((generando_ ? 2 : 1) * kHolgura * double(kSeg) / hz_);
        // Un fotograma tarde no se recupera corriendo: eso volveria a formar cola.
        siguiente_ = std::max(t, (siguiente_ ? std::min(siguiente_, t) : t) + paso);
        const int64_t e = siguiente_ - t;
        espera_ += e;
        return e;
    }

    // Cuando se vera una imagen lista en t, contando la cola. Es un calculo, no una medida.
    int64_t enPantalla(int64_t listo) {
        const int64_t refresco = hz_ > 0 ? int64_t(double(kSeg) / hz_) : 0;
        return pantalla_ = std::max(pantalla_ + refresco, listo);
    }

private:
    void automatico(int64_t t) {
        if (hz_ < 90) { generando_ = false; return; }  // a 60 Hz habria que bajar el juego a 30
        if (t - ventana_ < kSeg) return;
        const double seg = double(t - ventana_) / 1e9, fps = fotogramas_ / seg;
        const double libre = double(espera_) / double(t - ventana_);
        if (!generando_) {
            if (fps >= kBasta * hz_) pausa_ = 10 * kSeg;
            else if (fps >= kMinimo) {
                generando_ = true;
                sondeo_ = t + pausa_;
                pausa_ = std::min<int64_t>(2 * pausa_, 60 * kSeg);
            }
        } else if (fps < kMinimo * 0.8) generando_ = false;
        // Si pasa medio tiempo esperando, quiza ya llegue solo: se comprueba un segundo sin generar.
        else if (libre > 0.5 && t >= sondeo_) generando_ = false;
        ventana_ = t;
        fotogramas_ = 0;
        espera_ = 0;
    }

    Regla regla_;
    double hz_;
    int64_t turno_, inicio_ = 0, ventana_ = 0, siguiente_ = 0, pantalla_ = 0, espera_ = 0;
    int64_t sondeo_ = 0, pausa_ = 10 * kSeg;
    uint32_t fotogramas_ = 0;
    bool generando_;
};

}  // namespace capa
