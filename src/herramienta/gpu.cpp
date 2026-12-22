#include "gpu.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#define FUNCIONES(X) \
    X(GetDeviceQueue) X(CreateCommandPool) X(DestroyCommandPool) X(AllocateCommandBuffers) X(BeginCommandBuffer) \
    X(EndCommandBuffer) X(QueueSubmit) X(DeviceWaitIdle) X(CreateFence) X(DestroyFence) X(WaitForFences) X(ResetFences) \
    X(CreateQueryPool) X(DestroyQueryPool) X(CmdResetQueryPool) X(CmdWriteTimestamp) X(GetQueryPoolResults) \
    X(CreateBuffer) X(DestroyBuffer) X(GetBufferMemoryRequirements) X(BindBufferMemory) X(AllocateMemory) X(FreeMemory) \
    X(MapMemory) X(CmdCopyBufferToImage) X(CmdCopyImageToBuffer) X(CmdPipelineBarrier) X(DestroyDevice)

struct Gpu::Tabla {
#define X(n) PFN_vk##n n = nullptr;
    FUNCIONES(X)
#undef X
    fg::TablaVk nucleo;
};

namespace {
constexpr uint64_t kEsperaNs = 5'000'000'000ull;  // nunca esperar para siempre a la GPU

VKAPI_ATTR VkBool32 VKAPI_CALL aviso(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT,
                                     const VkDebugUtilsMessengerCallbackDataEXT* d, void* u) {
    ++*static_cast<uint32_t*>(u);
    std::fprintf(stderr, "[validacion] %s\n", d->pMessage);
    return VK_FALSE;
}

PFN_vkGetInstanceProcAddr abrir(void*& b) {
#ifdef _WIN32
    b = LoadLibraryA("vulkan-1.dll");
    return b ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(
                   reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(b), "vkGetInstanceProcAddr"))) : nullptr;
#else
    for (const char* n : {"libvulkan.so.1", "libvulkan.1.dylib", "/opt/homebrew/lib/libvulkan.1.dylib", "/usr/local/lib/libvulkan.1.dylib"})
        if ((b = dlopen(n, RTLD_NOW | RTLD_LOCAL)))
            return reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(b, "vkGetInstanceProcAddr"));
    return nullptr;
#endif
}
}  // namespace

