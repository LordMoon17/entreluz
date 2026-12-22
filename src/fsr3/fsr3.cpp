#include "fsr3.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "fsr3_spirv.h"  // generado: tabla kSpirv con todos los shaders

namespace fg {
namespace {
constexpr uint32_t kNiveles = 7;          // piramide del flujo optico de AMD
constexpr uint32_t kBloque = 8;
constexpr uint32_t kFranja = 256;         // separacion entre constantes en el bufer
constexpr uint32_t kMaxPasos = 96;
constexpr uint32_t kLejos = 0x3f800000;   // 1.0f guardado en una imagen r32ui
// Franjas del bufer: 0-6 flujo (una por nivel), 7 su piramide, 8 interpolacion,
// 9 y 10 las piramides de relleno, 11 contadores.
enum { cPiramideFlujo = kNiveles, cInterpolar, cRellenoCampo, cRellenoColor, cContadores, kFranjas };
constexpr float kCerca = 0.1f, kLejosZ = 1000.0f;

struct ConstantesFlujo {
    int32_t tam[2];
    uint32_t nivel, niveles;
    int32_t fotograma;
    uint32_t transferencia;
    float luminancia[2];
};
struct ConstantesPiramideFlujo { uint32_t niveles, grupos, desplazamiento[2], gruposFlujo, relleno[3]; };
struct ConstantesPiramide { uint32_t niveles, grupos, desplazamiento[2]; };
struct ConstantesInterpolar {  // mismo orden que cbFI_t
    int32_t render[2], pantalla[2];
    float pantallaInv[2], cerca, lejos;
    int32_t destino[2], modo, reinicio;
    float vista[4];
    float delta;
    int32_t sinInterfaz, distorsion[2];
    float escalaFlujo[2];
    int32_t bloque;
    uint32_t marcas;
    int32_t renderMax[2], mitad, instancias;
    int32_t rectBase[2], rectTam[2];
    float barra[3];
    uint32_t transferencia;
    float luminancia[2], tanFov, relleno;
    float jitter[2], escalaVectores[2];
};
static_assert(sizeof(ConstantesInterpolar) == 176);

uint32_t dividir(uint32_t a, uint32_t b) { return (a + b - 1) / b; }

// Reflexion minima de SPIR-V: nombre, punto de enlace y tipo de cada recurso.
struct Recurso { uint32_t punto; std::string nombre; VkDescriptorType tipo; };
std::vector<Recurso> reflejar(const uint32_t* w, size_t n) {
    std::map<uint32_t, std::string> nombres;
    std::map<uint32_t, uint32_t> puntos, apunta;
    std::map<uint32_t, VkDescriptorType> tipos;
    std::vector<Recurso> r;
    for (size_t i = 5; i < n;) {
        const uint32_t op = w[i] & 0xffff, largo = w[i] >> 16;
        const uint32_t* a = w + i;
        if (!largo || i + largo > n) break;
        switch (op) {
            case 5: nombres[a[1]] = reinterpret_cast<const char*>(a + 2); break;                                // OpName
            case 71: if (a[2] == 33) puntos[a[1]] = a[3]; break;                                               // Binding
            case 25: tipos[a[1]] = a[7] == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; break;
            case 26: tipos[a[1]] = VK_DESCRIPTOR_TYPE_SAMPLER; break;
            case 27: tipos[a[1]] = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; break;
            case 32: apunta[a[1]] = a[3]; break;                                                               // OpTypePointer
            case 59: {                                                                                         // OpVariable
                auto p = puntos.find(a[2]);
                if (p == puntos.end()) break;
                VkDescriptorType t = a[3] == 2    ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                     : a[3] == 12 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                                                  : tipos[apunta[a[1]]];
                r.push_back({p->second, nombres[a[2]], t});
            }
        }
        i += largo;
    }
    return r;
}
}  // namespace

uint32_t Fsr3::nueva(uint32_t ancho, uint32_t alto, VkFormat formato, VkImageUsageFlags extra, uint32_t niveles) {
    VkImageCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    c.imageType = VK_IMAGE_TYPE_2D;
    c.format = formato;
    c.extent = {std::max(1u, ancho), std::max(1u, alto), 1};
    c.mipLevels = niveles;
    c.arrayLayers = 1;
    c.samples = VK_SAMPLE_COUNT_1_BIT;
    c.tiling = VK_IMAGE_TILING_OPTIMAL;
    c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | extra;
    Imagen im;
    im.formato = formato;
    im.tam = {c.extent.width, c.extent.height};
    im.niveles = niveles;
    if (VkResult r = vk_.CreateImage(dispositivo_, &c, nullptr, &im.imagen); r != VK_SUCCESS) fallo("vkCreateImage", r);
    imagenes_.push_back(im);
    return uint32_t(imagenes_.size() - 1);
}

bool Fsr3::reservar(PFN_vkGetPhysicalDeviceMemoryProperties obtenerMemoria) {
    VkPhysicalDeviceMemoryProperties m{};
    obtenerMemoria(fisico_, &m);
    auto pedir = [&](uint32_t tipos, VkMemoryPropertyFlags quiero, VkDeviceSize bytes, VkDeviceMemory& salida) {
        for (uint32_t i = 0; i < m.memoryTypeCount; i++) {
            if (!(tipos >> i & 1) || (m.memoryTypes[i].propertyFlags & quiero) != quiero) continue;
            VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, bytes, i};
            VkResult r = vk_.AllocateMemory(dispositivo_, &a, nullptr, &salida);
            return r == VK_SUCCESS || fallo("vkAllocateMemory", r);
        }
        return fallo("no hay memoria compatible");
    };

