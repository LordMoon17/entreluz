// Lo que tienen en comun los motores que se comparan en el banco de pruebas.
#pragma once
#include "tabla_vk.h"

#include <cstdint>
#include <string>

namespace fg {
class Motor {
public:
    virtual ~Motor() = default;
    virtual void grabarInicio(VkCommandBuffer cmd) = 0;  // una sola vez
    virtual void grabarPreparar(VkCommandBuffer cmd, uint32_t hueco) = 0;
    virtual void grabarInterpolar(VkCommandBuffer cmd, uint32_t huecoActual) = 0;
    // Tras preparar el primer fotograma despues de una pausa: que la diferencia con el
    // anterior, ya viejo, no cuente como corte de escena.
    virtual void grabarReanudar(VkCommandBuffer) {}
    virtual VkImage entrada(uint32_t hueco) const = 0;
    virtual VkImage salida() const = 0;
    virtual VkImage corte() const = 0;  // 8 bytes utiles; cada motor los interpreta
    virtual uint32_t anchoCorte() const { return 1; }  // pixeles que hay que copiar
    virtual bool leerCorte(const void* ochoBytes, float& medida) const = 0;
    // Si el motor repitio un fotograma real en vez de interpolar
    virtual bool leerRepetido(const void* ochoBytes) const { float m; return leerCorte(ochoBytes, m); }
    virtual VkDeviceSize memoria() const = 0;
    virtual void destruir() = 0;
    const std::string& error() const { return error_; }

protected:
    bool fallo(const std::string& donde, VkResult r = VK_ERROR_UNKNOWN) {
        error_ = donde + " (VkResult " + std::to_string(int(r)) + ")";
        return false;
    }
    std::string error_;
};
}  // namespace fg