bool Gpu::iniciar(const fg::Ajustes& ajustes, bool validacion) {
    ajustes_ = ajustes;
    sinVulkan = true;  // hasta tener un dispositivo utilizable
    if (!(gipa_ = abrir(biblioteca_))) return mal("no se encuentra el cargador de Vulkan");
#define INST(n) auto n = reinterpret_cast<PFN_vk##n>(gipa_(instancia_, "vk" #n))
    INST(CreateInstance); INST(EnumerateInstanceExtensionProperties); INST(EnumerateInstanceLayerProperties);
    if (!CreateInstance) return mal("cargador de Vulkan no valido");

    uint32_t n = 0;
    EnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> ext(n);
    EnumerateInstanceExtensionProperties(nullptr, &n, ext.data());
    auto hay = [](const std::vector<VkExtensionProperties>& l, const char* q) {
        for (auto& e : l) if (!std::strcmp(e.extensionName, q)) return true;
        return false;
    };
    std::vector<const char*> usar;
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    if (hay(ext, "VK_KHR_portability_enumeration")) {
        usar.push_back("VK_KHR_portability_enumeration");
        ic.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
    const char* capa = "VK_LAYER_KHRONOS_validation";
    if (validacion) {
        EnumerateInstanceLayerProperties(&n, nullptr);
        std::vector<VkLayerProperties> c(n);
        EnumerateInstanceLayerProperties(&n, c.data());
        bool esta = false;
        for (auto& l : c) esta |= !std::strcmp(l.layerName, capa);
        if (!esta) return mal("capa de validacion no instalada");
        ic.enabledLayerCount = 1;
        ic.ppEnabledLayerNames = &capa;
        usar.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "fgtool";
    app.apiVersion = VK_API_VERSION_1_1;
    ic.pApplicationInfo = &app;
    ic.enabledExtensionCount = uint32_t(usar.size());
    ic.ppEnabledExtensionNames = usar.data();
    if (CreateInstance(&ic, nullptr, &instancia_) != VK_SUCCESS) return mal("vkCreateInstance");
    if (validacion) {
        INST(CreateDebugUtilsMessengerEXT);
        VkDebugUtilsMessengerCreateInfoEXT m{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        m.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        m.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
        m.pfnUserCallback = aviso;
        m.pUserData = &mensajesValidacion;
        CreateDebugUtilsMessengerEXT(instancia_, &m, nullptr, &mensajero_);
    }

    INST(EnumeratePhysicalDevices); INST(GetPhysicalDeviceProperties); INST(GetPhysicalDeviceQueueFamilyProperties);
    INST(GetPhysicalDeviceMemoryProperties); INST(EnumerateDeviceExtensionProperties); INST(CreateDevice); INST(GetDeviceProcAddr);
    INST(GetPhysicalDeviceProperties2);
    EnumeratePhysicalDevices(instancia_, &n, nullptr);
    std::vector<VkPhysicalDevice> lista(n);
    EnumeratePhysicalDevices(instancia_, &n, lista.data());
    if (lista.empty()) return mal("no hay GPU con Vulkan");
    int mejor = -1;
    for (auto g : lista) {  // GPU de verdad antes que emulacion por CPU
        VkPhysicalDeviceProperties p;
        GetPhysicalDeviceProperties(g, &p);
        int nota = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? 0 : 1;
        if (nota > mejor) mejor = nota, fisico_ = g;
    }
    VkPhysicalDeviceDriverProperties dp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &dp};
    GetPhysicalDeviceProperties2(fisico_, &p2);
    nombre = p2.properties.deviceName;
    controlador = std::string(dp.driverName) + " " + dp.driverInfo;
    nsPorTic_ = p2.properties.limits.timestampPeriod;

    GetPhysicalDeviceQueueFamilyProperties(fisico_, &n, nullptr);
    std::vector<VkQueueFamilyProperties> fam(n);
    GetPhysicalDeviceQueueFamilyProperties(fisico_, &n, fam.data());
    uint32_t familia = n;
    for (uint32_t i = 0; i < n && familia == n; i++) if (fam[i].queueFlags & VK_QUEUE_COMPUTE_BIT) familia = i;
    if (familia == n) return mal("no hay cola de compute");
    if (!fam[familia].timestampValidBits) nsPorTic_ = 0;

    EnumerateDeviceExtensionProperties(fisico_, nullptr, &n, nullptr);
    ext.resize(n);
    EnumerateDeviceExtensionProperties(fisico_, nullptr, &n, ext.data());
    usar.clear();
    if (hay(ext, "VK_KHR_portability_subset")) usar.push_back("VK_KHR_portability_subset");
    float prioridad = 1;
    VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    q.queueFamilyIndex = familia;
    q.queueCount = 1;
    q.pQueuePriorities = &prioridad;
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dc.queueCreateInfoCount = 1;
    dc.pQueueCreateInfos = &q;
    dc.enabledExtensionCount = uint32_t(usar.size());
    dc.ppEnabledExtensionNames = usar.data();
    if (CreateDevice(fisico_, &dc, nullptr, &dispositivo_) != VK_SUCCESS) return mal("vkCreateDevice");
    f_ = new Tabla;
    bool bien = f_->nucleo.cargar(GetDeviceProcAddr, dispositivo_);
#define X(n) bien &= (f_->n = reinterpret_cast<PFN_vk##n>(GetDeviceProcAddr(dispositivo_, "vk" #n))) != nullptr;
    FUNCIONES(X)
#undef X
    if (!bien) return mal("faltan funciones de Vulkan");
    sinVulkan = false;
    f_->GetDeviceQueue(dispositivo_, familia, 0, &cola_);

    VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, familia};
    VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkQueryPoolCreateInfo qc{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, 2, 0};
    if (f_->CreateCommandPool(dispositivo_, &cp, nullptr, &reserva_) || f_->CreateFence(dispositivo_, &fc, nullptr, &valla_) ||
        f_->CreateQueryPool(dispositivo_, &qc, nullptr, &consultas_)) return mal("objetos de envio");
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, reserva_, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    if (f_->AllocateCommandBuffers(dispositivo_, &ca, &cmd_)) return mal("vkAllocateCommandBuffers");

    // Bufer de intercambio: dos entradas, una salida y el resultado del corte.
    VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bc.size = VkDeviceSize(ajustes.ancho) * ajustes.alto * 4 * 2 + 64;
    bc.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (f_->CreateBuffer(dispositivo_, &bc, nullptr, &bufer_)) return mal("vkCreateBuffer");
    VkMemoryRequirements r;
    f_->GetBufferMemoryRequirements(dispositivo_, bufer_, &r);
    VkPhysicalDeviceMemoryProperties mp;
    GetPhysicalDeviceMemoryProperties(fisico_, &mp);
    const VkMemoryPropertyFlags quiero = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t tipo = 0;
    while (tipo < mp.memoryTypeCount && !((r.memoryTypeBits >> tipo & 1) && (mp.memoryTypes[tipo].propertyFlags & quiero) == quiero)) tipo++;
    if (tipo == mp.memoryTypeCount) return mal("no hay memoria visible");
    VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, tipo};
    void* dir = nullptr;
    if (f_->AllocateMemory(dispositivo_, &ma, nullptr, &memoria_) || f_->BindBufferMemory(dispositivo_, bufer_, memoria_, 0) ||
        f_->MapMemory(dispositivo_, memoria_, 0, VK_WHOLE_SIZE, 0, &dir)) return mal("memoria de intercambio");
    datos_ = static_cast<uint8_t*>(dir);

    if (!interpolador.crear(fisico_, dispositivo_, f_->nucleo, GetPhysicalDeviceMemoryProperties, ajustes)) return mal(interpolador.error());
    if (!empezar()) return false;
    interpolador.grabarInicio(cmd_);
    return enviar();
}