    uint32_t tipos = ~0u;
    std::vector<VkDeviceSize> sitio;
    bytes_ = 0;
    for (auto& i : imagenes_) {
        VkMemoryRequirements r{};
        vk_.GetImageMemoryRequirements(dispositivo_, i.imagen, &r);
        tipos &= r.memoryTypeBits;
        bytes_ = (bytes_ + r.alignment - 1) / r.alignment * r.alignment;
        sitio.push_back(bytes_);
        bytes_ += r.size;
    }
    if (!pedir(tipos, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, bytes_, memoria_)) return false;
    for (size_t n = 0; n < imagenes_.size(); n++) {
        Imagen& i = imagenes_[n];
        if (VkResult r = vk_.BindImageMemory(dispositivo_, i.imagen, memoria_, sitio[n]); r != VK_SUCCESS)
            return fallo("vkBindImageMemory", r);
        i.vistas.assign(i.niveles + 1, VK_NULL_HANDLE);
        for (uint32_t v = 0; v <= i.niveles; v++) {
            VkImageViewCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            c.image = i.imagen;
            c.viewType = VK_IMAGE_VIEW_TYPE_2D;
            c.format = i.formato;
            c.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, v ? v - 1 : 0, v ? 1 : i.niveles, 0, 1};
            if (VkResult r = vk_.CreateImageView(dispositivo_, &c, nullptr, &i.vistas[v]); r != VK_SUCCESS)
                return fallo("vkCreateImageView", r);
        }
    }

    VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    b.size = kFranjas * kFranja;
    b.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (VkResult r = vk_.CreateBuffer(dispositivo_, &b, nullptr, &bufer_); r != VK_SUCCESS) return fallo("vkCreateBuffer", r);
    VkMemoryRequirements r{};
    vk_.GetBufferMemoryRequirements(dispositivo_, bufer_, &r);
    if (!pedir(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, r.size, memoriaBufer_))
        return false;
    void* dir = nullptr;
    if (vk_.BindBufferMemory(dispositivo_, bufer_, memoriaBufer_, 0) != VK_SUCCESS ||
        vk_.MapMemory(dispositivo_, memoriaBufer_, 0, VK_WHOLE_SIZE, 0, &dir) != VK_SUCCESS)
        return fallo("bufer de constantes");
    datos_ = static_cast<uint8_t*>(dir);
    return true;
}

