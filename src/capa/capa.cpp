// Capa de Vulkan de Entreluz, etapa "de paso": se carga en el juego, mide el
// ritmo de los fotogramas y, si se pide, copia cada uno. NO interpola.
//
// Regla principal: ante cualquier error, la llamada del juego pasa sin cambios
// y la copia se apaga hasta que el juego cree otra cadena de imagenes.
//
// Variables de entorno:
//   ENTRELUZ_MODO      no | paso (por defecto) | copia | alterna (10 s si, 10 s no)
//   ENTRELUZ_REGISTRO  archivo .tsv donde anotar una linea por segundo
//   ENTRELUZ_TURNO_MS  duracion de cada tramo de "alterna"; 10000 por defecto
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
#define EXPORTAR extern "C" __declspec(dllexport)
#else
#define EXPORTAR extern "C" __attribute__((visibility("default")))
#endif

namespace {

enum class Modo { No, Paso, Copia, Alterna };
constexpr int64_t kSegundo = 1'000'000'000;
constexpr uint64_t kEsperaCopia = 5'000'000;    // 5 ms como mucho; si no, se omite
constexpr uint32_t kCadaMuestra = 30;           // un fotograma de cada 30 se cronometra
constexpr uint32_t kLado = 32;                  // muestra central de 32x32 pixeles

int64_t ahora() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

// ---------------------------------------------------------------- registro

std::mutex g_cerrojoRegistro;
struct Archivo {
    FILE* f = nullptr;
    ~Archivo() { if (f) fclose(f); }
} g_registro;
std::atomic<Modo> g_modo{Modo::Paso};
std::atomic<int64_t> g_turno{10 * kSegundo};  // duracion de cada tramo en "alterna"

std::string entorno(const char* n) {
#ifdef _WIN32
    char b[512];
    const DWORD k = GetEnvironmentVariableA(n, b, sizeof b);
    return k && k < sizeof b ? std::string(b, k) : std::string();
#else
    const char* v = getenv(n);
    return v ? v : "";
#endif
}

void abrirRegistro() {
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

void anotar(const char* formato, ...) {
    std::lock_guard l(g_cerrojoRegistro);
    if (!g_registro.f) return;
    va_list a;
    va_start(a, formato);
    vfprintf(g_registro.f, formato, a);
    va_end(a);
    fputc('\n', g_registro.f);
    fflush(g_registro.f);
}

const char* nombre(Modo m) {
    return m == Modo::No ? "no" : m == Modo::Paso ? "paso" : m == Modo::Copia ? "copia" : "alterna";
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
};

#define FUNCIONES(X)                                                                              \
    X(DestroyDevice) X(GetDeviceQueue) X(CreateSwapchainKHR) X(DestroySwapchainKHR)               \
    X(GetSwapchainImagesKHR) X(QueuePresentKHR) X(AcquireNextImageKHR)                            \
    X(QueueSubmit) X(CreateImage) X(DestroyImage) X(GetImageMemoryRequirements)                   \
    X(BindImageMemory) X(AllocateMemory) X(FreeMemory) X(MapMemory) X(CreateBuffer)               \
    X(DestroyBuffer) X(GetBufferMemoryRequirements) X(BindBufferMemory) X(CreateCommandPool)      \
    X(DestroyCommandPool) X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer)     \
    X(CmdPipelineBarrier) X(CmdCopyImage) X(CmdCopyImageToBuffer) X(CmdResetQueryPool)            \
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
};

struct Imagen {
    VkImage h = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence valla = VK_NULL_HANDLE;
    VkSemaphore lista = VK_NULL_HANDLE;
    bool enviada = false, medida = false;
};

struct Cadena {
    std::shared_ptr<Dispositivo> d;
    VkSwapchainKHR h = VK_NULL_HANDLE;
    VkExtent2D tam{};
    VkFormat formato{};
    // Copia
    bool copiar = false;
    uint32_t familia = UINT32_MAX;
    std::vector<Imagen> im;
    VkImage destino[2]{};
    VkDeviceMemory memDestino[2]{}, memMuestra = VK_NULL_HANDLE;
    VkBuffer muestra = VK_NULL_HANDLE;
    const uint8_t* pixeles = nullptr;
    VkCommandPool reserva = VK_NULL_HANDLE;
    VkQueryPool tiempos = VK_NULL_HANDLE;
    std::vector<VkPipelineStageFlags> etapas;
    uint64_t numero = 0;
    // Medidas del segundo actual
    int64_t inicio = 0, ventana = 0, anterior = 0;
    std::vector<float> intervalos;
    int64_t capaTotal = 0, capaMax = 0, presentarTotal = 0, presentarMax = 0;
    std::atomic<int64_t> adquirirTotal{0}, adquirirMax{0};
    uint32_t copias = 0, omitidas = 0, gpuNum = 0;
    double gpuTotal = 0;
    int color[3] = {-1, -1, -1};
    bool turnoCopia = true;
    // Toda la cadena: [0] sin copia, [1] con copia. Casillas de 0,1 ms.
    std::vector<uint32_t> histograma[2];
    uint64_t fotogramas[2]{}, totalOmitidas = 0;
    double duracion[2]{};
};