bool Gpu::empezar() {
    VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
    return f_->BeginCommandBuffer(cmd_, &b) == VK_SUCCESS || mal("vkBeginCommandBuffer");
}

bool Gpu::enviar() {
    if (f_->EndCommandBuffer(cmd_)) return mal("vkEndCommandBuffer");
    VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    s.commandBufferCount = 1;
    s.pCommandBuffers = &cmd_;
    if (f_->QueueSubmit(cola_, 1, &s, valla_)) return mal("vkQueueSubmit");
    VkResult r = f_->WaitForFences(dispositivo_, 1, &valla_, VK_TRUE, kEsperaNs);
    if (r != VK_SUCCESS) return mal(r == VK_TIMEOUT ? "la GPU no termina en 5 s" : "vkWaitForFences");
    f_->ResetFences(dispositivo_, 1, &valla_);
    return true;
}

bool Gpu::interpolar(const Imagen& a, const Imagen& b, Imagen& salida, bool* corte, float* medida) {
    const uint32_t w = ajustes_.ancho, h = ajustes_.alto;
    const size_t bytes = size_t(w) * h * 4;
    if (a.ancho != w || a.alto != h || b.ancho != w || b.alto != h) return mal("tamano de imagen distinto");
    std::memcpy(datos_, a.px.data(), bytes);
    std::memcpy(datos_ + bytes, b.px.data(), bytes);
    if (!empezar()) return false;
    for (uint32_t i = 0; i < 2; i++) {
        VkBufferImageCopy c{i * bytes, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {w, h, 1}};
        f_->CmdCopyBufferToImage(cmd_, bufer_, interpolador.entrada(i), VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    }
    interpolador.grabarPreparar(cmd_, 0);
    interpolador.grabarPreparar(cmd_, 1);
    interpolador.grabarInterpolar(cmd_, 1);
    // Las entradas ya se han leido: el bufer se puede reutilizar para la salida.
    VkBufferImageCopy c{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {w, h, 1}};
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT};
    f_->CmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    f_->CmdCopyImageToBuffer(cmd_, interpolador.salida(), VK_IMAGE_LAYOUT_GENERAL, bufer_, 1, &c);
    VkBufferImageCopy c1{2 * bytes, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {1, 1, 1}};
    f_->CmdCopyImageToBuffer(cmd_, interpolador.corte(), VK_IMAGE_LAYOUT_GENERAL, bufer_, 1, &c1);
    VkMemoryBarrier hb{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT};
    f_->CmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, nullptr, 0, nullptr);
    if (!enviar()) return false;
    salida = Imagen(w, h);
    std::memcpy(salida.px.data(), datos_, bytes);
    uint16_t m[4];
    std::memcpy(m, datos_ + 2 * bytes, sizeof m);
    auto medio = [](uint16_t v) {  // solo valores normales y cero: basta aqui
        uint32_t e = v >> 10 & 31;
        return e ? float((v & 1023) + 1024) * std::exp2f(float(e) - 25.0f) : 0.0f;
    };
    if (corte) *corte = medio(m[0]) > 0.5f;
    if (medida) *medida = medio(m[1]);
    return true;
}