void Fsr3::constantes() {
    std::memset(datos_, 0, kFranjas * kFranja);
    auto poner = [&](uint32_t franja, const auto& c) { std::memcpy(datos_ + franja * kFranja, &c, sizeof c); };
    const int w = int(a_.ancho), h = int(a_.alto), rw = int(render_.width), rh = int(render_.height);
    // fotograma > 5: AMD desactiva el flujo en los primeros de la sesion.
    for (uint32_t n = 0; n < kNiveles; n++)
        poner(n, ConstantesFlujo{{w, h}, n, kNiveles, 100, 0, {0, 0}});
    auto grupos = [](int x, int y) { return dividir(uint32_t(x), 64) * dividir(uint32_t(y), 64); };
    auto niveles = [](int x, int y) { return std::min(12u, uint32_t(std::floor(std::log2(float(std::max(x, y)))))); };
    poner(cPiramideFlujo, ConstantesPiramideFlujo{4, grupos(w, h), {0, 0}, grupos(w, h), {}});
    poner(cRellenoCampo, ConstantesPiramide{niveles(rw, rh), grupos(rw, rh), {0, 0}});
    poner(cRellenoColor, ConstantesPiramide{niveles(w, h), grupos(w, h), {0, 0}});

    const float q = kLejosZ / (kCerca - kLejosZ), aspecto = float(rw) / float(rh), tan30 = 0.57735f;
    ConstantesInterpolar c{};
    c.render[0] = c.renderMax[0] = rw;
    c.render[1] = c.renderMax[1] = rh;
    c.pantalla[0] = c.destino[0] = c.rectTam[0] = w;
    c.pantalla[1] = c.destino[1] = c.rectTam[1] = h;
    c.pantallaInv[0] = c.escalaFlujo[0] = c.escalaVectores[0] = 1.0f / float(w);
    c.pantallaInv[1] = c.escalaFlujo[1] = c.escalaVectores[1] = 1.0f / float(h);
    c.cerca = kCerca;
    c.lejos = kLejosZ;
    c.vista[0] = -q;
    c.vista[1] = q * kCerca;
    c.vista[2] = aspecto * tan30;
    c.vista[3] = tan30;
    c.delta = 1000.0f / 60.0f;
    c.distorsion[0] = c.distorsion[1] = 1;
    c.bloque = kBloque;
    c.tanFov = aspecto * tan30;
    poner(cInterpolar, c);

    mov_ = {{rw, rh}, {w, h}, {int(dividir(a_.ancho, kBloque)), int(dividir(a_.alto, kBloque))}, 0,
            (a_.vectores == AjustesFsr3::Vacios ? 1 : 0) | (a_.profundidadPlana ? 2 : 0),
            {a_.umbralQuieto, q * kCerca, -q, a_.margenFijo}};
}

