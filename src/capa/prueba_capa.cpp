// Pruebas de la capa.
//   prueba_capa simulada <biblioteca>   sin Vulkan: un controlador falso que falla a peticion
//   prueba_capa real <registro.tsv|-> [salida.txt]   cargador, controlador y capa de verdad
//                                   ("-": usa ENTRELUZ_REGISTRO; sin ventana; en Windows abre una durante 5 segundos)
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include "ritmo.h"

#include <vulkan/vk_layer.h>
#include <vulkan/vulkan.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
static void* abrir(const char* r) { return (void*)LoadLibraryA(r); }
static void* simbolo(void* b, const char* n) { return (void*)GetProcAddress((HMODULE)b, n); }
static void poner(const char* n, const char* v) { SetEnvironmentVariableA(n, v); }
#else
#include <dlfcn.h>
static void* abrir(const char* r) { return dlopen(r, RTLD_NOW); }
static void* simbolo(void* b, const char* n) { return dlsym(b, n); }
static void poner(const char* n, const char* v) { setenv(n, v, 1); }
#endif

static int g_fallos = 0;
static void comprobar(bool ok, const std::string& que) {
    printf("[%s] %s\n", ok ? "bien" : "FALLO", que.c_str());
    if (!ok) g_fallos++;
}

// ---------------------------------------------------------------- controlador falso