std::shared_mutex g_cerrojo;
std::unordered_map<void*, std::shared_ptr<Instancia>> g_instancias;
std::unordered_map<void*, std::shared_ptr<Dispositivo>> g_dispositivos;
std::unordered_map<VkSwapchainKHR, std::shared_ptr<Cadena>> g_cadenas;

template <class M, class K> typename M::mapped_type buscar(const M& m, K k) {
    std::shared_lock l(g_cerrojo);
    auto i = m.find(k);
    return i == m.end() ? typename M::mapped_type() : i->second;
}

// ---------------------------------------------------------------- copia

void apagarCopia(Cadena& c, const char* motivo, VkResult r) {
    if (c.copiar) anotar("# copia apagada: %s (%d)", motivo, (int)r);
    c.copiar = false;
}

bool tipoMemoria(const Dispositivo& d, uint32_t bits, VkMemoryPropertyFlags p, uint32_t& salida) {
    for (uint32_t i = 0; i < d.memoria.memoryTypeCount; ++i)
        if ((bits >> i & 1) && (d.memoria.memoryTypes[i].propertyFlags & p) == p) { salida = i; return true; }
    return false;
}

// Devuelve el primer error. Lo que quede creado lo libera liberar().
VkResult preparar(Cadena& c) {
    Dispositivo& d = *c.d;
    VkResult r;
#define PROBAR(x) if ((r = (x)) != VK_SUCCESS) return r
    uint32_t n = 0;
    PROBAR(d.GetSwapchainImagesKHR(d.h, c.h, &n, nullptr));
    std::vector<VkImage> imgs(n);
    PROBAR(d.GetSwapchainImagesKHR(d.h, c.h, &n, imgs.data()));
    if (!n) return VK_ERROR_INITIALIZATION_FAILED;
    c.im.resize(n);
    for (uint32_t i = 0; i < n; ++i) c.im[i].h = imgs[i];

    for (int k = 0; k < 2; ++k) {
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = c.formato;
        ii.extent = {c.tam.width, c.tam.height, 1};
        ii.mipLevels = ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        PROBAR(d.CreateImage(d.h, &ii, nullptr, &c.destino[k]));
        VkMemoryRequirements q;
        d.GetImageMemoryRequirements(d.h, c.destino[k], &q);
        VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, q.size, 0};
        if (!tipoMemoria(d, q.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, mi.memoryTypeIndex))
            return VK_ERROR_FEATURE_NOT_PRESENT;
        PROBAR(d.AllocateMemory(d.h, &mi, nullptr, &c.memDestino[k]));
        PROBAR(d.BindImageMemory(d.h, c.destino[k], c.memDestino[k], 0));
    }

    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = (VkDeviceSize)n * kLado * kLado * 4;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    PROBAR(d.CreateBuffer(d.h, &bi, nullptr, &c.muestra));
    VkMemoryRequirements q;
    d.GetBufferMemoryRequirements(d.h, c.muestra, &q);
    VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, q.size, 0};
    if (!tipoMemoria(d, q.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                     mi.memoryTypeIndex))
        return VK_ERROR_FEATURE_NOT_PRESENT;
    PROBAR(d.AllocateMemory(d.h, &mi, nullptr, &c.memMuestra));
    PROBAR(d.BindBufferMemory(d.h, c.muestra, c.memMuestra, 0));
    void* p = nullptr;
    PROBAR(d.MapMemory(d.h, c.memMuestra, 0, VK_WHOLE_SIZE, 0, &p));
    c.pixeles = static_cast<const uint8_t*>(p);

    VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
    qi.queryCount = 2 * n;
    PROBAR(d.CreateQueryPool(d.h, &qi, nullptr, &c.tiempos));
    for (auto& i : c.im) {
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        PROBAR(d.CreateFence(d.h, &fi, nullptr, &i.valla));
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        PROBAR(d.CreateSemaphore(d.h, &si, nullptr, &i.lista));
    }
    return VK_SUCCESS;
}

// Las ordenes dependen de la familia de la cola, que se conoce al presentar.
VkResult prepararOrdenes(Cadena& c, uint32_t familia) {
    Dispositivo& d = *c.d;
    VkResult r;
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT | VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pi.queueFamilyIndex = familia;
    PROBAR(d.CreateCommandPool(d.h, &pi, nullptr, &c.reserva));
    std::vector<VkCommandBuffer> cmds(c.im.size());
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, c.reserva,
                                   VK_COMMAND_BUFFER_LEVEL_PRIMARY, (uint32_t)cmds.size()};
    PROBAR(d.AllocateCommandBuffers(d.h, &ai, cmds.data()));
    for (size_t i = 0; i < cmds.size(); ++i) {
        PROBAR(d.datosCargador(d.h, cmds[i]));
        c.im[i].cmd = cmds[i];
    }
    c.familia = familia;
    return VK_SUCCESS;