bool Fsr3::crearTuberia(int s) {
    Tuberia& t = tuberias_[size_t(s)];
    const auto& codigo = kSpirv[s];
    std::vector<VkDescriptorSetLayoutBinding> b;
    for (auto& r : reflejar(codigo.palabras, codigo.bytes / 4)) {
        t.enlaces.push_back({r.punto, r.nombre, r.tipo});
        b.push_back({r.punto, r.tipo, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
    }
    VkDescriptorSetLayoutCreateInfo d{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    d.bindingCount = uint32_t(b.size());
    d.pBindings = b.data();
    if (VkResult r = vk_.CreateDescriptorSetLayout(dispositivo_, &d, nullptr, &t.conjunto); r != VK_SUCCESS)
        return fallo("vkCreateDescriptorSetLayout", r);
    VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Parametros)};
    VkPipelineLayoutCreateInfo l{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    l.setLayoutCount = 1;
    l.pSetLayouts = &t.conjunto;
    l.pushConstantRangeCount = 1;
    l.pPushConstantRanges = &pc;
    if (VkResult r = vk_.CreatePipelineLayout(dispositivo_, &l, nullptr, &t.diseno); r != VK_SUCCESS)
        return fallo("vkCreatePipelineLayout", r);

    VkShaderModuleCreateInfo m{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    m.codeSize = codigo.bytes;
    m.pCode = codigo.palabras;
    VkShaderModule modulo;
    if (VkResult r = vk_.CreateShaderModule(dispositivo_, &m, nullptr, &modulo); r != VK_SUCCESS)
        return fallo("vkCreateShaderModule", r);
    VkComputePipelineCreateInfo c{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    c.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
               VK_SHADER_STAGE_COMPUTE_BIT, modulo, "main", nullptr};
    c.layout = t.diseno;
    VkResult r = vk_.CreateComputePipelines(dispositivo_, VK_NULL_HANDLE, 1, &c, nullptr, &t.tuberia);
    vk_.DestroyShaderModule(dispositivo_, modulo, nullptr);
    return r == VK_SUCCESS || fallo(std::string("vkCreateComputePipelines ") + codigo.nombre, r);
}

bool Fsr3::paso(std::vector<Paso>& lista, int s, const Nombres& nombres, uint32_t x, uint32_t y, uint32_t z,
                uint32_t constantes, uint32_t piramide, uint32_t borrar) {
    const Tuberia& t = tuberias_[size_t(s)];
    VkDescriptorSetAllocateInfo d{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    d.descriptorPool = reserva_;
    d.descriptorSetCount = 1;
    d.pSetLayouts = &t.conjunto;
    Paso p{s, VK_NULL_HANDLE, {x, y, z}, borrar};
    if (VkResult r = vk_.AllocateDescriptorSets(dispositivo_, &d, &p.conjunto); r != VK_SUCCESS)
        return fallo("vkAllocateDescriptorSets", r);

    std::vector<VkDescriptorImageInfo> im(t.enlaces.size());
    std::vector<VkDescriptorBufferInfo> bu(t.enlaces.size());
    std::vector<VkWriteDescriptorSet> w(t.enlaces.size());
    for (size_t i = 0; i < t.enlaces.size(); i++) {
        const Enlace& e = t.enlaces[i];
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[i].dstSet = p.conjunto;
        w[i].dstBinding = e.punto;
        w[i].descriptorCount = 1;
        w[i].descriptorType = e.tipo;
        w[i].pImageInfo = &im[i];
        w[i].pBufferInfo = &bu[i];
        if (e.tipo == VK_DESCRIPTOR_TYPE_SAMPLER) {
            im[i].sampler = muestreador_;
        } else if (e.tipo == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER) {
            const bool pir = e.nombre == "cbOF_SPD" || e.nombre == "cbInpaintingPyramid";
            bu[i] = {bufer_, (pir ? piramide : constantes) * kFranja, kFranja};
        } else if (e.tipo == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
            bu[i] = {bufer_, cContadores * kFranja, 16};
        } else {
            auto n = nombres.find(e.nombre);
            if (n == nombres.end()) return fallo(std::string(kSpirv[s].nombre) + ": falta el recurso " + e.nombre);
            const Imagen& g = imagenes_[n->second.imagen];
            im[i] = {e.tipo == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER ? muestreador_ : VK_NULL_HANDLE,
                     g.vistas[size_t(n->second.nivel + 1)], VK_IMAGE_LAYOUT_GENERAL};
        }
    }
    vk_.UpdateDescriptorSets(dispositivo_, uint32_t(w.size()), w.data(), 0, nullptr);
    lista.push_back(p);
    return true;
}

bool Fsr3::crear(VkPhysicalDevice fisico, VkDevice dispositivo, const TablaVk& vk, uint32_t subgrupo,
                 PFN_vkGetPhysicalDeviceMemoryProperties obtenerMemoria, const AjustesFsr3& ajustes) {
    destruir();
    vk_ = vk;
    fisico_ = fisico;
    dispositivo_ = dispositivo;
    a_ = ajustes;
    a_.escala = std::clamp(a_.escala, 1u, 4u);
    error_.clear();
    if (subgrupo != 32 && subgrupo != 64) return fallo("FSR 3 necesita subgrupos de 32 o 64");
    // Con menos, el ultimo nivel de la piramide de AMD (1/64) se queda sin pixeles.
    if (a_.ancho < 256 || a_.alto < 256) return fallo("tamano minimo: 256x256");

    const VkFormat f8 = VK_FORMAT_R8G8B8A8_UNORM, u32 = VK_FORMAT_R32_UINT, f32 = VK_FORMAT_R32_SFLOAT,
                   mv = VK_FORMAT_R16G16_SFLOAT, of = VK_FORMAT_R16G16_SINT;
    const VkImageUsageFlags alm = VK_IMAGE_USAGE_STORAGE_BIT, ent = VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                            sal = VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    const uint32_t w = a_.ancho, h = a_.alto;
    render_ = {dividir(w, a_.escala), dividir(h, a_.escala)};
    const uint32_t rw = render_.width, rh = render_.height;

    for (auto& c : color_) c = nueva(w, h, f8, ent | sal);
    salida_ = nueva(w, h, f8, alm | sal);
    // Flujo optico: tamanos y formatos de ffx_opticalflow.cpp
    corte_ = nueva(3, 1, u32, alm | ent | sal);
    const uint32_t histo = nueva(256 * 9, 1, u32, alm | ent), histoAnt = nueva(256 * 9, 1, f32, alm | ent),
                   corteTmp = nueva(3, 1, u32, alm | ent), vector = nueva(dividir(w, kBloque), dividir(h, kBloque), of, alm);
    uint32_t luma[2][kNiveles], bloque[2][kNiveles];
    VkExtent2D tb[kNiveles];
    for (int j = 0; j < 2; j++)
        for (uint32_t n = 0; n < kNiveles; n++) {
            tb[n] = n ? VkExtent2D{dividir(tb[n - 1].width, 2), dividir(tb[n - 1].height, 2)}
                      : VkExtent2D{dividir(w, kBloque), dividir(h, kBloque)};
            luma[j][n] = nueva(w >> n, h >> n, VK_FORMAT_R8_UINT, alm | ent);
            bloque[j][n] = nueva(tb[n].width, tb[n].height, of, alm);
        }
    // Interpolacion: tamanos y formatos de ffx_frameinterpolation.cpp
    const uint32_t entVec = nueva(rw, rh, mv, alm), entProf = nueva(rw, rh, f32, alm), dilVec = nueva(rw, rh, mv, alm),
                   dilProf = nueva(rw, rh, f32, alm), profAnt = nueva(rw, rh, u32, alm | ent),
                   profMed = nueva(rw, rh, u32, alm | ent), jX = nueva(rw, rh, u32, alm), jY = nueva(rw, rh, u32, alm),
                   oX = nueva(rw, rh, u32, alm), oY = nueva(rw, rh, u32, alm),
                   oculto = nueva(rw, rh, VK_FORMAT_R8G8_UNORM, alm), distorsion = nueva(1, 1, VK_FORMAT_R8G8_UNORM, ent);
    const uint32_t pirNiveles = 1 + uint32_t(std::floor(std::log2(float(std::max(w, h) / 2))));
    const uint32_t relleno = nueva(w / 2, h / 2, VK_FORMAT_R16G16B16A16_SFLOAT, alm, pirNiveles);
    if (!error_.empty() || !reservar(obtenerMemoria)) return false;

    VkSamplerCreateInfo sc{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sc.magFilter = sc.minFilter = VK_FILTER_LINEAR;
    sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sc.maxLod = VK_LOD_CLAMP_NONE;
    sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (VkResult r = vk_.CreateSampler(dispositivo_, &sc, nullptr, &muestreador_); r != VK_SUCCESS) return fallo("vkCreateSampler", r);
    const VkDescriptorPoolSize tp[] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 8 * kMaxPasos}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 13 * kMaxPasos},
                                       {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2 * kMaxPasos}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kMaxPasos},
                                       {VK_DESCRIPTOR_TYPE_SAMPLER, kMaxPasos}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 * kMaxPasos}};
    VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pc.maxSets = kMaxPasos;
    pc.poolSizeCount = uint32_t(std::size(tp));
    pc.pPoolSizes = tp;
    if (VkResult r = vk_.CreateDescriptorPool(dispositivo_, &pc, nullptr, &reserva_); r != VK_SUCCESS) return fallo("vkCreateDescriptorPool", r);
    tuberias_.resize(NumSpirv);
    for (int s = 0; s < NumSpirv; s++) if (!crearTuberia(s)) return false;
    constantes();

    for (uint32_t j = 0; j < 2; j++) {
        // ---- Flujo optico: mismo orden que dispatch() en ffx_opticalflow.cpp ----
        const uint32_t k = 1 - j;
        auto& f = flujo_[j];
        Nombres n{{"r_input_color", {color_[j]}}, {"rw_optical_flow_input", {luma[j][0]}}, {"r_optical_flow_input", {luma[j][0]}},
                  {"rw_optical_flow_scd_histogram", {histo}}, {"rw_optical_flow_scd_previous_histogram", {histoAnt}},
                  {"rw_optical_flow_scd_temp", {corteTmp}}, {"rw_optical_flow_scd_output", {corte_}}};
        for (uint32_t i = 1; i < kNiveles; i++) n["rw_optical_flow_input_level_" + std::to_string(i)] = {luma[j][i]};
        bool bien = paso(f, S_opticalflow_prepare_luma_pass, n, dividir(dividir(w, 2), 16), dividir(dividir(h, 2), 16)) &&
                    paso(f, S_opticalflow_compute_luminance_pyramid_pass, n, dividir(w, 64), dividir(h, 64), 1, 0, cPiramideFlujo) &&
                    paso(f, S_opticalflow_generate_scd_histogram_pass, n, dividir(w / 4 / 3, 32), 16, 9) &&
                    paso(f, S_opticalflow_compute_scd_divergence_pass, n, 9, 3);
        for (uint32_t i = kNiveles; i-- > 0;) {
            const uint32_t A = (j ^ i) & 1, B = 1 - A;
            n["r_optical_flow_input"] = {luma[j][i]};
            n["r_optical_flow_previous_input"] = {luma[k][i]};
            n["rw_optical_flow"] = {bloque[A][i]};
            bien = bien && paso(f, S_opticalflow_compute_optical_flow_advanced_pass_v5, n,
                                dividir(dividir(std::max(w >> i, 1u), 4) * 16, 64), dividir(std::max(h >> i, 1u), 16), 1, i);
            n["r_optical_flow_previous"] = {bloque[A][i]};
            n["rw_optical_flow"] = {i ? bloque[B][i] : vector};
            bien = bien && paso(f, S_opticalflow_filter_optical_flow_pass_v5, n, dividir(tb[i].width, 16), dividir(tb[i].height, 4), 1, i);
            if (!i) break;
            n["r_optical_flow"] = {bloque[B][i]};
            n["rw_optical_flow_next_level"] = {bloque[B][i - 1]};
            bien = bien && paso(f, S_opticalflow_scale_optical_flow_advanced_pass_v5, n, dividir(tb[i - 1].width, 4), dividir(tb[i - 1].height, 4), 1, i);
        }

        // ---- Interpolacion: ffxFrameInterpolationPrepare() y ...Dispatch() ----
        auto& l = interpolar_[j];
        Nombres m{{"anterior", {color_[k]}}, {"actual", {color_[j]}}, {"bloques", {vector}}, {"vectores", {entVec}}, {"profundidad", {entProf}},
                  {"r_input_depth", {entProf}}, {"r_input_motion_vectors", {entVec}}, {"rw_dilated_motion_vectors", {dilVec}},
                  {"r_dilated_motion_vectors", {dilVec}}, {"rw_dilated_depth", {dilProf}}, {"r_dilated_depth", {dilProf}},
                  {"rw_reconstructed_depth_previous_frame", {profAnt}}, {"r_reconstructed_depth_previous_frame", {profAnt}},
                  {"rw_reconstructed_depth_interpolated_frame", {profMed}}, {"r_reconstructed_depth_interpolated_frame", {profMed}},
                  {"rw_game_motion_vector_field_x", {jX}}, {"r_game_motion_vector_field_x", {jX}},
                  {"rw_game_motion_vector_field_y", {jY}}, {"r_game_motion_vector_field_y", {jY}},
                  {"rw_optical_flow_motion_vector_field_x", {oX}}, {"r_optical_flow_motion_vector_field_x", {oX}},
                  {"rw_optical_flow_motion_vector_field_y", {oY}}, {"r_optical_flow_motion_vector_field_y", {oY}},
                  {"rw_disocclusion_mask", {oculto}}, {"r_disocclusion_mask", {oculto}}, {"r_input_distortion_field", {distorsion}},
                  {"r_previous_interpolation_source", {color_[k]}}, {"r_current_interpolation_source", {color_[j]}},
                  {"r_present_backbuffer", {color_[j]}}, {"r_optical_flow", {vector}}, {"r_optical_flow_scd", {corte_}},
                  // AMD deja este recurso vacio en la 3.1.4; su valor no se usa.
                  {"r_optical_flow_confidence", {corte_}},
                  {"r_inpainting_pyramid", {relleno}}, {"r_output", {salida_}}, {"rw_output", {salida_}}};
        for (uint32_t i = 0; i < 13; i++) m["rw_inpainting_pyramid" + std::to_string(i)] = {relleno, int(std::min(i, pirNiveles - 1))};
        const uint32_t rx = dividir(rw, 8), ry = dividir(rh, 8), px = dividir(w, 8), py = dividir(h, 8);
        const uint32_t C = cInterpolar;
        bien = bien && paso(l, S_movimiento, m, rx, ry) &&
               paso(l, S_frameinterpolation_reconstruct_and_dilate_pass, m, rx, ry, 1, C, 0, profAnt) &&
               paso(l, S_frameinterpolation_setup_pass, m, rx, ry, 1, C) &&
               paso(l, S_frameinterpolation_reconstruct_previous_depth_pass, m, rx, ry, 1, C, 0, profMed) &&
               paso(l, S_frameinterpolation_game_motion_vector_field_pass, m, rx, ry, 1, C) &&
               paso(l, S_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass, m, dividir(rw, 64), dividir(rh, 64), 1, C, cRellenoCampo) &&
               paso(l, S_frameinterpolation_optical_flow_vector_field_pass, m, dividir(tb[0].width, 8), dividir(tb[0].height, 8), 1, C) &&
               paso(l, S_frameinterpolation_disocclusion_mask_pass, m, rx, ry, 1, C) &&
               paso(l, S_frameinterpolation_pass, m, px, py, 1, C) &&
               paso(l, S_frameinterpolation_compute_inpainting_pyramid_pass, m, dividir(w, 64), dividir(h, 64), 1, C, cRellenoColor) &&
               paso(l, S_frameinterpolation_inpainting_pass, m, px, py, 1, C);
        if (!bien) return false;
    }
    return true;
}