namespace falso {
struct Obj { void* tabla; };
int t_ins, t_dev;
Obj ins{&t_ins}, fis{&t_ins}, dev{&t_dev}, cola{&t_dev}, cmds[4096];
int usados;  // ordenes repartidas
uint64_t siguiente;
int vivos;  // objetos creados por la capa y aun sin destruir

// Fallos que se piden desde cada caso
VkResult falloImagen, falloEnvio, falloPresentar, falloCadenaConCopia, falloMotor, falloAdquirir, falloIntermedio;
bool sinPermiso, vallaBloqueada, sinFunciones, rechazaFunciones;

// Lo ultimo que recibio el controlador
VkImageUsageFlags uso;
int envios, presentaciones, creaciones, copias;
std::vector<VkSemaphore> esperaEnvio, esperaPresentar;
VkSemaphore senal;
VkImageLayout capaFinal;
const void* infoPresentar;
VkPresentModeKHR modoCadena;
uint32_t minimo, despachos;
std::vector<uint32_t> presentadas;           // imagenes, en orden
std::vector<VkSemaphore> senales;            // todas las del ultimo envio
std::vector<std::vector<VkSemaphore>> esperasPresentar;
bool pidioFunciones, pidioRobustez;

void reiniciar() {
    falloImagen = falloEnvio = falloPresentar = falloCadenaConCopia = falloMotor = falloAdquirir = falloIntermedio = VK_SUCCESS;
    sinPermiso = vallaBloqueada = sinFunciones = rechazaFunciones = pidioFunciones = pidioRobustez = false;
    usados = 0; despachos = 0; presentadas.clear(); senales.clear(); esperasPresentar.clear();
    envios = presentaciones = creaciones = copias = 0;
    esperaEnvio.clear(); esperaPresentar.clear();
    senal = VK_NULL_HANDLE; capaFinal = VK_IMAGE_LAYOUT_UNDEFINED; uso = 0;
}
template <class T> T nuevo() { ++vivos; return (T)(++siguiente + 1000); }
#define F VKAPI_ATTR VkResult VKAPI_CALL
#define V VKAPI_ATTR void VKAPI_CALL
F CreateInstance(const VkInstanceCreateInfo*, const VkAllocationCallbacks*, VkInstance* o) { *o = (VkInstance)&ins; return VK_SUCCESS; }
V DestroyInstance(VkInstance, const VkAllocationCallbacks*) {}
F CreateDevice(VkPhysicalDevice, const VkDeviceCreateInfo* c, const VkAllocationCallbacks*, VkDevice* o) {
    const VkPhysicalDeviceFeatures* f = c->pEnabledFeatures;
    pidioRobustez = false;
    for (auto* i = (const VkBaseInStructure*)c->pNext; i; i = i->pNext) {
        if (i->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2) f = &((const VkPhysicalDeviceFeatures2*)i)->features;
        if (i->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_ROBUSTNESS_FEATURES_EXT) pidioRobustez = true;
    }
    pidioFunciones = f && f->shaderStorageImageExtendedFormats;
    if (rechazaFunciones && pidioFunciones) return VK_ERROR_FEATURE_NOT_PRESENT;
    *o = (VkDevice)&dev; return VK_SUCCESS; }
V GetPhysicalDeviceProperties2(VkPhysicalDevice, VkPhysicalDeviceProperties2* p) {
    p->properties.apiVersion = VK_API_VERSION_1_3;
    for (auto* i = (VkBaseOutStructure*)p->pNext; i; i = i->pNext)
        if (i->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES) { auto* s = (VkPhysicalDeviceSubgroupProperties*)i; s->subgroupSize = 32; s->supportedOperations = ~0u; } }
V GetPhysicalDeviceFeatures2(VkPhysicalDevice, VkPhysicalDeviceFeatures2* f) {
    VkBool32* b = (VkBool32*)&f->features;
    for (size_t i = 0; i < sizeof f->features / 4; ++i) b[i] = !sinFunciones;
    for (auto* i = (VkBaseOutStructure*)f->pNext; i; i = i->pNext)
        if (i->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_ROBUSTNESS_FEATURES_EXT) ((VkPhysicalDeviceImageRobustnessFeaturesEXT*)i)->robustImageAccess = VK_TRUE; }
F EnumerateDeviceExtensionProperties(VkPhysicalDevice, const char*, uint32_t* n, VkExtensionProperties* e) { *n = 1; if (e) strcpy(e->extensionName, VK_EXT_IMAGE_ROBUSTNESS_EXTENSION_NAME); return VK_SUCCESS; }
V DestroyDevice(VkDevice, const VkAllocationCallbacks*) {}
V GetPhysicalDeviceProperties(VkPhysicalDevice, VkPhysicalDeviceProperties* p) { memset(p, 0, sizeof *p); p->limits.timestampPeriod = 1; strcpy(p->deviceName, "falsa"); }
V GetPhysicalDeviceMemoryProperties(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties* p) { memset(p, 0, sizeof *p); p->memoryTypeCount = 1; p->memoryTypes[0].propertyFlags = 7; }
V GetPhysicalDeviceQueueFamilyProperties(VkPhysicalDevice, uint32_t* n, VkQueueFamilyProperties* p) { if (p) { memset(p, 0, sizeof *p); p->timestampValidBits = 64; p->queueFlags = 7; } *n = 1; }
F GetPhysicalDeviceSurfaceCapabilitiesKHR(VkPhysicalDevice, VkSurfaceKHR, VkSurfaceCapabilitiesKHR* c) { memset(c, 0, sizeof *c); c->supportedUsageFlags = sinPermiso ? 0x10 : 0x1f; return VK_SUCCESS; }
V GetDeviceQueue(VkDevice, uint32_t, uint32_t, VkQueue* q) { *q = (VkQueue)&cola; }
F CreateSwapchainKHR(VkDevice, const VkSwapchainCreateInfoKHR* c, const VkAllocationCallbacks*, VkSwapchainKHR* o) {
    creaciones++; uso = c->imageUsage; modoCadena = c->presentMode; minimo = c->minImageCount;
    if ((uso & 1) && falloCadenaConCopia) return falloCadenaConCopia;
    *o = (VkSwapchainKHR)(++siguiente + 1000); return VK_SUCCESS; }
V DestroySwapchainKHR(VkDevice, VkSwapchainKHR, const VkAllocationCallbacks*) {}
F GetSwapchainImagesKHR(VkDevice, VkSwapchainKHR, uint32_t* n, VkImage* p) { *n = minimo; if (p) for (uint32_t i = 0; i < minimo; ++i) p[i] = (VkImage)(uint64_t)(i + 1); return VK_SUCCESS; }
uint32_t libre = 1;
F AcquireNextImageKHR(VkDevice, VkSwapchainKHR, uint64_t, VkSemaphore, VkFence, uint32_t* i) { if (falloAdquirir) return falloAdquirir; *i = libre; return VK_SUBOPTIMAL_KHR; }
F QueuePresentKHR(VkQueue, const VkPresentInfoKHR* p) {
    presentaciones++; infoPresentar = p;
    presentadas.push_back(p->pImageIndices[0]);
    esperasPresentar.emplace_back(p->pWaitSemaphores, p->pWaitSemaphores + p->waitSemaphoreCount);
    if (falloIntermedio && p->pImageIndices[0] == libre) return falloIntermedio;
    esperaPresentar.assign(p->pWaitSemaphores, p->pWaitSemaphores + p->waitSemaphoreCount); return falloPresentar; }
F QueueSubmit(VkQueue, uint32_t, const VkSubmitInfo* s, VkFence) {
    if (falloEnvio) return falloEnvio;
    envios++; esperaEnvio.assign(s->pWaitSemaphores, s->pWaitSemaphores + s->waitSemaphoreCount); senal = s->pSignalSemaphores[0];
    senales.assign(s->pSignalSemaphores, s->pSignalSemaphores + s->signalSemaphoreCount); return VK_SUCCESS; }
F CreateImage(VkDevice, const VkImageCreateInfo*, const VkAllocationCallbacks*, VkImage* o) { if (falloImagen) return falloImagen; *o = nuevo<VkImage>(); return VK_SUCCESS; }
V GetImageMemoryRequirements(VkDevice, VkImage, VkMemoryRequirements* r) { *r = {1 << 20, 256, 1}; }
V GetBufferMemoryRequirements(VkDevice, VkBuffer, VkMemoryRequirements* r) { *r = {1 << 20, 256, 1}; }
F BindImageMemory(VkDevice, VkImage, VkDeviceMemory, VkDeviceSize) { return VK_SUCCESS; }
F BindBufferMemory(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize) { return VK_SUCCESS; }
F AllocateMemory(VkDevice, const VkMemoryAllocateInfo*, const VkAllocationCallbacks*, VkDeviceMemory* o) { *o = nuevo<VkDeviceMemory>(); return VK_SUCCESS; }
F MapMemory(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkMemoryMapFlags, void** p) { static uint8_t b[1 << 24]; *p = b; return VK_SUCCESS; }
#define CREAR(n, info, tipo) \
    F Create##n(VkDevice, const info*, const VkAllocationCallbacks*, tipo* o) { *o = nuevo<tipo>(); return VK_SUCCESS; }
#define DESTRUIR(n, tipo) V n(VkDevice, tipo h, const VkAllocationCallbacks*) { if (h) --vivos; }
CREAR(Buffer, VkBufferCreateInfo, VkBuffer) CREAR(CommandPool, VkCommandPoolCreateInfo, VkCommandPool)
CREAR(QueryPool, VkQueryPoolCreateInfo, VkQueryPool) CREAR(Fence, VkFenceCreateInfo, VkFence)
CREAR(Semaphore, VkSemaphoreCreateInfo, VkSemaphore)
DESTRUIR(DestroyBuffer, VkBuffer) DESTRUIR(DestroyCommandPool, VkCommandPool) DESTRUIR(DestroyQueryPool, VkQueryPool)
DESTRUIR(DestroyFence, VkFence) DESTRUIR(DestroySemaphore, VkSemaphore) DESTRUIR(DestroyImage, VkImage)
DESTRUIR(FreeMemory, VkDeviceMemory)
F AllocateCommandBuffers(VkDevice, const VkCommandBufferAllocateInfo* a, VkCommandBuffer* o) { for (uint32_t i = 0; i < a->commandBufferCount; ++i) o[i] = (VkCommandBuffer)&cmds[usados++]; return VK_SUCCESS; }
CREAR(ImageView, VkImageViewCreateInfo, VkImageView) CREAR(Sampler, VkSamplerCreateInfo, VkSampler)
CREAR(DescriptorSetLayout, VkDescriptorSetLayoutCreateInfo, VkDescriptorSetLayout) CREAR(DescriptorPool, VkDescriptorPoolCreateInfo, VkDescriptorPool)
CREAR(PipelineLayout, VkPipelineLayoutCreateInfo, VkPipelineLayout) CREAR(ShaderModule, VkShaderModuleCreateInfo, VkShaderModule)
DESTRUIR(DestroyImageView, VkImageView) DESTRUIR(DestroySampler, VkSampler) DESTRUIR(DestroyDescriptorSetLayout, VkDescriptorSetLayout)
DESTRUIR(DestroyDescriptorPool, VkDescriptorPool) DESTRUIR(DestroyPipelineLayout, VkPipelineLayout) DESTRUIR(DestroyShaderModule, VkShaderModule)
DESTRUIR(DestroyPipeline, VkPipeline)
F AllocateDescriptorSets(VkDevice, const VkDescriptorSetAllocateInfo* a, VkDescriptorSet* o) { for (uint32_t i = 0; i < a->descriptorSetCount; ++i) o[i] = (VkDescriptorSet)(++siguiente + 1000); return VK_SUCCESS; }
V UpdateDescriptorSets(VkDevice, uint32_t, const VkWriteDescriptorSet*, uint32_t, const VkCopyDescriptorSet*) {}
F CreateComputePipelines(VkDevice, VkPipelineCache, uint32_t, const VkComputePipelineCreateInfo*, const VkAllocationCallbacks*, VkPipeline* o) { if (falloMotor) return falloMotor; *o = nuevo<VkPipeline>(); return VK_SUCCESS; }
V CmdBindPipeline(VkCommandBuffer, VkPipelineBindPoint, VkPipeline) {}
V CmdBindDescriptorSets(VkCommandBuffer, VkPipelineBindPoint, VkPipelineLayout, uint32_t, uint32_t, const VkDescriptorSet*, uint32_t, const uint32_t*) {}
V CmdPushConstants(VkCommandBuffer, VkPipelineLayout, VkShaderStageFlags, uint32_t, uint32_t, const void*) {}
V CmdDispatch(VkCommandBuffer, uint32_t, uint32_t, uint32_t) { despachos++; }
V CmdClearColorImage(VkCommandBuffer, VkImage, VkImageLayout, const VkClearColorValue*, uint32_t, const VkImageSubresourceRange*) {}
V CmdFillBuffer(VkCommandBuffer, VkBuffer, VkDeviceSize, VkDeviceSize, uint32_t) {}
V CmdCopyBufferToImage(VkCommandBuffer, VkBuffer, VkImage, VkImageLayout, uint32_t, const VkBufferImageCopy*) {}
F BeginCommandBuffer(VkCommandBuffer, const VkCommandBufferBeginInfo*) { return VK_SUCCESS; }
F EndCommandBuffer(VkCommandBuffer) { return VK_SUCCESS; }
V CmdPipelineBarrier(VkCommandBuffer, VkPipelineStageFlags, VkPipelineStageFlags, VkDependencyFlags, uint32_t, const VkMemoryBarrier*, uint32_t, const VkBufferMemoryBarrier*, uint32_t n, const VkImageMemoryBarrier* b) {
    for (uint32_t i = 0; i < n; ++i) if ((uint64_t)b[i].image <= 8) capaFinal = b[i].newLayout; }
V CmdCopyImage(VkCommandBuffer, VkImage, VkImageLayout, VkImage, VkImageLayout, uint32_t, const VkImageCopy*) { copias++; }
V CmdCopyImageToBuffer(VkCommandBuffer, VkImage, VkImageLayout, VkBuffer, uint32_t, const VkBufferImageCopy*) {}
V CmdResetQueryPool(VkCommandBuffer, VkQueryPool, uint32_t, uint32_t) {}
V CmdWriteTimestamp(VkCommandBuffer, VkPipelineStageFlagBits, VkQueryPool, uint32_t) {}
F GetQueryPoolResults(VkDevice, VkQueryPool, uint32_t, uint32_t, size_t, void*, VkDeviceSize, VkQueryResultFlags) { return VK_SUCCESS; }
F ResetFences(VkDevice, uint32_t, const VkFence*) { return VK_SUCCESS; }
F WaitForFences(VkDevice, uint32_t, const VkFence*, VkBool32, uint64_t) { return vallaBloqueada ? VK_TIMEOUT : VK_SUCCESS; }
F SetData(VkDevice, void* o) { ((Obj*)o)->tabla = &t_dev; return VK_SUCCESS; }

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL gdpa(VkDevice, const char* n) {
#define N(f) if (!strcmp(n, "vk" #f)) return (PFN_vkVoidFunction)f;
    N(DestroyDevice) N(GetDeviceQueue) N(CreateSwapchainKHR) N(DestroySwapchainKHR) N(GetSwapchainImagesKHR)
    N(QueuePresentKHR) N(AcquireNextImageKHR) N(QueueSubmit) N(CreateImage) N(DestroyImage) N(GetImageMemoryRequirements)
    N(BindImageMemory) N(AllocateMemory) N(FreeMemory) N(MapMemory) N(CreateBuffer) N(DestroyBuffer)
    N(GetBufferMemoryRequirements) N(BindBufferMemory) N(CreateCommandPool) N(DestroyCommandPool)
    N(AllocateCommandBuffers) N(BeginCommandBuffer) N(EndCommandBuffer) N(CmdPipelineBarrier) N(CmdCopyImage)
    N(CmdCopyImageToBuffer) N(CmdResetQueryPool) N(CmdWriteTimestamp) N(CreateQueryPool) N(DestroyQueryPool)
    N(GetQueryPoolResults) N(CreateFence) N(DestroyFence) N(ResetFences) N(WaitForFences) N(CreateSemaphore) N(DestroySemaphore)
    N(CreateImageView) N(DestroyImageView) N(CreateSampler) N(DestroySampler) N(CreateDescriptorSetLayout) N(DestroyDescriptorSetLayout)
    N(CreateDescriptorPool) N(DestroyDescriptorPool) N(AllocateDescriptorSets) N(UpdateDescriptorSets) N(CreatePipelineLayout)
    N(DestroyPipelineLayout) N(CreateShaderModule) N(DestroyShaderModule) N(CreateComputePipelines) N(DestroyPipeline)
    N(CmdBindPipeline) N(CmdBindDescriptorSets) N(CmdPushConstants) N(CmdDispatch) N(CmdClearColorImage) N(CmdFillBuffer)
    N(CmdCopyBufferToImage)
    return nullptr;
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL gipa(VkInstance, const char* n) {
    N(CreateInstance) N(DestroyInstance) N(CreateDevice) N(GetPhysicalDeviceProperties) N(GetPhysicalDeviceMemoryProperties)
    N(GetPhysicalDeviceQueueFamilyProperties) N(GetPhysicalDeviceSurfaceCapabilitiesKHR)
    N(GetPhysicalDeviceProperties2) N(GetPhysicalDeviceFeatures2) N(EnumerateDeviceExtensionProperties)
    return gdpa(nullptr, n);
}
}  // namespace falso

// Lo que ve el juego a traves de la capa
struct Juego {
    PFN_vkGetInstanceProcAddr gipa;
    PFN_vkGetDeviceProcAddr gdpa;
    VkInstance i{};
    VkDevice d{};
    VkQueue q{};
    VkSwapchainKHR s{};
    template <class T> T f(const char* n) { return (T)gdpa(d, n); }