#undef PROBAR
}

void liberar(Cadena& c) {
    Dispositivo& d = *c.d;
    // Nunca se libera algo que la GPU pueda estar usando: si no termina, se abandona.
    for (auto& i : c.im)
        if (i.enviada && d.WaitForFences(d.h, 1, &i.valla, VK_TRUE, kSegundo) != VK_SUCCESS) {
            anotar("# aviso: una copia no termino en 1 s; sus recursos no se liberan");
            return;
        }
    for (auto& i : c.im) {
        if (i.valla) d.DestroyFence(d.h, i.valla, nullptr);
        if (i.lista) {  // la presentacion puede seguir usandolo
            std::unique_lock l(d.cerrojo);
            d.pendientes.push_back(i.lista);
        }
    }
    if (c.reserva) d.DestroyCommandPool(d.h, c.reserva, nullptr);
    if (c.tiempos) d.DestroyQueryPool(d.h, c.tiempos, nullptr);
    if (c.muestra) d.DestroyBuffer(d.h, c.muestra, nullptr);
    if (c.memMuestra) d.FreeMemory(d.h, c.memMuestra, nullptr);
    for (int k = 0; k < 2; ++k) {
        if (c.destino[k]) d.DestroyImage(d.h, c.destino[k], nullptr);
        if (c.memDestino[k]) d.FreeMemory(d.h, c.memDestino[k], nullptr);
    }
    c.im.clear();
}

bool ochoBits(VkFormat f) {
    return f == VK_FORMAT_B8G8R8A8_UNORM || f == VK_FORMAT_B8G8R8A8_SRGB || f == VK_FORMAT_R8G8B8A8_UNORM ||
           f == VK_FORMAT_R8G8B8A8_SRGB;
}

void recogerMedida(Cadena& c, uint32_t i) {
    Dispositivo& d = *c.d;
    uint64_t t[2]{};
    if (d.GetQueryPoolResults(d.h, c.tiempos, 2 * i, 2, sizeof t, t, sizeof t[0], VK_QUERY_RESULT_64_BIT) ==
            VK_SUCCESS && t[1] >= t[0]) {
        c.gpuTotal += (double)(t[1] - t[0]) * d.periodo / 1e6;
        c.gpuNum++;
    }
    if (ochoBits(c.formato) && c.tam.width >= kLado && c.tam.height >= kLado) {
        const uint8_t* p = c.pixeles + (size_t)i * kLado * kLado * 4;
        uint32_t s[3]{};
        for (uint32_t k = 0; k < kLado * kLado; ++k)
            for (int e = 0; e < 3; ++e) s[e] += p[4 * k + e];
        const bool bgr = c.formato == VK_FORMAT_B8G8R8A8_UNORM || c.formato == VK_FORMAT_B8G8R8A8_SRGB;
        for (int e = 0; e < 3; ++e) c.color[e] = (int)(s[bgr ? 2 - e : e] / (kLado * kLado));
    }
}

