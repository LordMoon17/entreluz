// Interpolador de fotogramas en compute.
//
// Uso por fotograma, siempre en la misma cola:
//   1. copiar el fotograma nuevo en entrada(hueco), con hueco = n % 2
//   2. grabarPreparar(cmd, hueco)
//   3. grabarInterpolar(cmd, hueco)  -> salida() = intermedio entre el otro y este
// Las imagenes estan siempre en VK_IMAGE_LAYOUT_GENERAL tras grabarInicio().
#pragma once
#include "tabla_vk.h"

#include <cstdint>
#include <string>
#include <vector>

namespace fg {

struct Ajustes {
    uint32_t ancho = 0, alto = 0;
    int radioGrueso = 3;            // busqueda en el nivel mas pequeno
    int radioFino = 1;              // busqueda en los demas
    float suavidad = 0.003f;        // penaliza alejarse de la prediccion
    float frenoMovimiento = 0.0003f; // entre dos vectores iguales de buenos, el corto
    float umbralQuieto = 0.004f;    // diferencia que se considera "no se mueve"
    float umbralCorte = 0.5f;       // parte de la textura sin explicar
};

class Interpolador {
public:
    ~Interpolador() { destruir(); }
    bool crear(VkPhysicalDevice fisico, VkDevice dispositivo, const TablaVk& vk,
               PFN_vkGetPhysicalDeviceMemoryProperties obtenerMemoria, const Ajustes& ajustes);
    void destruir();

    void grabarInicio(VkCommandBuffer cmd);  // una sola vez
    void grabarPreparar(VkCommandBuffer cmd, uint32_t hueco);
    void grabarInterpolar(VkCommandBuffer cmd, uint32_t huecoActual);

    VkImage entrada(uint32_t hueco) const { return imagenes_[color_[hueco]].imagen; }
    VkImage salida() const { return imagenes_[salida_].imagen; }
    VkImage corte() const { return imagenes_[corte_].imagen; }  // 1x1, rgba16f
    uint32_t niveles() const { return niveles_; }
    VkDeviceSize memoria() const { return bytes_; }
    const std::string& error() const { return error_; }

private:
    struct Imagen {
        VkImage imagen = VK_NULL_HANDLE;
        VkImageView vista = VK_NULL_HANDLE;
        VkExtent2D tam{};
    };
    struct Parametros {
        int32_t destino[2], origen[2], padre[2];
        int32_t radio, marcas;
        float ajuste[4];
    };
    struct Paso {
        VkPipeline tuberia;
        VkDescriptorSet conjunto;
        Parametros parametros;
        uint32_t gruposX, gruposY;
    };
    enum Sombreador { Luma, Reducir, Flujo, Mediana, Corte, Sintesis, NumSombreadores };

    bool fallo(const char* donde, VkResult r = VK_ERROR_UNKNOWN);
    uint32_t nueva(uint32_t ancho, uint32_t alto, VkFormat formato, VkImageUsageFlags extra = 0);
    bool reservarMemoria(PFN_vkGetPhysicalDeviceMemoryProperties obtenerMemoria);
    bool crearTuberias();
    bool paso(std::vector<Paso>& lista, Sombreador s, std::vector<uint32_t> lee, uint32_t escribe,
              VkExtent2D origen, VkExtent2D padre = {}, int radio = 0, int marcas = 0,
              float a = 0, float b = 0);
    void grabar(VkCommandBuffer cmd, const std::vector<Paso>& lista);

    TablaVk vk_{};
    VkPhysicalDevice fisico_ = VK_NULL_HANDLE;
    VkDevice dispositivo_ = VK_NULL_HANDLE;
    Ajustes ajustes_{};
    std::string error_;
    uint32_t niveles_ = 0;
    VkDeviceSize bytes_ = 0;

    std::vector<Imagen> imagenes_;
    std::vector<VkFormat> formatos_;
    uint32_t color_[2]{}, salida_ = 0, corte_ = 0;
    std::vector<uint32_t> luma_[2], flujo_, crudo_;
    VkDeviceMemory memoria_ = VK_NULL_HANDLE;
    VkSampler muestreador_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout disenoConjunto_ = VK_NULL_HANDLE;
    VkPipelineLayout disenoTuberia_ = VK_NULL_HANDLE;
    VkDescriptorPool reserva_ = VK_NULL_HANDLE;
    VkPipeline tuberias_[NumSombreadores]{};
    std::vector<Paso> preparar_[2], interpolar_[2];
};
}  // namespace fg
