// Genera el fotograma intermedio dentro del juego y lo presenta antes del real.
//
// Todo ocurre en la llamada a presentar del juego, en su cola y en su hilo: no
// hace falta sincronizar nada mas. La cadena esta en modo FIFO, asi que la
// pantalla separa un refresco cada imagen sin que la capa tenga que esperar.
#pragma once
#include "comun.h"
#include "motor.h"

#include <thread>

namespace capa {

struct MedidasGenerador {
    uint32_t generados = 0, omitidos = 0, cortes = 0, repetidos = 0, muestras = 0;
    double gpu = 0;             // ms sumados de copia + interpolacion
    int64_t imagenTotal = 0, imagenMax = 0;  // espera por una imagen libre para el intermedio
    int color[3] = {-1, -1, -1};             // centro del fotograma generado
};

class Generador {
public:
    static constexpr uint32_t kImagenesExtra = 2;  // una para el intermedio y otra de margen

    // Crea el motor antes que la cadena: si no se puede, el juego recibe la suya intacta.
    static std::unique_ptr<Generador> crear(std::shared_ptr<Dispositivo> d, VkExtent2D tam, VkFormat formato);
    bool conectar(VkSwapchainKHR cadena);
    ~Generador();

    // Devuelve el semaforo que debe esperar la presentacion del fotograma real, o
    // nulo si hay que presentar exactamente lo que pidio el juego.
    VkSemaphore fotograma(VkQueue cola, const VkPresentInfoKHR& p, bool marca, int64_t t);
    void pausar() { historia_ = ultimoGenerado_ = false; }  // el siguiente fotograma no tendra con quien interpolar
    void abandonar() { activo_ = historia_ = ultimoGenerado_ = false; }
    bool activo() const { return activo_; }
    bool ultimoGenerado() const { return ultimoGenerado_; }
    double gpuMedia() const { return gpuMedia_; }  // ms, media movil
    const char* motor() const { return nombreMotor_; }
    MedidasGenerador tomar() { MedidasGenerador m = medidas_; medidas_ = {}; return m; }

private:
    struct Envio {
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkFence valla = VK_NULL_HANDLE;
        VkSemaphore adquirida = VK_NULL_HANDLE;
        bool enviado = false, medido = false, conIntermedio = false;
    };
    Generador() = default;
    bool apagar(const char* motivo, VkResult r);  // siempre false
    bool crearMotor();
    bool prepararOrdenes(uint32_t familia);
    bool bufer(VkDeviceSize bytes, VkBufferUsageFlags uso, VkBuffer& b, VkDeviceMemory& m, uint8_t*& p);
    void recoger(Envio& e, uint32_t k);
    void grabar(const Envio& e, uint32_t k, uint32_t real, uint32_t intermedia, bool marca, bool captura);
    void guardarCaptura();

    std::shared_ptr<Dispositivo> d_;
    fg::TablaVk vk_{};
    std::unique_ptr<fg::Motor> motor_;
    const char* nombreMotor_ = "";
    VkSwapchainKHR cadena_ = VK_NULL_HANDLE;
    VkExtent2D tam_{};
    VkFormat formato_{};
    std::vector<VkImage> imagenes_;
    std::vector<VkSemaphore> listas_;  // una por imagen de la cadena
    std::vector<Envio> envios_;
    VkCommandPool reserva_ = VK_NULL_HANDLE;
    VkQueryPool tiempos_ = VK_NULL_HANDLE;
    VkBuffer datos_ = VK_NULL_HANDLE, captura_ = VK_NULL_HANDLE;
    VkDeviceMemory memDatos_ = VK_NULL_HANDLE, memCaptura_ = VK_NULL_HANDLE;
    uint8_t *pDatos_ = nullptr, *pCaptura_ = nullptr;
    uint32_t familia_ = UINT32_MAX, hueco_ = 0;
    uint64_t numero_ = 0;
    uint32_t seguidos_ = 0;  // intermedios desde la ultima pausa
    bool activo_ = false, iniciado_ = false, historia_ = false, ultimoGenerado_ = false, reloj_ = false;
    double gpuMedia_ = 0;
    std::vector<VkSemaphore> esperar_;
    std::vector<VkPipelineStageFlags> etapas_;
    MedidasGenerador medidas_;
    // Capturas opcionales para revisar la calidad con imagenes del juego
    std::string carpeta_;
    std::thread escritor_;
    std::atomic<bool> escribiendo_{false};
    int capturas_ = 0, envioCaptura_ = -1;
    int64_t proximaCaptura_ = 0, entreCapturas_ = 61 * kSegundo;  // sin coincidir con los turnos de 10 s
};

}  // namespace capa