void Fsr3::destruir() {
    if (!dispositivo_) return;
    for (auto& t : tuberias_) {
        if (t.tuberia) vk_.DestroyPipeline(dispositivo_, t.tuberia, nullptr);
        if (t.diseno) vk_.DestroyPipelineLayout(dispositivo_, t.diseno, nullptr);
        if (t.conjunto) vk_.DestroyDescriptorSetLayout(dispositivo_, t.conjunto, nullptr);
    }
    if (reserva_) vk_.DestroyDescriptorPool(dispositivo_, reserva_, nullptr);
    if (muestreador_) vk_.DestroySampler(dispositivo_, muestreador_, nullptr);
    for (auto& i : imagenes_) {
        for (auto v : i.vistas) if (v) vk_.DestroyImageView(dispositivo_, v, nullptr);
        if (i.imagen) vk_.DestroyImage(dispositivo_, i.imagen, nullptr);
    }
    if (bufer_) vk_.DestroyBuffer(dispositivo_, bufer_, nullptr);
    if (memoria_) vk_.FreeMemory(dispositivo_, memoria_, nullptr);
    if (memoriaBufer_) vk_.FreeMemory(dispositivo_, memoriaBufer_, nullptr);
    tuberias_.clear();
    imagenes_.clear();
    for (int i = 0; i < 2; i++) flujo_[i].clear(), interpolar_[i].clear();
    reserva_ = VK_NULL_HANDLE; muestreador_ = VK_NULL_HANDLE; bufer_ = VK_NULL_HANDLE;
    memoria_ = memoriaBufer_ = VK_NULL_HANDLE; dispositivo_ = VK_NULL_HANDLE; datos_ = nullptr;
}