    VkPhysicalDeviceFeatures2 pide{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};

    enum { Normal, SinFunciones, RechazaFunciones };
    Juego(const VkNegotiateLayerInterface& n, const char* modo, int gpu = Normal) : gipa(n.pfnGetInstanceProcAddr), gdpa(n.pfnGetDeviceProcAddr) {
        falso::reiniciar();
        falso::sinFunciones = gpu == SinFunciones;
        falso::rechazaFunciones = gpu == RechazaFunciones;
        poner("ENTRELUZ_MODO", modo);
        VkLayerInstanceLink li{nullptr, falso::gipa, nullptr};
        VkLayerInstanceCreateInfo ei{VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO, nullptr, VK_LAYER_LINK_INFO, {}};
        ei.u.pLayerInfo = &li;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, &ei};
        ((PFN_vkCreateInstance)gipa(nullptr, "vkCreateInstance"))(&ci, nullptr, &i);
        VkLayerDeviceLink ld{nullptr, falso::gipa, falso::gdpa};
        VkLayerDeviceCreateInfo cb{VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO, nullptr, VK_LOADER_DATA_CALLBACK, {}};
        cb.u.pfnSetDeviceLoaderData = falso::SetData;
        VkLayerDeviceCreateInfo ed{VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO, &cb, VK_LAYER_LINK_INFO, {}};
        ed.u.pLayerInfo = &ld;
        pide.features.geometryShader = VK_TRUE;
        ed.pNext = &cb;
        cb.pNext = &pide;
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &ed};
        ((PFN_vkCreateDevice)gipa(i, "vkCreateDevice"))((VkPhysicalDevice)&falso::fis, &di, nullptr, &d);
        f<PFN_vkGetDeviceQueue>("vkGetDeviceQueue")(d, 0, 0, &q);
    }
    VkResult cadena() {
        VkSwapchainCreateInfoKHR c{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        c.imageExtent = {1920, 1080};
        c.imageFormat = VK_FORMAT_B8G8R8A8_UNORM;
        c.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        c.minImageCount = 3;
        c.imageArrayLayers = 1;
        c.presentMode = VK_PRESENT_MODE_IMMEDIATE_KHR;
        return f<PFN_vkCreateSwapchainKHR>("vkCreateSwapchainKHR")(d, &c, nullptr, &s);
    }
    const VkSemaphore propio = (VkSemaphore)77;
    VkPresentInfoKHR info{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    uint32_t imagen = 0;
    VkResult presentar() {
        info.waitSemaphoreCount = 1;
        info.pWaitSemaphores = &propio;
        info.swapchainCount = 1;
        info.pSwapchains = &s;
        info.pImageIndices = &imagen;
        const VkResult r = f<PFN_vkQueuePresentKHR>("vkQueuePresentKHR")(q, &info);
        imagen = (imagen + 1) % 3;
        return r;
    }
    bool intacta() const {
        return falso::infoPresentar == &info && falso::esperaPresentar == std::vector<VkSemaphore>{propio};
    }
    ~Juego() {
        if (s) f<PFN_vkDestroySwapchainKHR>("vkDestroySwapchainKHR")(d, s, nullptr);
        f<PFN_vkDestroyDevice>("vkDestroyDevice")(d, nullptr);
        ((PFN_vkDestroyInstance)gipa(i, "vkDestroyInstance"))(i, nullptr);
    }
};

using Lista = std::vector<uint32_t>;

static void generacion(const VkNegotiateLayerInterface& n) {
    poner("ENTRELUZ_HZ", "100000");  // sin frenos apreciables: aqui no se mide el ritmo
    const auto original = [] {
        return falso::uso == VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT && falso::minimo == 3 && falso::modoCadena == VK_PRESENT_MODE_IMMEDIATE_KHR;
    };
    for (const char* motor : {"fsr3", "entreluz"}) {
        poner("ENTRELUZ_MOTOR", motor);
        const std::string q = std::string("genera (") + motor + "): ";
        {
            Juego j(n, "genera");
            comprobar(falso::pidioFunciones && falso::pidioRobustez && !j.pide.features.shaderStorageImageExtendedFormats && j.pide.features.geometryShader,
                      q + "pide al dispositivo lo que falta y deja intactas las estructuras del juego");
            j.cadena();
            comprobar(falso::modoCadena == VK_PRESENT_MODE_FIFO_KHR && falso::minimo == 5 && (falso::uso & 3) == 3, q + "cadena FIFO con dos imagenes mas");
            falso::libre = 3;
            j.presentar();
            comprobar(falso::presentadas == Lista{0} && falso::envios == 1 && falso::senales.size() == 1, q + "el primer fotograma sale solo");
            bool ok = true;
            for (int k = 1; k < 200; ++k) {
                falso::presentadas.clear(); falso::esperasPresentar.clear();
                const uint32_t real = j.imagen;
                falso::libre = 3 + uint32_t(k) % 2;
                ok &= j.presentar() == VK_SUCCESS && falso::presentadas == Lista{falso::libre, real} && falso::envios == k + 1 &&
                      falso::esperaEnvio.size() == 2 && falso::esperaEnvio[0] == j.propio && falso::senales.size() == 2 &&
                      falso::esperasPresentar[0] == std::vector<VkSemaphore>{falso::senales[1]} &&
                      falso::esperasPresentar[1] == std::vector<VkSemaphore>{falso::senales[0]} && falso::capaFinal == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            }
            comprobar(ok, q + "199 veces: intermedio y luego real, cada uno con su semaforo");
            falso::falloAdquirir = VK_TIMEOUT;
            falso::presentadas.clear();
            j.presentar();
            comprobar(falso::presentadas.size() == 1, q + "sin imagen libre, sale solo el real");
            falso::falloAdquirir = VK_SUCCESS;
            j.presentar();
            comprobar(falso::presentadas.size() == 3, q + "y despues retoma los intermedios");
            falso::falloAdquirir = VK_ERROR_OUT_OF_DATE_KHR;
            j.presentar();
            comprobar(j.intacta(), q + "cadena caducada: pasa la llamada original");
            falso::falloAdquirir = VK_SUCCESS;
            falso::presentadas.clear();
            j.presentar();
            comprobar(falso::presentadas.size() == 1, q + "tras un hueco no mezcla fotogramas ya mostrados");
            falso::vallaBloqueada = true;
            for (int k = 0; k < 5; ++k) j.presentar();
            comprobar(j.intacta(), q + "si la GPU va retrasada, pasa la llamada original");
            falso::vallaBloqueada = false;
            for (VkResult r : {VK_SUBOPTIMAL_KHR, VK_ERROR_OUT_OF_DATE_KHR, VK_ERROR_DEVICE_LOST}) {
                falso::falloPresentar = r;
                comprobar(j.presentar() == r, q + "devuelve al juego el resultado " + std::to_string(r));
            }
        }
        comprobar(falso::vivos == 0, q + "libera todo lo que crea");
        for (int caso = 0; caso < 2; ++caso) {
            Juego j(n, "genera");
            j.cadena(); j.presentar(); j.presentar();
            (caso ? falso::falloIntermedio : falso::falloEnvio) = VK_ERROR_OUT_OF_DEVICE_MEMORY;
            const VkResult r = j.presentar();
            comprobar(r == VK_SUCCESS && (caso ? falso::presentadas.back() != falso::libre : j.intacta()),
                      q + (caso ? "si falla el intermedio, el real sale igual" : "si el envio falla, pasa la llamada original"));
            falso::falloEnvio = falso::falloIntermedio = VK_SUCCESS;
            j.presentar();
            comprobar(j.intacta(), q + "y se queda apagada");
        }
    }
    {
        Juego j(n, "genera", Juego::RechazaFunciones);
        j.cadena(); j.presentar();
        comprobar(j.d && !falso::pidioFunciones && original() && j.intacta(), "genera: si se rechaza el dispositivo, repite el original y no toca nada");
    }
    {
        Juego j(n, "genera", Juego::SinFunciones);
        j.cadena(); j.presentar();
        comprobar(original() && j.intacta(), "genera: GPU sin las funciones necesarias, no toca nada");
    }
    for (int caso = 0; caso < 4; ++caso) {
        Juego j(n, "genera");
        const char* que[] = {"no se crea el motor", "falta memoria", "la pantalla no permite copiar", "se rechaza la cadena"};
        if (caso == 0) falso::falloMotor = VK_ERROR_OUT_OF_HOST_MEMORY;
        if (caso == 1) falso::falloImagen = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        if (caso == 2) falso::sinPermiso = true;
        if (caso == 3) falso::falloCadenaConCopia = VK_ERROR_INITIALIZATION_FAILED;
        const VkResult r = j.cadena();
        j.presentar();
        comprobar(r == VK_SUCCESS && original() && j.intacta(), std::string("genera: ") + que[caso] + ", el juego recibe su cadena original");
    }
    comprobar(falso::vivos == 0, "genera: libera todo tambien despues de los fallos");
    poner("ENTRELUZ_HZ", "");
    poner("ENTRELUZ_MOTOR", "");
}

// Simula un juego que tarda "juego" ms por fotograma sin generar, y "extra" ms mas al
// generar, durante "seg" segundos. Devuelve dibujados, mostrados y la cola maxima en ms.
struct Simulado { double dibujados, mostrados, cola; int cambios; };
static Simulado simular(capa::Ritmo& r, double& t, double juego, double extra, double seg) {
    const double fin = t + seg, inicio = t;
    double n = 0, m = 0, cola = 0;
    int cambios = 0;
    bool antes = r.generando();
    for (; t < fin; ++n) {
        const bool g = r.decidir(int64_t(t * 1e9));
        cambios += g != antes;
        antes = g;
        m += g ? 2 : 1;
        if (g) r.enPantalla(int64_t(t * 1e9));
        cola = std::max(cola, double(r.enPantalla(int64_t(t * 1e9))) / 1e6 - t * 1e3);
        const double libre = double(r.espera(int64_t(t * 1e9))) / 1e9;
        t += std::max(libre, (juego + (g ? extra : 0)) / 1e3);
    }
    // Lo que "espera" cuenta como tiempo libre aqui ya incluye el trabajo del juego.
    return {n / (t - inicio), m / (t - inicio), cola, cambios};
}

static void ritmo() {
    using capa::Ritmo;
    auto cerca = [](double a, double b, double m) { return std::fabs(a - b) <= m; };
    {
        Ritmo r(Ritmo::Siempre, 120);
        double t = 1;
        const Simulado s = simular(r, t, 3, 5, 20);
        comprobar(cerca(s.dibujados, 59.7, .3) && cerca(s.mostrados, 119.4, .6) && s.cola < 12, "ritmo: un juego rapido queda a medio refresco, sin formar cola");
        const Simulado l = simular(r, t, 18, 4, 20);
        comprobar(cerca(l.dibujados, 45.5, .3) && cerca(l.mostrados, 91, .6) && l.cola < 12, "ritmo: a un juego lento no lo frena");
    }
    {
        Ritmo r(Ritmo::Turnos, 120);
        double t = 1;
        const Simulado a = simular(r, t, 18, 4, 9.9), b = simular(r, t, 18, 4, 10);
        comprobar(cerca(a.mostrados / a.dibujados, 2, .02) && cerca(b.mostrados / b.dibujados, 1, .02), "ritmo: turnos de 10 s con y sin generar");
    }
    {
        Ritmo r(Ritmo::Auto, 120);
        double t = 1;
        const Simulado rapido = simular(r, t, 7.4, 5, 30);
        comprobar(rapido.cambios == 0 && cerca(rapido.dibujados, 119.4, .6), "auto: a 135 FPS no genera");
        simular(r, t, 18, 4, 3);
        const Simulado lento = simular(r, t, 18, 4, 60);
        comprobar(r.generando() && lento.cambios == 0, "auto: a 55 FPS genera y no va dando saltos");
        const Simulado carga = simular(r, t, 300, 0, 10);
        comprobar(!r.generando() && carga.cambios == 1, "auto: en una carga a 3 FPS se aparta");
    }
    {
        Ritmo r(Ritmo::Auto, 60);
        double t = 1;
        comprobar(simular(r, t, 25, 4, 20).cambios == 0 && !r.generando(), "auto: en una pantalla de 60 Hz no genera");
    }
}

static int simulada(const char* ruta) {
    void* b = abrir(ruta);
    auto negociar = b ? (PFN_vkNegotiateLoaderLayerInterfaceVersion)simbolo(b, "vkNegotiateLoaderLayerInterfaceVersion") : nullptr;
    comprobar(negociar != nullptr, "la biblioteca carga y exporta la entrada");
    if (!negociar) return 1;
    VkNegotiateLayerInterface n{LAYER_NEGOTIATE_INTERFACE_STRUCT, nullptr, 2, nullptr, nullptr, nullptr};
    comprobar(negociar(&n) == VK_SUCCESS && n.pfnGetInstanceProcAddr && n.pfnGetDeviceProcAddr, "negocia con el cargador");

    {
        Juego j(n, "no");
        comprobar(j.f<PFN_vkVoidFunction>("vkQueuePresentKHR") == (PFN_vkVoidFunction)falso::QueuePresentKHR,
                  "no: el juego habla directamente con el controlador");
    }
    {
        Juego j(n, "paso");
        j.cadena();
        comprobar(falso::uso == VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, "paso: la cadena se crea sin cambios");
        j.presentar();
        comprobar(j.intacta() && falso::envios == 0, "paso: la presentacion pasa intacta y no envia nada");
        for (VkResult r : {VK_SUBOPTIMAL_KHR, VK_ERROR_OUT_OF_DATE_KHR, VK_ERROR_DEVICE_LOST}) {
            falso::falloPresentar = r;
            comprobar(j.presentar() == r, "paso: devuelve al juego el resultado " + std::to_string(r));
        }
        uint32_t i = 0;
        comprobar(j.f<PFN_vkAcquireNextImageKHR>("vkAcquireNextImageKHR")(j.d, j.s, 0, VK_NULL_HANDLE, VK_NULL_HANDLE, &i) ==
                      VK_SUBOPTIMAL_KHR && i == 1, "paso: adquirir no cambia nada");
        comprobar(!j.f<PFN_vkVoidFunction>("vkAcquireNextImage2KHR"), "paso: no inventa funciones que faltan");
    }
    {
        Juego j(n, "copia");
        j.cadena();
        comprobar(falso::uso == (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT), "copia: pide permiso de copia");
        bool ok = true;
        for (int k = 0; k < 200; ++k) {
            j.presentar();
            ok &= falso::copias == k + 1 && falso::esperaEnvio == std::vector<VkSemaphore>{j.propio} &&
                  falso::esperaPresentar == std::vector<VkSemaphore>{falso::senal} && falso::capaFinal == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        }
        comprobar(ok, "copia: 200 fotogramas, juego -> copia -> pantalla en orden");
        falso::falloEnvio = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        comprobar(j.presentar() == VK_SUCCESS && j.intacta(), "copia: si el envio falla, se presenta lo original");
        falso::falloEnvio = VK_SUCCESS;
        j.presentar();
        comprobar(j.intacta(), "copia: tras un fallo se queda apagada");
    }
    comprobar(falso::vivos == 0, "copia: libera todo lo que crea");
    {
        Juego j(n, "copia");
        j.cadena();
        for (int k = 0; k < 3; ++k) j.presentar();
        falso::vallaBloqueada = true;
        j.presentar();
        comprobar(j.intacta() && falso::envios == 3, "copia: si la GPU va retrasada, omite la copia");
        falso::vallaBloqueada = false;
        j.imagen = 0;
        j.presentar();
        comprobar(falso::envios == 4, "copia: y la retoma despues");
        VkSwapchainKHR dos[2] = {j.s, j.s};
        uint32_t ind[2] = {0, 0};
        VkPresentInfoKHR p = j.info;
        p.swapchainCount = 2; p.pSwapchains = dos; p.pImageIndices = ind;
        j.f<PFN_vkQueuePresentKHR>("vkQueuePresentKHR")(j.q, &p);
        comprobar(falso::infoPresentar == &p, "copia: dos cadenas a la vez pasan intactas");
    }
    {
        Juego j(n, "copia");
        falso::sinPermiso = true;
        j.cadena(); j.presentar();
        comprobar(falso::uso == VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT && j.intacta(), "copia: sin permiso, pasa intacta");
    }
    {
        Juego j(n, "copia");
        falso::falloCadenaConCopia = VK_ERROR_INITIALIZATION_FAILED;
        comprobar(j.cadena() == VK_SUCCESS && falso::creaciones == 2 && falso::uso == VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                  "copia: si se rechaza la cadena, repite la original");
        j.presentar();
        comprobar(j.intacta(), "copia: y presenta sin tocar nada");
    }
    {
        Juego j(n, "copia");
        falso::falloImagen = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        comprobar(j.cadena() == VK_SUCCESS, "copia: sin memoria, el juego recibe su cadena");
        j.presentar();
        comprobar(j.intacta(), "copia: y presenta sin tocar nada");
    }
    comprobar(falso::vivos == 0, "libera todo tambien despues de los fallos");
    generacion(n);
    ritmo();
    return g_fallos != 0;
}

// ---------------------------------------------------------------- Vulkan real

// Textura con detalle que se desplaza kPaso pixeles por fotograma: el intermedio
// correcto se conoce, es la misma textura a medio camino.
constexpr uint32_t kPaso = 8, kMargen = 1024;
static uint8_t textura(uint32_t x, uint32_t y, uint32_t canal) {
    const double u = x * (0.05 + 0.013 * canal), v = y * 0.07;
    const double onda = std::sin(u) * std::cos(v) + 0.6 * std::sin(0.31 * u + 0.4 * v + canal) + 0.4 * std::sin(0.011 * x * 7 + 0.09 * y);
    return uint8_t(std::clamp(128 + 55 * onda + (((x / 32) ^ (y / 32)) & 1 ? 18 : -18), 0.0, 255.0));
}

struct Ppm { uint32_t w = 0, h = 0; std::vector<uint8_t> p; };
static bool leerPpm(const std::string& ruta, Ppm& i) {
    std::ifstream f(ruta, std::ios::binary);
    std::string t;
    int m = 0;
    if (!(f >> t >> i.w >> i.h >> m) || t != "P6" || i.w > 8192 || i.h > 8192) return false;
    f.get();
    i.p.resize((size_t)i.w * i.h * 3);
    f.read((char*)i.p.data(), (std::streamsize)i.p.size());
    return (size_t)f.gcount() == i.p.size();
}
// Error medio, en dB, entre a(x) y b(x + d), sin contar los bordes ni la marca.
static double parecido(const Ppm& a, const Ppm& b, int d) {
    double s = 0, n = 0;
    for (uint32_t y = 48; y + 48 < a.h; y += 3)
        for (uint32_t x = 64; x + 64 < a.w; ++x)
            for (int c = 0; c < 3; ++c, ++n) {
                const double e = double(a.p[3 * ((size_t)y * a.w + x) + (size_t)c]) - b.p[3 * ((size_t)y * a.w + x + (size_t)d) + (size_t)c];
                s += e * e;
            }
    return s ? 10 * std::log10(255.0 * 255.0 * n / s) : 99;
}

static int real(const char* registro) {
    const char* const modo = getenv("ENTRELUZ_MODO") ? getenv("ENTRELUZ_MODO") : "paso";
    const bool generar = !strcmp(modo, "genera") || !strcmp(modo, "prueba") || !strcmp(modo, "auto");
    const std::string capturas = std::string(registro[0] == '-' && getenv("ENTRELUZ_REGISTRO") ? getenv("ENTRELUZ_REGISTRO") : registro) + "-capturas";
    if (generar) {
        std::error_code e;
        std::filesystem::create_directories(capturas, e);
        poner("ENTRELUZ_CAPTURAS", capturas.c_str());
        poner("ENTRELUZ_CAPTURAS_MS", "700");
    }
    if (!strcmp(registro, "-")) registro = getenv("ENTRELUZ_REGISTRO");
    if (!registro) { puts("[FALLO] la capa no esta activada"); return 1; }
    remove(registro);
#ifdef _WIN32
    void* b = abrir("vulkan-1.dll");
#elif defined(__APPLE__)
    void* b = abrir("libvulkan.1.dylib");
    if (!b) b = abrir("/opt/homebrew/lib/libvulkan.1.dylib");
#else
    void* b = abrir("libvulkan.so.1");
#endif
    if (!b) { puts("sin cargador de Vulkan"); return 77; }
    const auto gipa = (PFN_vkGetInstanceProcAddr)simbolo(b, "vkGetInstanceProcAddr");
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_1;
    std::vector<const char*> ext{"VK_KHR_surface",
#ifdef _WIN32
                                 "VK_KHR_win32_surface"};
#else
                                 "VK_EXT_headless_surface"};
#endif
    VkInstanceCreateInfo ii{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ii.pApplicationInfo = &app;
#ifdef __APPLE__
    ext.push_back("VK_KHR_portability_enumeration");
    ii.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif
    ii.enabledExtensionCount = (uint32_t)ext.size();
    ii.ppEnabledExtensionNames = ext.data();
    VkInstance ins{};
    VkResult r = ((PFN_vkCreateInstance)gipa(nullptr, "vkCreateInstance"))(&ii, nullptr, &ins);
    printf("vkCreateInstance: %d\n", r);
    if (r != VK_SUCCESS) return 77;
#define I(n) const auto n = (PFN_##n)gipa(ins, #n)
    I(vkEnumeratePhysicalDevices); I(vkGetPhysicalDeviceMemoryProperties); I(vkGetPhysicalDeviceProperties); I(vkCreateDevice); I(vkGetDeviceProcAddr);
    I(vkDestroySurfaceKHR); I(vkDestroyInstance); I(vkGetPhysicalDeviceSurfaceSupportKHR); I(vkEnumerateDeviceExtensionProperties);
    uint32_t n = 1;
    VkPhysicalDevice f{};
    vkEnumeratePhysicalDevices(ins, &n, &f);
    if (!f) { puts("sin GPU"); vkDestroyInstance(ins, nullptr); return 77; }
    VkPhysicalDeviceProperties prop;
    vkGetPhysicalDeviceProperties(f, &prop);
    const bool porCpu = prop.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
    VkSurfaceKHR sup{};
#ifdef _WIN32
    I(vkCreateWin32SurfaceKHR);
    WNDCLASSA cl{};
    cl.lpfnWndProc = DefWindowProcA;
    cl.hInstance = GetModuleHandleA(nullptr);
    cl.lpszClassName = "entreluz-prueba";
    RegisterClassA(&cl);
    HWND vent = CreateWindowA(cl.lpszClassName, "Entreluz: prueba", WS_POPUP | WS_VISIBLE, 40, 40, 1280, 720, nullptr, nullptr, cl.hInstance, nullptr);
    VkWin32SurfaceCreateInfoKHR hi{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR, nullptr, 0, cl.hInstance, vent};
    r = vkCreateWin32SurfaceKHR(ins, &hi, nullptr, &sup);
#else
    I(vkCreateHeadlessSurfaceEXT);
    VkHeadlessSurfaceCreateInfoEXT hi{VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};
    r = vkCreateHeadlessSurfaceEXT(ins, &hi, nullptr, &sup);
#endif
    VkBool32 vale = VK_FALSE;
    if (r == VK_SUCCESS) vkGetPhysicalDeviceSurfaceSupportKHR(f, 0, sup, &vale);
    if (!vale) { puts("la familia 0 no puede presentar"); return 77; }
    std::vector<const char*> de{"VK_KHR_swapchain"};
    vkEnumerateDeviceExtensionProperties(f, nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> todas(n);
    vkEnumerateDeviceExtensionProperties(f, nullptr, &n, todas.data());
    for (auto& e : todas) if (!strcmp(e.extensionName, "VK_KHR_portability_subset")) de.push_back("VK_KHR_portability_subset");
    const float uno = 1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, 0, 1, &uno};
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.queueCreateInfoCount = 1;
    di.pQueueCreateInfos = &qi;
    di.enabledExtensionCount = (uint32_t)de.size();
    di.ppEnabledExtensionNames = de.data();
    VkDevice d{};
    r = vkCreateDevice(f, &di, nullptr, &d);
    comprobar(r == VK_SUCCESS, "crear dispositivo a traves de la capa");
    if (r != VK_SUCCESS) return 1;
#define D(n) const auto n = (PFN_##n)vkGetDeviceProcAddr(d, #n)
    D(vkGetDeviceQueue); D(vkCreateSwapchainKHR); D(vkGetSwapchainImagesKHR); D(vkCreateCommandPool); D(vkAllocateCommandBuffers);
    D(vkBeginCommandBuffer); D(vkEndCommandBuffer); D(vkCmdPipelineBarrier); D(vkCmdClearColorImage); D(vkQueueSubmit);
    D(vkQueuePresentKHR); D(vkAcquireNextImageKHR); D(vkCreateSemaphore); D(vkCreateFence); D(vkWaitForFences); D(vkResetFences);
    D(vkDeviceWaitIdle); D(vkDestroySwapchainKHR); D(vkDestroyCommandPool); D(vkDestroySemaphore); D(vkDestroyFence); D(vkDestroyDevice);
    D(vkCreateBuffer); D(vkDestroyBuffer); D(vkGetBufferMemoryRequirements); D(vkAllocateMemory); D(vkFreeMemory); D(vkBindBufferMemory);
    D(vkMapMemory); D(vkCmdCopyBufferToImage);
    VkQueue q{};
    vkGetDeviceQueue(d, 0, 0, &q);
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, 0};
    VkCommandPool pool{};
    vkCreateCommandPool(d, &pi, nullptr, &pool);
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    VkCommandBuffer cmd{};
    vkAllocateCommandBuffers(d, &ai, &cmd);
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence valla{};
    vkCreateFence(d, &fi, nullptr, &valla);
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    std::vector<VkSemaphore> sem(20);
    for (auto& s : sem) vkCreateSemaphore(d, &si, nullptr, &s);

    VkBuffer buf{};
    VkDeviceMemory mem{};
    constexpr uint32_t kFila = 1280 + kMargen;
    if (generar) {
        VkBufferCreateInfo b2{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        b2.size = (VkDeviceSize)kFila * 720 * 4;
        b2.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        vkCreateBuffer(d, &b2, nullptr, &buf);
        VkMemoryRequirements q2;
        vkGetBufferMemoryRequirements(d, buf, &q2);
        VkPhysicalDeviceMemoryProperties mp;
        vkGetPhysicalDeviceMemoryProperties(f, &mp);
        uint32_t tipo = 0;
        while (tipo < mp.memoryTypeCount && !((q2.memoryTypeBits >> tipo & 1) && (mp.memoryTypes[tipo].propertyFlags & 6) == 6)) ++tipo;
        VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, q2.size, tipo};
        void* v = nullptr;
        if (vkAllocateMemory(d, &ma, nullptr, &mem) || vkBindBufferMemory(d, buf, mem, 0) || vkMapMemory(d, mem, 0, VK_WHOLE_SIZE, 0, &v)) return 1;
        for (uint32_t y = 0; y < 720; ++y)
            for (uint32_t x = 0; x < kFila; ++x) {
                const uint8_t c4[4] = {textura(x, y, 0), textura(x, y, 1), textura(x, y, 2), 255};
                memcpy((uint8_t*)v + ((size_t)y * kFila + x) * 4, c4, 4);
            }
    }

    const int trabajo = getenv("PRUEBA_TRABAJO_MS") ? atoi(getenv("PRUEBA_TRABAJO_MS")) : 4;  // lo que tarda el juego simulado
    VkSwapchainKHR vieja{};
    bool todo = true;
    // Dos cadenas seguidas de distinto tamano, como al cambiar la ventana.
    const VkExtent2D tamanos[2] = {{1280, 720}, {960, 540}};
    for (int vuelta = 0; vuelta < 2; ++vuelta) {
#ifdef _WIN32
        SetWindowPos(vent, HWND_TOP, 40, 40, (int)tamanos[vuelta].width, (int)tamanos[vuelta].height, SWP_NOACTIVATE);
#endif
        VkSwapchainCreateInfoKHR c{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        c.surface = sup;
        c.minImageCount = 3;
        c.imageFormat = VK_FORMAT_B8G8R8A8_UNORM;
        c.imageExtent = tamanos[vuelta];
        c.imageArrayLayers = 1;
        c.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        c.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
        c.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        c.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        c.oldSwapchain = vieja;
        VkSwapchainKHR s{};
        r = vkCreateSwapchainKHR(d, &c, nullptr, &s);
        comprobar(r == VK_SUCCESS, "crear cadena " + std::to_string(c.imageExtent.width));
        if (r != VK_SUCCESS) return 1;
        if (vieja) vkDestroySwapchainKHR(d, vieja, nullptr);
        vieja = s;
        VkImage im[8];
        n = 8;
        vkGetSwapchainImagesKHR(d, s, &n, im);
        const auto fin = std::chrono::steady_clock::now() + std::chrono::milliseconds(2500);
        for (int k = 0; std::chrono::steady_clock::now() < fin; ++k) {
            uint32_t i = 0;
#ifdef _WIN32
            for (MSG m; PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageA(&m);
#endif
            r = vkAcquireNextImageKHR(d, s, UINT64_MAX, sem[8 + k % 8], VK_NULL_HANDLE, &i);
            todo &= r >= 0;
            VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            vkBeginCommandBuffer(cmd, &bi);
            VkImageMemoryBarrier x{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                                   VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_QUEUE_FAMILY_IGNORED,
                                   VK_QUEUE_FAMILY_IGNORED, im[i], {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &x);
            // Color conocido: 336699 en la primera cadena y cc8800 en la segunda.
            VkClearColorValue col = vuelta ? VkClearColorValue{{0.8f, 136 / 255.f, 0, 1}} : VkClearColorValue{{0.2f, 0.4f, 0.6f, 1}};
            if (generar) {
                VkBufferImageCopy z{};
                z.bufferOffset = 4 * (uint32_t(k) * kPaso % kMargen);
                z.bufferRowLength = kFila;
                z.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                z.imageExtent = {c.imageExtent.width, c.imageExtent.height, 1};
                vkCmdCopyBufferToImage(cmd, buf, im[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &z);
            } else vkCmdClearColorImage(cmd, im[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &col, 1, &x.subresourceRange);
            x.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; x.dstAccessMask = 0;
            x.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; x.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &x);
            vkEndCommandBuffer(cmd);
            const VkPipelineStageFlags et = VK_PIPELINE_STAGE_TRANSFER_BIT;
            VkSubmitInfo e{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 1, &sem[8 + k % 8], &et, 1, &cmd, 1, &sem[i]};
            todo &= vkQueueSubmit(q, 1, &e, valla) == VK_SUCCESS;
            VkPresentInfoKHR p{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 1, &sem[i], 1, &s, &i, nullptr};
            todo &= vkQueuePresentKHR(q, &p) >= 0;
            vkWaitForFences(d, 1, &valla, VK_TRUE, UINT64_MAX);
            vkResetFences(d, 1, &valla);
            std::this_thread::sleep_for(std::chrono::milliseconds(trabajo));
        }
        vkDeviceWaitIdle(d);
    }
    comprobar(todo, "todas las llamadas del juego terminan bien");
    vkDestroySwapchainKHR(d, vieja, nullptr);
    for (auto s : sem) vkDestroySemaphore(d, s, nullptr);
    vkDestroyFence(d, valla, nullptr);
    if (buf) vkDestroyBuffer(d, buf, nullptr), vkFreeMemory(d, mem, nullptr);
    vkDestroyCommandPool(d, pool, nullptr);
    vkDestroyDevice(d, nullptr);
    vkDestroySurfaceKHR(ins, sup, nullptr);
    vkDestroyInstance(ins, nullptr);

    std::ifstream a(registro);
    const std::string t((std::istreambuf_iterator<char>(a)), {});
    comprobar(!t.empty(), "la capa se cargo y dejo registro");
    if (generar) {
        comprobar(t.find("generacion apagada") == t.npos, "la generacion no se apago");
        // Medias de los segundos que generaron y de los que no
        double dib[2]{}, mos[2]{}, seg[2]{}, gpu = 0, retraso = 0;
        int repetidos = 0;
        std::istringstream lineas(t);
        for (std::string l; std::getline(lineas, l);) {
            if (l.empty() || l[0] < '0' || l[0] > '9') continue;
            std::istringstream campos(l);
            std::vector<std::string> v;
            for (std::string x; std::getline(campos, x, '\t');) v.push_back(x);
            if (v.size() < 23) continue;
            repetidos += atoi(v[22].c_str());
            const int g = atof(v[15].c_str()) > 0.5 * atof(v[1].c_str());
            dib[g] += atof(v[1].c_str()); mos[g] += atof(v[16].c_str()); seg[g]++;
            if (g) gpu += atof(v[17].c_str()), retraso += atof(v[19].c_str());
        }
        for (int g = 0; g < 2; ++g) if (seg[g]) dib[g] /= seg[g], mos[g] /= seg[g];
        if (seg[1]) printf("generando: %.1f FPS dibujados, %.1f mostrados, %.2f ms de GPU, %.1f ms de retraso calculado\n", dib[1], mos[1], gpu / seg[1], retraso / seg[1]);
        if (seg[0]) printf("sin generar: %.1f FPS dibujados\n", dib[0]);
        if (strcmp(modo, "auto")) comprobar(seg[1] > 0 && mos[1] > 1.8 * dib[1], "se muestran intermedios");
        if (strcmp(modo, "auto")) comprobar(!repetidos, "ningun generado repite un fotograma real, tampoco al reanudar");
        if (!strcmp(modo, "prueba")) comprobar(seg[0] > 0, "alterna tramos con y sin generar");
        // Sin GPU, generar tarda mas que un fotograma: el retraso no dice nada de la capa
        if (seg[1] && !porCpu) comprobar(retraso / seg[1] < 60, "no se forma cola");
        int buenas = 0, vistas = 0;
        for (int k = 1; k <= 6; ++k) {
            Ppm a2, g, b2;
            const std::string base = capturas + "/" + std::to_string(k) + "-";
            if (!leerPpm(base + "anterior.ppm", a2) || !leerPpm(base + "generado.ppm", g) || !leerPpm(base + "actual.ppm", b2)) continue;
            if (parecido(a2, b2, 0) > 40 || parecido(b2, a2, kPaso) < 60) continue;  // vuelta al principio de la textura
            const double bien = parecido(g, a2, kPaso / 2), repetir = parecido(g, a2, 0), actual = parecido(g, b2, 0);
            printf("captura %d (%ux%u): %.1f dB con el intermedio correcto; %.1f con el anterior, %.1f con el actual\n", k, g.w, g.h, bien, repetir, actual);
            vistas++;
            buenas += bien > repetir + 3 && bien > actual + 3;
        }
        if (strcmp(modo, "auto")) comprobar(vistas > 0 && buenas == vistas, "los intermedios quedan a medio camino entre los reales");
        return g_fallos != 0;
    }
    if (!strcmp(modo, "paso") && !trabajo) {
        // Sin nada que calcular, FIFO deja pasar una imagen por refresco: son los Hz de verdad
        double hz = 0;
        std::istringstream lineas(t);
        for (std::string l; std::getline(lineas, l);) {
            double s = 0, fps = 0;
            if (sscanf(l.c_str(), "%lf\t%lf", &s, &fps) == 2 && (!hz || fps < hz)) hz = fps;
        }
        printf("pantalla: %.0f imagenes por segundo\n", hz);
        comprobar(hz >= 90, "la pantalla es bastante rapida para generar (90 o mas)");
    }
    if (!strcmp(modo, "alterna"))
        comprobar(t.find("total sin copia") != t.npos && t.find("total con copia") != t.npos, "alterna tramos con y sin copia");
    if (strcmp(modo, "paso")) comprobar(t.find("\t336699") != t.npos && t.find("\tcc8800") != t.npos, "la copia contiene la imagen del juego en las dos cadenas");
    comprobar(t.find("copia apagada") == t.npos, "la copia no se apago");
    return g_fallos != 0;
}

int main(int n, char** v) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (n == 3 && !strcmp(v[1], "simulada")) return simulada(v[2]);
    if ((n == 3 || n == 4) && !strcmp(v[1], "real")) {
        if (n == 4 && !freopen(v[3], "w", stdout)) return 2;
        setvbuf(stdout, nullptr, _IONBF, 0);
        const int r = real(v[2]);
        printf("RESULTADO: %s\n", r == 0 ? "TODO BIEN" : r == 77 ? "NO SE PUDO PROBAR" : "HAY FALLOS");
        return r;
    }
    puts("uso: prueba_capa simulada <biblioteca> | real <registro.tsv|-> [salida.txt]");
    return 2;
}
