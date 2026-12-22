// Lo que comparten la capa y el generador: registro, tablas de funciones y utilidades.
#pragma once
#include <vulkan/vk_layer.h>
#include <vulkan/vulkan.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace capa {

constexpr int64_t kSegundo = 1'000'000'000;

inline int64_t ahora() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

// ---------------------------------------------------------------- registro

inline std::mutex g_cerrojoRegistro;
inline struct Archivo {
    FILE* f = nullptr;
    ~Archivo() { if (f) fclose(f); }
} g_registro;

inline std::string entorno(const char* n) {
#ifdef _WIN32
    char b[512];
    const DWORD k = GetEnvironmentVariableA(n, b, sizeof b);
    return k && k < sizeof b ? std::string(b, k) : std::string();
#else
    const char* v = getenv(n);
    return v ? v : "";
#endif
}

inline void abrirRegistro() {
    std::lock_guard l(g_cerrojoRegistro);
    if (g_registro.f) return;
#ifdef _WIN32
    wchar_t b[1024];
    const DWORD k = GetEnvironmentVariableW(L"ENTRELUZ_REGISTRO", b, 1024);
    if (k && k < 1024) g_registro.f = _wfopen(b, L"ab");
#else
    const std::string r = entorno("ENTRELUZ_REGISTRO");
    if (!r.empty()) g_registro.f = fopen(r.c_str(), "ab");
#endif
}

inline void anotar(const char* formato, ...) {
    std::lock_guard l(g_cerrojoRegistro);
    if (!g_registro.f) return;
    va_list a;
    va_start(a, formato);
    vfprintf(g_registro.f, formato, a);
    va_end(a);
    fputc('\n', g_registro.f);
    fflush(g_registro.f);
}

// ---------------------------------------------------------------- tablas

// La primera palabra de cada objeto despachable identifica su instancia o dispositivo.
template <class T> void* clave(T h) { return *reinterpret_cast<void**>(h); }

struct Instancia {
    VkInstance h = VK_NULL_HANDLE;
    PFN_vkGetInstanceProcAddr gipa = nullptr;
    PFN_vkDestroyInstance destruir = nullptr;
    PFN_vkGetPhysicalDeviceProperties propiedades = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties memoria = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties familias = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR superficie = nullptr;
    // Solo para generar. Pueden faltar si el juego pide Vulkan 1.0.
    PFN_vkGetPhysicalDeviceProperties2 propiedades2 = nullptr;
    PFN_vkGetPhysicalDeviceFeatures2 funciones2 = nullptr;
    PFN_vkEnumerateDeviceExtensionProperties extensiones = nullptr;
};

#define FUNCIONES(X)                                                                              \
    X(DestroyDevice) X(GetDeviceQueue) X(CreateSwapchainKHR) X(DestroySwapchainKHR)               \
    X(GetSwapchainImagesKHR) X(QueuePresentKHR) X(AcquireNextImageKHR)                            \
    X(QueueSubmit) X(CreateImage) X(DestroyImage) X(GetImageMemoryRequirements)                   \
    X(BindImageMemory) X(AllocateMemory) X(FreeMemory) X(MapMemory) X(CreateBuffer)               \
    X(DestroyBuffer) X(GetBufferMemoryRequirements) X(BindBufferMemory) X(CreateCommandPool)      \
    X(DestroyCommandPool) X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer)     \
    X(CmdPipelineBarrier) X(CmdCopyImage) X(CmdCopyImageToBuffer) X(CmdCopyBufferToImage) X(CmdResetQueryPool)            \
    X(CmdWriteTimestamp) X(CreateQueryPool) X(DestroyQueryPool) X(GetQueryPoolResults)            \
    X(CreateFence) X(DestroyFence) X(ResetFences) X(WaitForFences) X(CreateSemaphore)             \
    X(DestroySemaphore)

struct Dispositivo {
    VkDevice h = VK_NULL_HANDLE;
    VkPhysicalDevice fisico = VK_NULL_HANDLE;
    std::shared_ptr<Instancia> ins;
    PFN_vkGetDeviceProcAddr gdpa = nullptr;
    PFN_vkSetDeviceLoaderData datosCargador = nullptr;
    PFN_vkGetDeviceQueue2 GetDeviceQueue2 = nullptr;
    PFN_vkAcquireNextImage2KHR AcquireNextImage2KHR = nullptr;
#define X(n) PFN_vk##n n = nullptr;
    FUNCIONES(X)
#undef X
    VkPhysicalDeviceMemoryProperties memoria{};
    std::vector<VkQueueFamilyProperties> familias;
    float periodo = 0;
    bool completo = false;  // estan todas las funciones que usa la copia
    std::shared_mutex cerrojo;
    std::unordered_map<VkQueue, uint32_t> colas;
    std::vector<VkSemaphore> pendientes;  // se liberan con el dispositivo
    // Que motores de generacion admite el dispositivo tal y como se creo.
    bool puedeFsr3 = false, puedePropio = false;
    uint32_t subgrupo = 0;
};

inline bool tipoMemoria(const Dispositivo& d, uint32_t bits, VkMemoryPropertyFlags p, uint32_t& salida) {
    for (uint32_t i = 0; i < d.memoria.memoryTypeCount; ++i)
        if ((bits >> i & 1) && (d.memoria.memoryTypes[i].propertyFlags & p) == p) { salida = i; return true; }
    return false;
}

inline bool ochoBits(VkFormat f) {
    return f == VK_FORMAT_B8G8R8A8_UNORM || f == VK_FORMAT_B8G8R8A8_SRGB || f == VK_FORMAT_R8G8B8A8_UNORM ||
           f == VK_FORMAT_R8G8B8A8_SRGB;
}

inline VkImageMemoryBarrier barrera(VkImage im, VkAccessFlags a, VkAccessFlags b, VkImageLayout de, VkImageLayout a2) {
    VkImageMemoryBarrier x{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    x.srcAccessMask = a;
    x.dstAccessMask = b;
    x.oldLayout = de;
    x.newLayout = a2;
    x.srcQueueFamilyIndex = x.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    x.image = im;
    x.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    return x;
}

}  // namespace capa
