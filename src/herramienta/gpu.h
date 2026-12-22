#pragma once
#include <string>
#include <vector>

#include "imagen.h"
#include "interpolador.h"

struct Tiempos { std::vector<double> gpuMs, paredMs; };

// Contexto de Vulkan minimo, sin ventana, para medir el interpolador.
class Gpu {
public:
    ~Gpu();
    bool iniciar(const fg::Ajustes& ajustes, bool validacion);
    bool interpolar(const Imagen& a, const Imagen& b, Imagen& salida, bool* corte = nullptr, float* medida = nullptr);
    // Repite el trabajo de un fotograma real (preparar + interpolar). Con
    // fps > 0 espera entre envios, como haria un juego a esa velocidad.
    bool medir(int vueltas, double fps, Tiempos& t);

    std::string nombre, controlador, error;
    uint32_t mensajesValidacion = 0;
    bool sinVulkan = false;
    fg::Interpolador interpolador;

private:
    bool mal(const std::string& m) { error = m; return false; }
    bool enviar();
    bool empezar();

    void* biblioteca_ = nullptr;
    PFN_vkGetInstanceProcAddr gipa_ = nullptr;
    VkInstance instancia_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT mensajero_ = VK_NULL_HANDLE;
    VkPhysicalDevice fisico_ = VK_NULL_HANDLE;
    VkDevice dispositivo_ = VK_NULL_HANDLE;
    VkQueue cola_ = VK_NULL_HANDLE;
    VkCommandPool reserva_ = VK_NULL_HANDLE;
    VkCommandBuffer cmd_ = VK_NULL_HANDLE;
    VkFence valla_ = VK_NULL_HANDLE;
    VkQueryPool consultas_ = VK_NULL_HANDLE;
    VkBuffer bufer_ = VK_NULL_HANDLE;
    VkDeviceMemory memoria_ = VK_NULL_HANDLE;
    uint8_t* datos_ = nullptr;
    double nsPorTic_ = 0;
    fg::Ajustes ajustes_;
    struct Tabla;
    Tabla* f_ = nullptr;
};