bool Gpu::medir(int vueltas, double fps, Tiempos& t) {
    using Reloj = std::chrono::steady_clock;
    const int calentar = 20;
    auto turno = Reloj::now();
    for (int i = 0; i < vueltas + calentar; i++) {
        if (fps > 0) std::this_thread::sleep_until(turno += std::chrono::nanoseconds(int64_t(1e9 / fps)));
        if (!empezar()) return false;
        f_->CmdResetQueryPool(cmd_, consultas_, 0, 2);
        f_->CmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, consultas_, 0);
        interpolador.grabarPreparar(cmd_, uint32_t(i));
        interpolador.grabarInterpolar(cmd_, uint32_t(i));
        f_->CmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, consultas_, 1);
        auto t0 = Reloj::now();
        if (!enviar()) return false;
        double pared = std::chrono::duration<double, std::milli>(Reloj::now() - t0).count();
        uint64_t v[2]{};
        VkResult r = f_->GetQueryPoolResults(dispositivo_, consultas_, 0, 2, sizeof v, v, 8, VK_QUERY_RESULT_64_BIT);
        if (i < calentar) continue;
        t.paredMs.push_back(pared);
        if (r == VK_SUCCESS && nsPorTic_ > 0 && v[1] > v[0]) t.gpuMs.push_back(double(v[1] - v[0]) * nsPorTic_ / 1e6);
    }
    return true;
}

Gpu::~Gpu() {
    if (dispositivo_ && f_) {
        f_->DeviceWaitIdle(dispositivo_);
        interpolador.destruir();
        if (bufer_) f_->DestroyBuffer(dispositivo_, bufer_, nullptr);
        if (memoria_) f_->FreeMemory(dispositivo_, memoria_, nullptr);
        if (consultas_) f_->DestroyQueryPool(dispositivo_, consultas_, nullptr);
        if (valla_) f_->DestroyFence(dispositivo_, valla_, nullptr);
        if (reserva_) f_->DestroyCommandPool(dispositivo_, reserva_, nullptr);
        f_->DestroyDevice(dispositivo_, nullptr);
    }
    if (instancia_) {
        if (mensajero_) { INST(DestroyDebugUtilsMessengerEXT); DestroyDebugUtilsMessengerEXT(instancia_, mensajero_, nullptr); }
        INST(DestroyInstance);
        DestroyInstance(instancia_, nullptr);
    }
    delete f_;
}