void Fsr3::grabarInicio(VkCommandBuffer cmd) {
    std::vector<VkImageMemoryBarrier> b;
    for (auto& i : imagenes_) {
        VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        m.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        m.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        m.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        m.image = i.imagen;
        m.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, i.niveles, 0, 1};
        b.push_back(m);
    }
    vk_.CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                           0, 0, nullptr, 0, nullptr, uint32_t(b.size()), b.data());
    // Igual que el SDK al empezar: luma, histogramas y campo de distorsion a cero.
    for (auto& i : imagenes_) {
        const bool dato = i.formato == VK_FORMAT_R8_UINT || i.formato == VK_FORMAT_R8G8_UNORM || i.tam.height == 1;
        if (!dato || (i.formato == VK_FORMAT_R8G8_UNORM && i.tam.width > 1)) continue;
        VkClearColorValue cero{};
        VkImageSubresourceRange todo{VK_IMAGE_ASPECT_COLOR_BIT, 0, i.niveles, 0, 1};
        vk_.CmdClearColorImage(cmd, i.imagen, VK_IMAGE_LAYOUT_GENERAL, &cero, 1, &todo);
    }
}

void Fsr3::grabarContadorEnMarcha(VkCommandBuffer cmd) {
    vk_.CmdFillBuffer(cmd, bufer_, cContadores * kFranja, 16, 100);
}

