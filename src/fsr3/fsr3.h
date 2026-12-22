// AMD FSR 3.1.4 (flujo optico + interpolacion) para juegos sin soporte.
//
// Los shaders son los de AMD, sin cambios (terceros/fidelityfx). Aqui solo esta
// lo que en el SDK hace la parte de CPU: recursos, constantes y orden de pasadas.
// Lo que daria el juego (vectores y profundidad) lo estima shaders/movimiento.comp.
#pragma once
#include "motor.h"

#include <map>
#include <vector>

namespace fg {

struct AjustesFsr3 {
    uint32_t ancho = 0, alto = 0;
    uint32_t escala = 2;            // vectores y profundidad a 1/escala de la pantalla
    enum Vectores { Vacios, Estimados } vectores = Estimados;
    bool profundidadPlana = false;  // si no: lo rapido, cerca; lo fijo, delante de todo
    float umbralQuieto = 0.004f;    // diferencia que se considera "no se mueve"
    float margenFijo = 0.1f;        // cuanto peor debe encajar el fondo para llamarlo interfaz
};

class Fsr3 final : public Motor {
public:
    ~Fsr3() override { destruir(); }
    // subgrupo: VkPhysicalDeviceSubgroupProperties::subgroupSize. AMD solo admite 32 o 64.
    bool crear(VkPhysicalDevice fisico, VkDevice dispositivo, const TablaVk& vk, uint32_t subgrupo,
               PFN_vkGetPhysicalDeviceMemoryProperties obtenerMemoria, const AjustesFsr3& ajustes);
    void destruir() override;

    void grabarInicio(VkCommandBuffer cmd) override;
    void grabarPreparar(VkCommandBuffer cmd, uint32_t hueco) override;      // flujo optico
    void grabarInterpolar(VkCommandBuffer cmd, uint32_t huecoActual) override;
    // FSR 3 no usa su flujo hasta 10 fotogramas despues de un corte. Para medir
    // un par suelto se le dice que ya lleva muchos.
    void grabarContadorEnMarcha(VkCommandBuffer cmd);

    VkImage entrada(uint32_t h) const override { return imagenes_[color_[h]].imagen; }
    VkImage salida() const override { return imagenes_[salida_].imagen; }
    VkImage corte() const override { return imagenes_[corte_].imagen; }
    uint32_t anchoCorte() const override { return 2; }
    bool leerCorte(const void* b, float& medida) const override;
    bool leerRepetido(const void* b) const override;
    void grabarReanudar(VkCommandBuffer cmd) override;
    VkDeviceSize memoria() const override { return bytes_; }

private:
    struct Imagen {
        VkImage imagen = VK_NULL_HANDLE;
        VkFormat formato{};
        VkExtent2D tam{};
        uint32_t niveles = 1;
        std::vector<VkImageView> vistas;  // [0] = todos los niveles; [1+i] = nivel i
    };
    struct Enlace { uint32_t punto; std::string nombre; VkDescriptorType tipo; };
    struct Tuberia {
        VkDescriptorSetLayout conjunto = VK_NULL_HANDLE;
        VkPipelineLayout diseno = VK_NULL_HANDLE;
        VkPipeline tuberia = VK_NULL_HANDLE;
        std::vector<Enlace> enlaces;
    };
    struct Parametros {
        int32_t destino[2], origen[2], padre[2];
        int32_t radio, marcas;
        float ajuste[4];
    };
    struct Paso {
        int sombreador;
        VkDescriptorSet conjunto;
        uint32_t grupos[3];
        uint32_t borrar;   // imagen que se pone a "lejos" antes del paso
    };
    struct Fuente { uint32_t imagen; int nivel = -1; };
    using Nombres = std::map<std::string, Fuente>;

    uint32_t nueva(uint32_t ancho, uint32_t alto, VkFormat formato, VkImageUsageFlags extra = 0, uint32_t niveles = 1);
    bool reservar(PFN_vkGetPhysicalDeviceMemoryProperties obtenerMemoria);
    bool crearTuberia(int s);
    bool paso(std::vector<Paso>& lista, int s, const Nombres& nombres, uint32_t x, uint32_t y, uint32_t z = 1,
              uint32_t constantes = 0, uint32_t piramide = 0, uint32_t borrar = ~0u);
    void grabar(VkCommandBuffer cmd, const std::vector<Paso>& lista);
    void constantes();

    TablaVk vk_{};
    VkPhysicalDevice fisico_ = VK_NULL_HANDLE;
    VkDevice dispositivo_ = VK_NULL_HANDLE;
    AjustesFsr3 a_{};
    VkExtent2D render_{};
    VkDeviceSize bytes_ = 0;
    std::vector<Imagen> imagenes_;
    std::vector<Tuberia> tuberias_;
    uint32_t color_[2]{}, salida_ = 0, corte_ = 0;
    VkDeviceMemory memoria_ = VK_NULL_HANDLE, memoriaBufer_ = VK_NULL_HANDLE;
    VkBuffer bufer_ = VK_NULL_HANDLE;     // constantes y contadores
    uint8_t* datos_ = nullptr;
    VkSampler muestreador_ = VK_NULL_HANDLE;
    VkDescriptorPool reserva_ = VK_NULL_HANDLE;
    Parametros mov_{};
    std::vector<Paso> flujo_[2], interpolar_[2];
};
}  // namespace fg