VkImageMemoryBarrier barrera(VkImage im, VkAccessFlags a, VkAccessFlags b, VkImageLayout de, VkImageLayout a2) {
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

// Copia la imagen antes de presentarla. Devuelve el semaforo que debe esperar la
// presentacion, o nulo si hay que presentar exactamente lo que pidio el juego.
VkSemaphore copiarFotograma(Cadena& c, VkQueue cola, const VkPresentInfoKHR& p) {
    Dispositivo& d = *c.d;
    const uint32_t i = p.pImageIndices[0];
    if (i >= c.im.size()) return VK_NULL_HANDLE;
    uint32_t familia = UINT32_MAX;
    {
        std::shared_lock l(d.cerrojo);
        if (auto f = d.colas.find(cola); f != d.colas.end()) familia = f->second;
    }
    if (familia == UINT32_MAX) { apagarCopia(c, "cola desconocida", VK_SUCCESS); return VK_NULL_HANDLE; }
    if (c.familia == UINT32_MAX)
        if (VkResult r = prepararOrdenes(c, familia); r != VK_SUCCESS) {
            apagarCopia(c, "no se pudieron crear las ordenes", r);
            return VK_NULL_HANDLE;
        }
    if (c.familia != familia) { c.omitidas++; return VK_NULL_HANDLE; }

    Imagen& im = c.im[i];
    if (im.enviada) {
        const VkResult r = d.WaitForFences(d.h, 1, &im.valla, VK_TRUE, kEsperaCopia);
        if (r == VK_TIMEOUT) { c.omitidas++; return VK_NULL_HANDLE; }
        if (r != VK_SUCCESS) { apagarCopia(c, "la espera fallo", r); return VK_NULL_HANDLE; }
        im.enviada = false;
        if (im.medida) recogerMedida(c, i);
    }

    const bool reloj = d.periodo > 0 && familia < d.familias.size() && d.familias[familia].timestampValidBits;
    im.medida = reloj && c.numero % kCadaMuestra == 0;
    const VkImage dst = c.destino[c.numero++ & 1];
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VkResult r = d.BeginCommandBuffer(im.cmd, &bi);
    if (r != VK_SUCCESS) { apagarCopia(c, "no se pudo grabar", r); return VK_NULL_HANDLE; }
    if (im.medida) {
        d.CmdResetQueryPool(im.cmd, c.tiempos, 2 * i, 2);
        d.CmdWriteTimestamp(im.cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, c.tiempos, 2 * i);
    }
    VkImageMemoryBarrier antes[2] = {
        barrera(im.h, 0, VK_ACCESS_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL),
        barrera(dst, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)};
    d.CmdPipelineBarrier(im.cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                         nullptr, 2, antes);
    VkImageCopy z{};
    z.srcSubresource = z.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    z.extent = {c.tam.width, c.tam.height, 1};
    d.CmdCopyImage(im.cmd, im.h, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &z);
    VkImageMemoryBarrier despues[2] = {
        barrera(im.h, VK_ACCESS_TRANSFER_READ_BIT, 0, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR),
        barrera(dst, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)};
    d.CmdPipelineBarrier(im.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0,
                         nullptr, 2, despues);
    if (im.medida) {
        d.CmdWriteTimestamp(im.cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, c.tiempos, 2 * i + 1);
        // Muestra del centro de la COPIA: demuestra que contiene la imagen del juego.
        if (ochoBits(c.formato) && c.tam.width >= kLado && c.tam.height >= kLado) {
            VkBufferImageCopy m{};
            m.bufferOffset = (VkDeviceSize)i * kLado * kLado * 4;
            m.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            m.imageOffset = {(int32_t)(c.tam.width - kLado) / 2, (int32_t)(c.tam.height - kLado) / 2, 0};
            m.imageExtent = {kLado, kLado, 1};
            d.CmdCopyImageToBuffer(im.cmd, dst, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, c.muestra, 1, &m);
            VkMemoryBarrier h{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT,
                              VK_ACCESS_HOST_READ_BIT};
            d.CmdPipelineBarrier(im.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &h, 0,
                                 nullptr, 0, nullptr);
        }
    }
    r = d.EndCommandBuffer(im.cmd);
    if (r != VK_SUCCESS) { apagarCopia(c, "no se pudo grabar", r); return VK_NULL_HANDLE; }
    r = d.ResetFences(d.h, 1, &im.valla);
    if (r != VK_SUCCESS) { apagarCopia(c, "no se pudo reiniciar la valla", r); return VK_NULL_HANDLE; }

    c.etapas.assign(p.waitSemaphoreCount, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    s.waitSemaphoreCount = p.waitSemaphoreCount;
    s.pWaitSemaphores = p.pWaitSemaphores;
    s.pWaitDstStageMask = c.etapas.data();
    s.commandBufferCount = 1;
    s.pCommandBuffers = &im.cmd;
    s.signalSemaphoreCount = 1;
    s.pSignalSemaphores = &im.lista;
    r = d.QueueSubmit(cola, 1, &s, im.valla);
    // Si el envio falla, los semaforos del juego siguen sin usar y se presenta lo original.
    if (r != VK_SUCCESS) { apagarCopia(c, "el envio fallo", r); return VK_NULL_HANDLE; }
    im.enviada = true;
    c.copias++;
    return im.lista;
}

// ---------------------------------------------------------------- medidas

float percentil(std::vector<float>& v, double q) {
    if (v.empty()) return 0;
    const size_t k = std::min(v.size() - 1, (size_t)(q * (double)v.size()));
    std::nth_element(v.begin(), v.begin() + (ptrdiff_t)k, v.end());
    return v[k];
}

double percentil(const std::vector<uint32_t>& h, uint64_t n, double q) {
    uint64_t s = 0;
    for (size_t i = 0; i < h.size(); ++i)
        if ((s += h[i]) > (uint64_t)(q * (double)n)) return (double)(i + 1) / 10.0;
    return (double)h.size() / 10.0;
}

void cerrarSegundo(Cadena& c, int64_t t) {
    const double n = std::max<size_t>(c.intervalos.size(), 1), seg = (double)(t - c.ventana) / 1e9;
    const float peor = c.intervalos.empty() ? 0 : *std::max_element(c.intervalos.begin(), c.intervalos.end());
    const float p50 = percentil(c.intervalos, 0.5), p95 = percentil(c.intervalos, 0.95);
    char color[8] = "-";
    if (c.color[0] >= 0) snprintf(color, sizeof color, "%02x%02x%02x", c.color[0] & 255, c.color[1] & 255, c.color[2] & 255);
    anotar("%.1f\t%.1f\t%.2f\t%.2f\t%.1f\t%.3f\t%.3f\t%.3f\t%.2f\t%.3f\t%.2f\t%u\t%u\t%.3f\t%s",
           (double)(t - c.inicio) / 1e9, (double)c.intervalos.size() / seg, p50, p95, peor, (double)c.capaTotal / 1e6 / n,
           (double)c.capaMax / 1e6, (double)c.adquirirTotal.exchange(0) / 1e6 / n, (double)c.adquirirMax.exchange(0) / 1e6,
           (double)c.presentarTotal / 1e6 / n, (double)c.presentarMax / 1e6, c.copias, c.omitidas,
           c.gpuNum ? c.gpuTotal / c.gpuNum : 0.0, color);
    c.totalOmitidas += c.omitidas;
    c.intervalos.clear();
    c.capaTotal = c.capaMax = c.presentarTotal = c.presentarMax = 0;
    c.copias = c.omitidas = c.gpuNum = 0;
    c.gpuTotal = 0;
    c.ventana = t;
}

void medir(Cadena& c, int64_t t0, int64_t capa, int64_t presentar) {
    if (!c.inicio) {
        c.inicio = c.ventana = c.anterior = t0;
        for (auto& h : c.histograma) h.assign(5000, 0);
        return;
    }
    const float ms = (float)((double)(t0 - c.anterior) / 1e6);
    c.anterior = t0;
    c.intervalos.push_back(ms);
    const int k = c.copiar && c.turnoCopia;
    c.histograma[k][std::min<size_t>((size_t)(ms * 10), c.histograma[k].size() - 1)]++;
    c.fotogramas[k]++;
    c.duracion[k] += ms;
    c.capaTotal += capa;
    c.capaMax = std::max(c.capaMax, capa);
    c.presentarTotal += presentar;
    c.presentarMax = std::max(c.presentarMax, presentar);
    if (t0 - c.ventana >= kSegundo) cerrarSegundo(c, t0);
}

void resumen(Cadena& c) {
    for (int k = 0; k < 2; ++k)
        if (c.fotogramas[k])
            anotar("# total %s: %llu fotogramas, %.1f FPS de media, intervalo p50 %.1f ms, p95 %.1f ms, p99 %.1f ms",
                   k ? "con copia" : "sin copia", (unsigned long long)c.fotogramas[k],
                   1000.0 * (double)c.fotogramas[k] / c.duracion[k], percentil(c.histograma[k], c.fotogramas[k], .5),
                   percentil(c.histograma[k], c.fotogramas[k], .95), percentil(c.histograma[k], c.fotogramas[k], .99));
    anotar("# cadena cerrada; copias omitidas %llu", (unsigned long long)(c.totalOmitidas + c.omitidas));
}

// ---------------------------------------------------------------- funciones interceptadas

template <class T> const T* eslabon(const void* p, VkStructureType tipo, VkLayerFunction f) {
    for (auto* i = static_cast<const T*>(p); i; i = static_cast<const T*>(i->pNext))
        if (i->sType == tipo && i->function == f) return i;
    return nullptr;
}

VKAPI_ATTR VkResult VKAPI_CALL crearInstancia(const VkInstanceCreateInfo* ci, const VkAllocationCallbacks* a,
                                              VkInstance* salida) {
    auto* e = const_cast<VkLayerInstanceCreateInfo*>(eslabon<VkLayerInstanceCreateInfo>(
        ci->pNext, VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO, VK_LAYER_LINK_INFO));
    if (!e || !e->u.pLayerInfo) return VK_ERROR_INITIALIZATION_FAILED;
    const auto gipa = e->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    const auto crear = (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance");
    if (!crear) return VK_ERROR_INITIALIZATION_FAILED;
    e->u.pLayerInfo = e->u.pLayerInfo->pNext;
    const VkResult r = crear(ci, a, salida);
    if (r != VK_SUCCESS) return r;

    const std::string m = entorno("ENTRELUZ_MODO");
    g_modo = m == "no" ? Modo::No : m == "copia" ? Modo::Copia : m == "alterna" ? Modo::Alterna : Modo::Paso;
    const int turno = atoi(entorno("ENTRELUZ_TURNO_MS").c_str());
    g_turno = turno > 0 ? turno * 1'000'000ll : 10 * kSegundo;
    auto i = std::make_shared<Instancia>();
    i->h = *salida;
    i->gipa = gipa;
    i->destruir = (PFN_vkDestroyInstance)gipa(*salida, "vkDestroyInstance");
    i->propiedades = (PFN_vkGetPhysicalDeviceProperties)gipa(*salida, "vkGetPhysicalDeviceProperties");
    i->memoria = (PFN_vkGetPhysicalDeviceMemoryProperties)gipa(*salida, "vkGetPhysicalDeviceMemoryProperties");
    i->familias = (PFN_vkGetPhysicalDeviceQueueFamilyProperties)gipa(*salida, "vkGetPhysicalDeviceQueueFamilyProperties");
    i->superficie = (PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR)gipa(*salida, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    std::unique_lock l(g_cerrojo);
    g_instancias[clave(*salida)] = std::move(i);
    return r;
}

VKAPI_ATTR void VKAPI_CALL destruirInstancia(VkInstance h, const VkAllocationCallbacks* a) {
    if (!h) return;
    std::shared_ptr<Instancia> i;
    {
        std::unique_lock l(g_cerrojo);
        auto k = g_instancias.find(clave(h));
        if (k == g_instancias.end()) return;
        i = k->second;
        g_instancias.erase(k);
    }
    i->destruir(h, a);
}

VKAPI_ATTR VkResult VKAPI_CALL crearDispositivo(VkPhysicalDevice f, const VkDeviceCreateInfo* ci,
                                                const VkAllocationCallbacks* a, VkDevice* salida) {
    auto ins = buscar(g_instancias, clave(f));
    auto* e = const_cast<VkLayerDeviceCreateInfo*>(eslabon<VkLayerDeviceCreateInfo>(
        ci->pNext, VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO, VK_LAYER_LINK_INFO));
    if (!ins || !e || !e->u.pLayerInfo) return VK_ERROR_INITIALIZATION_FAILED;
    const auto gipa = e->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    const auto gdpa = e->u.pLayerInfo->pfnNextGetDeviceProcAddr;
    const auto crear = (PFN_vkCreateDevice)gipa(ins->h, "vkCreateDevice");
    if (!crear) return VK_ERROR_INITIALIZATION_FAILED;
    const auto* datos = eslabon<VkLayerDeviceCreateInfo>(ci->pNext, VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO,
                                                         VK_LOADER_DATA_CALLBACK);
    const auto poner = datos ? datos->u.pfnSetDeviceLoaderData : nullptr;
    e->u.pLayerInfo = e->u.pLayerInfo->pNext;
    const VkResult r = crear(f, ci, a, salida);
    if (r != VK_SUCCESS) return r;

    auto d = std::make_shared<Dispositivo>();
    d->h = *salida;
    d->fisico = f;
    d->ins = ins;
    d->gdpa = gdpa;
    d->datosCargador = poner;
    d->completo = poner != nullptr;
#define X(n)                                                 \
    d->n = (PFN_vk##n)gdpa(*salida, "vk" #n);                \
    if (!d->n) d->completo = false;
    FUNCIONES(X)
#undef X
    d->GetDeviceQueue2 = (PFN_vkGetDeviceQueue2)gdpa(*salida, "vkGetDeviceQueue2");
    d->AcquireNextImage2KHR = (PFN_vkAcquireNextImage2KHR)gdpa(*salida, "vkAcquireNextImage2KHR");
    ins->memoria(f, &d->memoria);
    uint32_t n = 0;
    ins->familias(f, &n, nullptr);
    d->familias.resize(n);
    ins->familias(f, &n, d->familias.data());
    VkPhysicalDeviceProperties p;
    ins->propiedades(f, &p);
    d->periodo = p.limits.timestampPeriod;
    if (g_modo != Modo::No && d->QueuePresentKHR) {
        abrirRegistro();
        anotar("# Entreluz, capa de paso 1; modo %s; GPU %s; controlador %u.%u.%u", nombre(g_modo), p.deviceName,
               VK_VERSION_MAJOR(p.driverVersion), VK_VERSION_MINOR(p.driverVersion), VK_VERSION_PATCH(p.driverVersion));
    }
    std::unique_lock l(g_cerrojo);
    g_dispositivos[clave(*salida)] = std::move(d);
    return r;
}

VKAPI_ATTR void VKAPI_CALL destruirDispositivo(VkDevice h, const VkAllocationCallbacks* a) {
    if (!h) return;
    std::shared_ptr<Dispositivo> d;
    {
        std::unique_lock l(g_cerrojo);
        auto k = g_dispositivos.find(clave(h));
        if (k == g_dispositivos.end()) return;
        d = k->second;
        g_dispositivos.erase(k);
    }
    for (VkSemaphore s : d->pendientes) d->DestroySemaphore(h, s, nullptr);
    d->DestroyDevice(h, a);
}

void recordarCola(VkDevice h, VkQueue q, uint32_t familia) {
    auto d = buscar(g_dispositivos, clave(h));
    if (!d || !q) return;
    std::unique_lock l(d->cerrojo);
    d->colas[q] = familia;
}

VKAPI_ATTR void VKAPI_CALL pedirCola(VkDevice h, uint32_t familia, uint32_t i, VkQueue* q) {
    buscar(g_dispositivos, clave(h))->GetDeviceQueue(h, familia, i, q);
    recordarCola(h, *q, familia);
}

VKAPI_ATTR void VKAPI_CALL pedirCola2(VkDevice h, const VkDeviceQueueInfo2* i, VkQueue* q) {
    buscar(g_dispositivos, clave(h))->GetDeviceQueue2(h, i, q);
    recordarCola(h, *q, i->queueFamilyIndex);
}

// Si el juego ya no puede cambiar el uso por "imageUsage", no se toca.
bool usoAmpliado(const void* p) {
#ifdef VK_KHR_extended_flags
    for (auto* i = static_cast<const VkBaseInStructure*>(p); i; i = i->pNext)
        if (i->sType == VK_STRUCTURE_TYPE_IMAGE_USAGE_FLAGS_2_CREATE_INFO_KHR) return true;
#endif
    (void)p;
    return false;
}

VKAPI_ATTR VkResult VKAPI_CALL crearCadena(VkDevice h, const VkSwapchainCreateInfoKHR* ci,
                                           const VkAllocationCallbacks* a, VkSwapchainKHR* salida) {
    auto d = buscar(g_dispositivos, clave(h));
    VkSwapchainCreateInfoKHR otro = *ci;
    bool copiar = false;
    const Modo modo = g_modo;
    if (modo == Modo::Copia || modo == Modo::Alterna) {
        VkSurfaceCapabilitiesKHR cap{};
        const bool sirve = d->completo && d->ins->superficie && !usoAmpliado(ci->pNext) &&
                           !(ci->flags & VK_SWAPCHAIN_CREATE_PROTECTED_BIT_KHR) &&
                           ci->presentMode != VK_PRESENT_MODE_SHARED_DEMAND_REFRESH_KHR &&
                           ci->presentMode != VK_PRESENT_MODE_SHARED_CONTINUOUS_REFRESH_KHR &&
                           d->ins->superficie(d->fisico, ci->surface, &cap) == VK_SUCCESS &&
                           (cap.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        if (sirve) {
            otro.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            copiar = true;
        } else anotar("# copia apagada: esta cadena no la permite");
    }
    VkResult r = d->CreateSwapchainKHR(h, &otro, a, salida);
    if (r != VK_SUCCESS && copiar && otro.imageUsage != ci->imageUsage) {
        anotar("# copia apagada: el controlador rechazo el permiso de copia (%d); se repite sin el", (int)r);
        copiar = false;
        r = d->CreateSwapchainKHR(h, ci, a, salida);
    }
    if (r != VK_SUCCESS) { anotar("# crear la cadena devolvio %d", (int)r); return r; }

    // A partir de aqui la cadena del juego existe: nada puede hacer fallar la llamada.
    try {
        auto c = std::make_shared<Cadena>();
        c->d = d;
        c->h = *salida;
        c->tam = ci->imageExtent;
        c->formato = ci->imageFormat;
        c->copiar = copiar;
        if (copiar)
            if (const VkResult e = preparar(*c); e != VK_SUCCESS) apagarCopia(*c, "faltan recursos", e);
        anotar("# cadena %ux%u formato %d presentacion %d minimo %u copia %s", ci->imageExtent.width,
               ci->imageExtent.height, (int)ci->imageFormat, (int)ci->presentMode, ci->minImageCount,
               c->copiar ? "si" : "no");
        anotar("segundo\tfps\tp50_ms\tp95_ms\tpeor_ms\tcapa_ms\tcapa_max\tadquirir_ms\tadquirir_max\tpresentar_ms\t"
               "presentar_max\tcopias\tomitidas\tcopia_gpu_ms\tcolor");
        std::unique_lock l(g_cerrojo);
        g_cadenas[*salida] = std::move(c);
    } catch (...) { anotar("# sin memoria: esta cadena pasa sin medir"); }
    return r;
}

VKAPI_ATTR void VKAPI_CALL destruirCadena(VkDevice h, VkSwapchainKHR s, const VkAllocationCallbacks* a) {
    auto d = buscar(g_dispositivos, clave(h));
    std::shared_ptr<Cadena> c;
    {
        std::unique_lock l(g_cerrojo);
        if (auto k = g_cadenas.find(s); k != g_cadenas.end()) { c = k->second; g_cadenas.erase(k); }
    }
    if (c) { resumen(*c); liberar(*c); }
    d->DestroySwapchainKHR(h, s, a);
}

void sumarEspera(VkSwapchainKHR s, int64_t t) {
    if (auto c = buscar(g_cadenas, s)) {
        c->adquirirTotal += t;
        if (t > c->adquirirMax) c->adquirirMax = t;
    }
}

VKAPI_ATTR VkResult VKAPI_CALL adquirir(VkDevice h, VkSwapchainKHR s, uint64_t limite, VkSemaphore sem, VkFence f,
                                        uint32_t* i) {
    auto d = buscar(g_dispositivos, clave(h));
    const int64_t t = ahora();
    const VkResult r = d->AcquireNextImageKHR(h, s, limite, sem, f, i);
    sumarEspera(s, ahora() - t);
    return r;
}

VKAPI_ATTR VkResult VKAPI_CALL adquirir2(VkDevice h, const VkAcquireNextImageInfoKHR* p, uint32_t* i) {
    auto d = buscar(g_dispositivos, clave(h));
    const int64_t t = ahora();
    const VkResult r = d->AcquireNextImage2KHR(h, p, i);
    sumarEspera(p->swapchain, ahora() - t);
    return r;
}

VKAPI_ATTR VkResult VKAPI_CALL presentar(VkQueue q, const VkPresentInfoKHR* p) {
    const int64_t t0 = ahora();
    auto d = buscar(g_dispositivos, clave(q));
    std::shared_ptr<Cadena> c;
    if (p->swapchainCount == 1) c = buscar(g_cadenas, p->pSwapchains[0]);
    VkPresentInfoKHR otro = *p;
    VkSemaphore lista = VK_NULL_HANDLE;
    if (c && c->copiar) {
        c->turnoCopia = g_modo != Modo::Alterna || !c->inicio || ((t0 - c->inicio) / g_turno) % 2 == 0;
        if (c->turnoCopia) {
            try { lista = copiarFotograma(*c, q, *p); }
            catch (...) { apagarCopia(*c, "sin memoria", VK_ERROR_OUT_OF_HOST_MEMORY); }
        }
    }
    if (lista) {
        otro.waitSemaphoreCount = 1;
        otro.pWaitSemaphores = &lista;
    }
    const int64_t t1 = ahora();
    const VkResult r = d->QueuePresentKHR(q, lista ? &otro : p);
    const int64_t t2 = ahora();
    if (c) {
        try { medir(*c, t0, t1 - t0, t2 - t1); } catch (...) {}
        if (r < 0) anotar("# presentar devolvio %d", (int)r);
    }
    return r;
}

// ---------------------------------------------------------------- entrada

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL gdpaCapa(VkDevice h, const char* n);
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL gipaCapa(VkInstance h, const char* n);

struct Entrada { const char* n; PFN_vkVoidFunction f; };
#define E(n, f) {n, reinterpret_cast<PFN_vkVoidFunction>(f)}

PFN_vkVoidFunction interceptada(const char* n, PFN_vkVoidFunction siguiente) {
    static const Entrada tabla[] = {
        E("vkQueuePresentKHR", presentar),        E("vkAcquireNextImageKHR", adquirir),
        E("vkAcquireNextImage2KHR", adquirir2),   E("vkCreateSwapchainKHR", crearCadena),
        E("vkDestroySwapchainKHR", destruirCadena), E("vkGetDeviceQueue", pedirCola),
        E("vkGetDeviceQueue2", pedirCola2)};
    for (auto& e : tabla)
        if (!strcmp(n, e.n)) return e.f;
    return siguiente;
}

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL gdpaCapa(VkDevice h, const char* n) {
    if (!strcmp(n, "vkGetDeviceProcAddr")) return reinterpret_cast<PFN_vkVoidFunction>(gdpaCapa);
    if (!strcmp(n, "vkDestroyDevice")) return reinterpret_cast<PFN_vkVoidFunction>(destruirDispositivo);
    auto d = buscar(g_dispositivos, clave(h));
    if (!d) return nullptr;
    const auto siguiente = d->gdpa(h, n);
    if (!siguiente || g_modo == Modo::No) return siguiente;
    return interceptada(n, siguiente);
}

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL gipaCapa(VkInstance h, const char* n) {
    static const Entrada tabla[] = {
        E("vkGetInstanceProcAddr", gipaCapa), E("vkCreateInstance", crearInstancia),
        E("vkDestroyInstance", destruirInstancia), E("vkCreateDevice", crearDispositivo),
        E("vkGetDeviceProcAddr", gdpaCapa), E("vkDestroyDevice", destruirDispositivo)};
    for (auto& e : tabla)
        if (!strcmp(n, e.n)) return e.f;
    if (!h) return nullptr;
    auto i = buscar(g_instancias, clave(h));
    if (!i) return nullptr;
    const auto siguiente = i->gipa(h, n);
    if (!siguiente || g_modo == Modo::No) return siguiente;
    // Un juego puede pedir las funciones de dispositivo por aqui.
    return interceptada(n, siguiente);
}

}  // namespace

EXPORTAR VKAPI_ATTR VkResult VKAPI_CALL vkNegotiateLoaderLayerInterfaceVersion(VkNegotiateLayerInterface* p) {
    if (!p || p->sType != LAYER_NEGOTIATE_INTERFACE_STRUCT || p->loaderLayerInterfaceVersion < 2)
        return VK_ERROR_INITIALIZATION_FAILED;
    p->loaderLayerInterfaceVersion = 2;
    p->pfnGetInstanceProcAddr = gipaCapa;
    p->pfnGetDeviceProcAddr = gdpaCapa;
    p->pfnGetPhysicalDeviceProcAddr = nullptr;
    return VK_SUCCESS;
}