void Fsr3::grabar(VkCommandBuffer cmd, const std::vector<Paso>& lista) {
    const VkPipelineStageFlags C = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, T = VK_PIPELINE_STAGE_TRANSFER_BIT;
    auto barrera = [&] {
        VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        vk_.CmdPipelineBarrier(cmd, C | T, C | T, 0, 1, &b, 0, nullptr, 0, nullptr);
    };
    for (const Paso& p : lista) {
        barrera();
        if (p.borrar != ~0u) {
            VkClearColorValue v{};
            v.uint32[0] = kLejos;
            VkImageSubresourceRange todo{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vk_.CmdClearColorImage(cmd, imagenes_[p.borrar].imagen, VK_IMAGE_LAYOUT_GENERAL, &v, 1, &todo);
            barrera();
        }
        const Tuberia& t = tuberias_[size_t(p.sombreador)];
        vk_.CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, t.tuberia);
        vk_.CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, t.diseno, 0, 1, &p.conjunto, 0, nullptr);
        if (p.sombreador == S_movimiento) vk_.CmdPushConstants(cmd, t.diseno, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof mov_, &mov_);
        vk_.CmdDispatch(cmd, p.grupos[0], p.grupos[1], p.grupos[2]);
    }
    barrera();
}

void Fsr3::grabarPreparar(VkCommandBuffer cmd, uint32_t hueco) { grabar(cmd, flujo_[hueco & 1]); }
void Fsr3::grabarInterpolar(VkCommandBuffer cmd, uint32_t hueco) { grabar(cmd, interpolar_[hueco & 1]); }

bool Fsr3::leerCorte(const void* b, float& medida) const {
    uint32_t historia;
    std::memcpy(&medida, b, 4);
    std::memcpy(&historia, static_cast<const uint8_t*>(b) + 4, 4);
    return historia & 1;
}

// AMD no interpola si hubo un corte en este fotograma o en los tres anteriores.
bool Fsr3::leerRepetido(const void* b) const {
    uint32_t historia;
    std::memcpy(&historia, static_cast<const uint8_t*>(b) + 4, 4);
    return historia & 15;
}

void Fsr3::grabarReanudar(VkCommandBuffer cmd) {
    VkClearColorValue cero{};
    VkImageSubresourceRange todo{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vk_.CmdClearColorImage(cmd, imagenes_[corte_].imagen, VK_IMAGE_LAYOUT_GENERAL, &cero, 1, &todo);
}
}  // namespace fg
