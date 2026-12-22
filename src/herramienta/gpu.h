#pragma once
#include <string>
#include <vector>

#include "fsr3.h"
#include "imagen.h"
#include "interpolador.h"

struct Configuracion {
    uint32_t ancho = 1920, alto = 1080;
    bool usarFsr3 = false;
    fg::Ajustes entreluz;
    fg::AjustesFsr3 fsr3;
    bool validacion = false;
};

struct Tiempos { std::vector<double> gpuMs, prepararMs, paredMs; };

// Contexto de Vulkan minimo, sin ventana, para medir los motores.
class Gpu {
public:
    ~Gpu();
    bool iniciar(const Configuracion& c);
    bool interpolar(const Imagen& a, const Imagen& b, Imagen& salida, bool* corte = nullptr, float* medida = nullptr);
    // Repite el trabajo de un fotograma real (preparar + interpolar). Con
    // fps > 0 espera entre envios, como haria un juego a esa velocidad.
    bool medir(int vueltas, double fps, Tiempos& t);

    std::string nombre, controlador, error;
    uint32_t mensajesValidacion = 0;
    bool sinVulkan = false, lecturaSegura = false;
    fg::Motor* motor = nullptr;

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
    uint32_t ancho_ = 0, alto_ = 0;
    fg::Interpolador interpolador_;
    fg::Fsr3 fsr3_;
    struct Tabla;
    Tabla* f_ = nullptr;
};
