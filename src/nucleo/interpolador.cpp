#include "interpolador.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "corte.comp.h"
#include "flujo.comp.h"
#include "luma.comp.h"
#include "mediana.comp.h"
#include "reducir.comp.h"
#include "sintesis.comp.h"

namespace fg {
namespace {
constexpr uint32_t kCelda = 4;        // igual que CELDA en comun.glsl
constexpr uint32_t kMaxPasos = 64;
constexpr int kSinPadre = 1, kSubpixel = 2;

VkExtent2D mitad(VkExtent2D t) { return {std::max(1u, (t.width + 1) / 2), std::max(1u, (t.height + 1) / 2)}; }
VkExtent2D rejilla(VkExtent2D t) { return {(t.width + kCelda - 1) / kCelda, (t.height + kCelda - 1) / kCelda}; }
}  // namespace

uint32_t Interpolador::nueva(uint32_t ancho, uint32_t alto, VkFormat formato, VkImageUsageFlags extra) {
    VkImageCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    c.imageType = VK_IMAGE_TYPE_2D;
    c.format = formato;
    c.extent = {ancho, alto, 1};
    c.mipLevels = c.arrayLayers = 1;
    c.samples = VK_SAMPLE_COUNT_1_BIT;
    c.tiling = VK_IMAGE_TILING_OPTIMAL;
    c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | extra;
    Imagen im;
    im.tam = {ancho, alto};
    if (VkResult r = vk_.CreateImage(dispositivo_, &c, nullptr, &im.imagen); r != VK_SUCCESS) fallo("vkCreateImage", r);
    imagenes_.push_back(im);
    formatos_.push_back(formato);
    return uint32_t(imagenes_.size() - 1);
}

bool Interpolador::reservarMemoria(PFN_vkGetPhysicalDeviceMemoryProperties obtenerMemoria) {
    // Un solo bloque para todo: menos reservas y vida util mas facil de seguir.
    uint32_t tipos = ~0u;
    std::vector<VkDeviceSize> sitio(imagenes_.size());
    bytes_ = 0;
    for (size_t i = 0; i < imagenes_.size(); i++) {
        VkMemoryRequirements r{};
        vk_.GetImageMemoryRequirements(dispositivo_, imagenes_[i].imagen, &r);
        tipos &= r.memoryTypeBits;
        bytes_ = (bytes_ + r.alignment - 1) / r.alignment * r.alignment;
        sitio[i] = bytes_;
        bytes_ += r.size;
    }
    VkPhysicalDeviceMemoryProperties m{};
    obtenerMemoria(fisico_, &m);
    uint32_t tipo = m.memoryTypeCount;
    for (uint32_t i = 0; i < m.memoryTypeCount && tipo == m.memoryTypeCount; i++)
        if ((tipos >> i & 1) && (m.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) tipo = i;
    if (tipo == m.memoryTypeCount) return fallo("no hay memoria de GPU compatible");

    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    a.allocationSize = bytes_;
    a.memoryTypeIndex = tipo;
    if (VkResult r = vk_.AllocateMemory(dispositivo_, &a, nullptr, &memoria_); r != VK_SUCCESS)
        return fallo("vkAllocateMemory", r);
    for (size_t i = 0; i < imagenes_.size(); i++) {
        if (VkResult r = vk_.BindImageMemory(dispositivo_, imagenes_[i].imagen, memoria_, sitio[i]); r != VK_SUCCESS)
            return fallo("vkBindImageMemory", r);
        VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        v.image = imagenes_[i].imagen;
        v.viewType = VK_IMAGE_VIEW_TYPE_2D;
        v.format = formatos_[i];
        v.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (VkResult r = vk_.CreateImageView(dispositivo_, &v, nullptr, &imagenes_[i].vista); r != VK_SUCCESS)
            return fallo("vkCreateImageView", r);
    }
    return true;
}

bool Interpolador::crearTuberias() {
    VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    s.magFilter = s.minFilter = VK_FILTER_LINEAR;
    s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (VkResult r = vk_.CreateSampler(dispositivo_, &s, nullptr, &muestreador_); r != VK_SUCCESS)
        return fallo("vkCreateSampler", r);

    // Todos los pasos comparten diseno: 0-3 se leen, 4 se escribe.
    VkDescriptorSetLayoutBinding b[5]{};
    for (uint32_t i = 0; i < 5; i++)
        b[i] = {i, i < 4 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1,
                VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo d{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    d.bindingCount = 5;
    d.pBindings = b;
    if (VkResult r = vk_.CreateDescriptorSetLayout(dispositivo_, &d, nullptr, &disenoConjunto_); r != VK_SUCCESS)
        return fallo("vkCreateDescriptorSetLayout", r);

    VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Parametros)};
    VkPipelineLayoutCreateInfo l{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    l.setLayoutCount = 1;
    l.pSetLayouts = &disenoConjunto_;
    l.pushConstantRangeCount = 1;
    l.pPushConstantRanges = &pc;
    if (VkResult r = vk_.CreatePipelineLayout(dispositivo_, &l, nullptr, &disenoTuberia_); r != VK_SUCCESS)
        return fallo("vkCreatePipelineLayout", r);

    VkDescriptorPoolSize t[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 * kMaxPasos},
                                 {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kMaxPasos}};
    VkDescriptorPoolCreateInfo p{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    p.maxSets = kMaxPasos;
    p.poolSizeCount = 2;
    p.pPoolSizes = t;
    if (VkResult r = vk_.CreateDescriptorPool(dispositivo_, &p, nullptr, &reserva_); r != VK_SUCCESS)
        return fallo("vkCreateDescriptorPool", r);

    const struct { const uint32_t* codigo; size_t bytes; } spirv[NumSombreadores] = {
        {luma_comp, sizeof luma_comp},       {reducir_comp, sizeof reducir_comp},
        {flujo_comp, sizeof flujo_comp},     {mediana_comp, sizeof mediana_comp},
        {corte_comp, sizeof corte_comp},     {sintesis_comp, sizeof sintesis_comp}};
    for (int i = 0; i < NumSombreadores; i++) {
        VkShaderModuleCreateInfo m{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        m.codeSize = spirv[i].bytes;
        m.pCode = spirv[i].codigo;
        VkShaderModule modulo;
        if (VkResult r = vk_.CreateShaderModule(dispositivo_, &m, nullptr, &modulo); r != VK_SUCCESS)
            return fallo("vkCreateShaderModule", r);
        VkComputePipelineCreateInfo c{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        c.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                   VK_SHADER_STAGE_COMPUTE_BIT, modulo, "main", nullptr};
        c.layout = disenoTuberia_;
        VkResult r = vk_.CreateComputePipelines(dispositivo_, VK_NULL_HANDLE, 1, &c, nullptr, &tuberias_[i]);
        vk_.DestroyShaderModule(dispositivo_, modulo, nullptr);
        if (r != VK_SUCCESS) return fallo("vkCreateComputePipelines", r);
    }
    return true;
}

bool Interpolador::paso(std::vector<Paso>& lista, Sombreador s, std::vector<uint32_t> lee, uint32_t escribe,
                        VkExtent2D origen, VkExtent2D padre, int radio, int marcas, float a, float b) {
    VkDescriptorSetAllocateInfo d{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    d.descriptorPool = reserva_;
    d.descriptorSetCount = 1;
    d.pSetLayouts = &disenoConjunto_;
    Paso p{};
    if (VkResult r = vk_.AllocateDescriptorSets(dispositivo_, &d, &p.conjunto); r != VK_SUCCESS)
        return fallo("vkAllocateDescriptorSets", r);

    VkDescriptorImageInfo info[5];
    VkWriteDescriptorSet w[5];
    for (uint32_t i = 0; i < 5; i++) {
        // Los huecos sin usar repiten la primera imagen: ningun descriptor queda vacio.
        uint32_t im = i == 4 ? escribe : lee[i < lee.size() ? i : 0];
        info[i] = {i == 4 ? VK_NULL_HANDLE : muestreador_, imagenes_[im].vista, VK_IMAGE_LAYOUT_GENERAL};
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[i].dstSet = p.conjunto;
        w[i].dstBinding = i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = i == 4 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[i].pImageInfo = &info[i];
    }
    vk_.UpdateDescriptorSets(dispositivo_, 5, w, 0, nullptr);

    VkExtent2D t = imagenes_[escribe].tam;
    p.tuberia = tuberias_[s];
    p.parametros = {{int(t.width), int(t.height)}, {int(origen.width), int(origen.height)},
                    {int(padre.width), int(padre.height)}, radio, marcas, {a, b, 0, 0}};
    p.gruposX = s == Corte ? 1 : (t.width + 7) / 8;
    p.gruposY = s == Corte ? 1 : (t.height + 7) / 8;
    lista.push_back(p);
    return true;
}

bool Interpolador::crear(VkPhysicalDevice fisico, VkDevice dispositivo, const TablaVk& vk,
                         PFN_vkGetPhysicalDeviceMemoryProperties obtenerMemoria, const Ajustes& ajustes) {
    destruir();
    vk_ = vk;
    fisico_ = fisico;
    dispositivo_ = dispositivo;
    ajustes_ = ajustes;
    error_.clear();
    if (ajustes.ancho < 64 || ajustes.alto < 64) return fallo("tamano minimo: 64x64");

    const VkFormat f8 = VK_FORMAT_R8G8B8A8_UNORM, fL = VK_FORMAT_R16_SFLOAT, fV = VK_FORMAT_R16G16B16A16_SFLOAT;
    const VkImageUsageFlags alm = VK_IMAGE_USAGE_STORAGE_BIT, sal = VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    const VkExtent2D total{ajustes.ancho, ajustes.alto};
    for (auto& c : color_) c = nueva(total.width, total.height, f8, VK_IMAGE_USAGE_TRANSFER_DST_BIT | sal);
    salida_ = nueva(total.width, total.height, f8, alm | sal);
    corte_ = nueva(1, 1, fV, alm | sal);

    // Nivel 0 = mitad de resolucion. Se baja hasta que el lado corto ronda 34-63 pixeles.
    std::vector<VkExtent2D> tam;
    for (VkExtent2D t = mitad(total);; t = mitad(t)) {
        tam.push_back(t);
        if (std::min(t.width, t.height) < 64 || tam.size() == 7) break;
    }
    niveles_ = uint32_t(tam.size());
    for (VkExtent2D t : tam) {
        for (auto& l : luma_) l.push_back(nueva(t.width, t.height, fL, alm));
        VkExtent2D g = rejilla(t);
        crudo_.push_back(nueva(g.width, g.height, fV, alm));
        flujo_.push_back(nueva(g.width, g.height, fV, alm));
    }
    if (!error_.empty() || !reservarMemoria(obtenerMemoria) || !crearTuberias()) return false;

    for (uint32_t n = 0; n < 2; n++) {
        bool bien = paso(preparar_[n], Luma, {color_[n]}, luma_[n][0], total);
        for (uint32_t i = 1; i < niveles_; i++)
            bien &= paso(preparar_[n], Reducir, {luma_[n][i - 1]}, luma_[n][i], tam[i - 1]);

        const uint32_t ant = 1 - n;
        auto& lista = interpolar_[n];
        for (uint32_t k = niveles_; k-- > 0;) {
            const bool grueso = k == niveles_ - 1;
            const uint32_t padre = grueso ? crudo_[0] : flujo_[k + 1];  // sin padre no se lee
            const VkExtent2D gp = grueso ? VkExtent2D{} : imagenes_[flujo_[k + 1]].tam;
            bien &= paso(lista, Flujo, {luma_[ant][k], luma_[n][k], padre}, crudo_[k], tam[k], gp,
                         grueso ? ajustes.radioGrueso : ajustes.radioFino,
                         (grueso ? kSinPadre : 0) | (k == 0 ? kSubpixel : 0), ajustes.suavidad, ajustes.frenoMovimiento);
            bien &= paso(lista, Mediana, {crudo_[k]}, flujo_[k], imagenes_[crudo_[k]].tam);
        }
        bien &= paso(lista, Corte, {crudo_[0]}, corte_, imagenes_[crudo_[0]].tam, {}, 0, 0, ajustes.umbralCorte);
        bien &= paso(lista, Sintesis, {color_[ant], color_[n], flujo_[0], corte_}, salida_, total,
                     imagenes_[flujo_[0]].tam, 0, 0, ajustes.umbralQuieto);
        if (!bien) return false;
    }
    return true;
}

bool Interpolador::leerCorte(const void* b, float& medida) const {
    uint16_t m[4];
    std::memcpy(m, b, sizeof m);
    auto medio = [](uint16_t v) {  // solo valores normales y cero: basta aqui
        uint32_t e = v >> 10 & 31;
        return e ? float((v & 1023) + 1024) * std::exp2(float(e) - 25.0f) : 0.0f;
    };
    medida = medio(m[1]);
    return medio(m[0]) > 0.5f;
}

void Interpolador::destruir() {
    if (!dispositivo_) return;
    for (auto& t : tuberias_) if (t) vk_.DestroyPipeline(dispositivo_, t, nullptr), t = VK_NULL_HANDLE;
    if (reserva_) vk_.DestroyDescriptorPool(dispositivo_, reserva_, nullptr);
    if (disenoTuberia_) vk_.DestroyPipelineLayout(dispositivo_, disenoTuberia_, nullptr);
    if (disenoConjunto_) vk_.DestroyDescriptorSetLayout(dispositivo_, disenoConjunto_, nullptr);
    if (muestreador_) vk_.DestroySampler(dispositivo_, muestreador_, nullptr);
    for (auto& i : imagenes_) {
        if (i.vista) vk_.DestroyImageView(dispositivo_, i.vista, nullptr);
        if (i.imagen) vk_.DestroyImage(dispositivo_, i.imagen, nullptr);
    }
    if (memoria_) vk_.FreeMemory(dispositivo_, memoria_, nullptr);
    reserva_ = VK_NULL_HANDLE; disenoTuberia_ = VK_NULL_HANDLE; disenoConjunto_ = VK_NULL_HANDLE;
    muestreador_ = VK_NULL_HANDLE; memoria_ = VK_NULL_HANDLE; dispositivo_ = VK_NULL_HANDLE;
    imagenes_.clear(); formatos_.clear(); flujo_.clear(); crudo_.clear();
    for (int i = 0; i < 2; i++) luma_[i].clear(), preparar_[i].clear(), interpolar_[i].clear();
}

void Interpolador::grabarInicio(VkCommandBuffer cmd) {
    std::vector<VkImageMemoryBarrier> b;
    for (auto& i : imagenes_) {
        VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        m.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        m.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        m.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        m.image = i.imagen;
        m.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.push_back(m);
    }
    vk_.CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                           nullptr, uint32_t(b.size()), b.data());
}

void Interpolador::grabar(VkCommandBuffer cmd, const std::vector<Paso>& lista) {
    // Cada paso depende del anterior, asi que una barrera global basta.
    VkMemoryBarrier antes{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    antes.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    antes.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    for (const Paso& p : lista) {
        vk_.CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                               VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &antes, 0, nullptr, 0, nullptr);
        vk_.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.tuberia);
        vk_.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, disenoTuberia_, 0, 1, &p.conjunto, 0, nullptr);
        vk_.CmdPushConstants(cmd, disenoTuberia_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Parametros), &p.parametros);
        vk_.CmdDispatch(cmd, p.gruposX, p.gruposY, 1);
    }
    VkMemoryBarrier fin{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    fin.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    fin.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    vk_.CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &fin, 0,
                           nullptr, 0, nullptr);
}

void Interpolador::grabarPreparar(VkCommandBuffer cmd, uint32_t hueco) { grabar(cmd, preparar_[hueco & 1]); }
void Interpolador::grabarInterpolar(VkCommandBuffer cmd, uint32_t hueco) { grabar(cmd, interpolar_[hueco & 1]); }
}  // namespace fg
