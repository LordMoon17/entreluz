#include "generador.h"

#include "fsr3.h"
#include "interpolador.h"

namespace capa {
namespace {
constexpr uint64_t kEsperaEnvio = 8'000'000, kEsperaImagen = 4'000'000;  // 8 y 4 ms; si no, se omite
constexpr uint32_t kCadaMuestra = 10;
constexpr uint32_t kLado = 32, kMarca = 24;
constexpr int kMaxCapturas = 6;
constexpr uint32_t kAsentado = 12;  // intermedios seguidos antes de capturar: recien reanudado no es representativo
// Bufer de datos: la marca y, por cada envio, el corte y la muestra del centro.
constexpr VkDeviceSize kBytesMarca = kMarca * kMarca * 4, kBytesMuestra = kLado * kLado * 4, kBytesEnvio = 256 + kBytesMuestra;
VkDeviceSize sitio(uint32_t k) { return (kBytesMarca + 255) / 256 * 256 + k * kBytesEnvio; }

constexpr VkPipelineStageFlags kTodo = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, kCopia = VK_PIPELINE_STAGE_TRANSFER_BIT,
                               kCompute = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

bool azulPrimero(VkFormat f) { return f == VK_FORMAT_B8G8R8A8_UNORM || f == VK_FORMAT_B8G8R8A8_SRGB; }

VkBufferImageCopy region(VkDeviceSize sitio, uint32_t ancho, uint32_t alto, int32_t x = 0, int32_t y = 0) {
    VkBufferImageCopy c{};
    c.bufferOffset = sitio;
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageOffset = {x, y, 0};
    c.imageExtent = {ancho, alto, 1};
    return c;
}
}  // namespace

bool Generador::apagar(const char* motivo, VkResult r) {
    if (activo_ || !cadena_) anotar("# generacion apagada: %s (%d)", motivo, (int)r);
    activo_ = historia_ = false;
    return false;
}

bool Generador::crearMotor() {
    Dispositivo& d = *d_;
    const std::string pedido = entorno("ENTRELUZ_MOTOR");
    const int64_t t = ahora();
    if (d.puedeFsr3 && pedido != "entreluz") {
        fg::AjustesFsr3 a;
        a.ancho = tam_.width;
        a.alto = tam_.height;
        auto m = std::make_unique<fg::Fsr3>();
        if (m->crear(d.fisico, d.h, vk_, d.subgrupo, d.ins->memoria, a)) motor_ = std::move(m), nombreMotor_ = "fsr3";
        else anotar("# fsr3 no disponible: %s; se prueba el motor propio", m->error().c_str());
    }
    if (!motor_ && d.puedePropio) {
        fg::Ajustes a;
        a.ancho = tam_.width;
        a.alto = tam_.height;
        auto m = std::make_unique<fg::Interpolador>();
        if (m->crear(d.fisico, d.h, vk_, d.ins->memoria, a)) motor_ = std::move(m), nombreMotor_ = "entreluz";
        else anotar("# motor propio no disponible: %s", m->error().c_str());
    }
    if (!motor_) return false;
    anotar("# motor %s listo en %.0f ms, %.0f MiB", nombreMotor_, (double)(ahora() - t) / 1e6, (double)motor_->memoria() / 1048576);
    return true;
}

std::unique_ptr<Generador> Generador::crear(std::shared_ptr<Dispositivo> d, VkExtent2D tam, VkFormat formato) {
    if (!d->completo || !ochoBits(formato) || (!d->puedeFsr3 && !d->puedePropio)) return nullptr;
    std::unique_ptr<Generador> g(new Generador);
    g->d_ = std::move(d);
    g->tam_ = tam;
    g->formato_ = formato;
    if (!g->vk_.cargar(g->d_->gdpa, g->d_->h) || !g->crearMotor()) return nullptr;
    return g;
}

bool Generador::bufer(VkDeviceSize bytes, VkBufferUsageFlags uso, VkBuffer& b, VkDeviceMemory& m, uint8_t*& p) {
    Dispositivo& d = *d_;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = bytes;
    bi.usage = uso;
    if (d.CreateBuffer(d.h, &bi, nullptr, &b) != VK_SUCCESS) return false;
    VkMemoryRequirements q;
    d.GetBufferMemoryRequirements(d.h, b, &q);
    VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, q.size, 0};
    const VkMemoryPropertyFlags visible = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    if (!tipoMemoria(d, q.memoryTypeBits, visible | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, mi.memoryTypeIndex) &&
        !tipoMemoria(d, q.memoryTypeBits, visible, mi.memoryTypeIndex))
        return false;
    void* v = nullptr;
    if (d.AllocateMemory(d.h, &mi, nullptr, &m) != VK_SUCCESS || d.BindBufferMemory(d.h, b, m, 0) != VK_SUCCESS ||
        d.MapMemory(d.h, m, 0, VK_WHOLE_SIZE, 0, &v) != VK_SUCCESS)
        return false;
    p = static_cast<uint8_t*>(v);
    return true;
}

bool Generador::conectar(VkSwapchainKHR cadena) {
    Dispositivo& d = *d_;
    uint32_t n = 0;
    VkResult r = d.GetSwapchainImagesKHR(d.h, cadena, &n, nullptr);
    if (r != VK_SUCCESS || !n) return apagar("no se pueden leer las imagenes de la cadena", r);
    imagenes_.resize(n);
    if ((r = d.GetSwapchainImagesKHR(d.h, cadena, &n, imagenes_.data())) != VK_SUCCESS)
        return apagar("no se pueden leer las imagenes de la cadena", r);
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    listas_.resize(n);
    envios_.resize(n);
    for (auto& s : listas_)
        if ((r = d.CreateSemaphore(d.h, &si, nullptr, &s)) != VK_SUCCESS) return apagar("faltan semaforos", r);
    for (auto& e : envios_)
        if ((r = d.CreateSemaphore(d.h, &si, nullptr, &e.adquirida)) != VK_SUCCESS ||
            (r = d.CreateFence(d.h, &fi, nullptr, &e.valla)) != VK_SUCCESS)
            return apagar("faltan semaforos", r);
    VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
    qi.queryCount = 2 * n;
    if ((r = d.CreateQueryPool(d.h, &qi, nullptr, &tiempos_)) != VK_SUCCESS) return apagar("faltan consultas", r);
    if (!bufer(sitio(n), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, datos_, memDatos_, pDatos_))
        return apagar("falta memoria", VK_ERROR_OUT_OF_DEVICE_MEMORY);
    for (uint32_t i = 0; i < kMarca * kMarca; ++i) {  // cuadro verde con borde negro
        const uint32_t x = i % kMarca, y = i / kMarca;
        const bool borde = x < 3 || y < 3 || x >= kMarca - 3 || y >= kMarca - 3;
        const uint8_t c[4] = {0, uint8_t(borde ? 0 : 220), 0, 255};
        std::memcpy(pDatos_ + 4 * i, c, 4);
    }
    carpeta_ = entorno("ENTRELUZ_CAPTURAS");
    if (const int ms = atoi(entorno("ENTRELUZ_CAPTURAS_MS").c_str()); ms > 0) entreCapturas_ = ms * 1'000'000ll;
    if (!carpeta_.empty() && !bufer((VkDeviceSize)tam_.width * tam_.height * 12, VK_BUFFER_USAGE_TRANSFER_DST_BIT, captura_, memCaptura_, pCaptura_)) {
        anotar("# sin memoria para capturas");
        carpeta_.clear();
    }
    cadena_ = cadena;
    return activo_ = true;
}

bool Generador::prepararOrdenes(uint32_t familia) {
    Dispositivo& d = *d_;
    if (familia >= d.familias.size() || !(d.familias[familia].queueFlags & VK_QUEUE_COMPUTE_BIT))
        return apagar("la cola del juego no admite compute", VK_SUCCESS);
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT | VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pi.queueFamilyIndex = familia;
    VkResult r = d.CreateCommandPool(d.h, &pi, nullptr, &reserva_);
    if (r != VK_SUCCESS) return apagar("no se pudieron crear las ordenes", r);
    std::vector<VkCommandBuffer> cmds(envios_.size());
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, reserva_,
                                   VK_COMMAND_BUFFER_LEVEL_PRIMARY, (uint32_t)cmds.size()};
    if ((r = d.AllocateCommandBuffers(d.h, &ai, cmds.data())) != VK_SUCCESS) return apagar("no se pudieron crear las ordenes", r);
    for (size_t i = 0; i < cmds.size(); ++i) {
        if ((r = d.datosCargador(d.h, cmds[i])) != VK_SUCCESS) return apagar("no se pudieron crear las ordenes", r);
        envios_[i].cmd = cmds[i];
    }
    reloj_ = d.periodo > 0 && d.familias[familia].timestampValidBits;
    familia_ = familia;
    return true;
}

// La GPU ya termino este envio: se leen sus resultados.
void Generador::recoger(Envio& e, uint32_t k) {
    Dispositivo& d = *d_;
    e.enviado = false;
    if (e.conIntermedio) {
        float medida = 0;
        medidas_.cortes += motor_->leerCorte(pDatos_ + sitio(k), medida);
        medidas_.repetidos += motor_->leerRepetido(pDatos_ + sitio(k));
    }
    if (e.medido) {
        uint64_t t[2]{};
        if (reloj_ && d.GetQueryPoolResults(d.h, tiempos_, 2 * k, 2, sizeof t, t, sizeof t[0], VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && t[1] >= t[0]) {
            const double ms = (double)(t[1] - t[0]) * d.periodo / 1e6;
            medidas_.gpu += ms;
            medidas_.muestras++;
            gpuMedia_ = gpuMedia_ > 0 ? 0.8 * gpuMedia_ + 0.2 * ms : ms;
        }
        const uint8_t* p = pDatos_ + sitio(k) + 256;
        uint32_t s[3]{};
        for (uint32_t i = 0; i < kLado * kLado; ++i)
            for (int c = 0; c < 3; ++c) s[c] += p[4 * i + (uint32_t)c];
        for (int c = 0; c < 3; ++c) medidas_.color[c] = (int)(s[azulPrimero(formato_) ? 2 - c : c] / (kLado * kLado));
    }
    if (envioCaptura_ == (int)k) guardarCaptura();
}

// Escribe anterior, generado y actual en otro hilo: el juego no espera al disco.
void Generador::guardarCaptura() {
    envioCaptura_ = -1;
    if (escritor_.joinable()) escritor_.join();
    escribiendo_ = true;
    escritor_ = std::thread([this, num = capturas_] {
        const size_t px = (size_t)tam_.width * tam_.height;
        const bool bgr = azulPrimero(formato_);
        std::vector<uint8_t> fila(tam_.width * 3);
        const char* nombres[3] = {"anterior", "generado", "actual"};
        for (size_t k = 0; k < 3; ++k) {
            const std::string ruta = carpeta_ + "/" + std::to_string(num) + "-" + nombres[k] + ".ppm";
            FILE* f = fopen(ruta.c_str(), "wb");
            if (!f) { anotar("# no se pudo guardar una captura"); break; }
            fprintf(f, "P6\n%u %u\n255\n", tam_.width, tam_.height);
            const uint8_t* p = pCaptura_ + k * px * 4;
            for (uint32_t y = 0; y < tam_.height; ++y) {
                for (uint32_t x = 0; x < tam_.width; ++x, p += 4) {
                    fila[3 * x] = p[bgr ? 2 : 0];
                    fila[3 * x + 1] = p[1];
                    fila[3 * x + 2] = p[bgr ? 0 : 2];
                }
                fwrite(fila.data(), 1, fila.size(), f);
            }
            fclose(f);
        }
        escribiendo_ = false;
    });
}

void Generador::grabar(const Envio& e, uint32_t k, uint32_t real, uint32_t intermedia, bool marca, bool captura) {
    Dispositivo& d = *d_;
    const VkCommandBuffer cmd = e.cmd;
    const VkImage im = imagenes_[real], entrada = motor_->entrada(hueco_);
    constexpr VkImageLayout G = VK_IMAGE_LAYOUT_GENERAL, L = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                            E = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, P = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    auto cambiar = [&](VkImage i, VkAccessFlags a, VkAccessFlags b, VkImageLayout de, VkImageLayout a2, VkPipelineStageFlags x, VkPipelineStageFlags y) {
        const VkImageMemoryBarrier m = barrera(i, a, b, de, a2);
        d.CmdPipelineBarrier(cmd, x, y, 0, 0, nullptr, 0, nullptr, 1, &m);
    };
    auto memoria = [&](VkAccessFlags a, VkAccessFlags b, VkPipelineStageFlags x, VkPipelineStageFlags y) {
        VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, a, b};
        d.CmdPipelineBarrier(cmd, x, y, 0, 1, &m, 0, nullptr, 0, nullptr);
    };
    // Deja la imagen lista para la pantalla, con la marca si se pide.
    auto terminar = [&](VkImage i, VkAccessFlags hecho, VkImageLayout de) {
        if (marca && tam_.width > 2 * kMarca && tam_.height > 2 * kMarca) {
            cambiar(i, hecho, VK_ACCESS_TRANSFER_WRITE_BIT, de, E, kCopia, kCopia);
            const VkBufferImageCopy c = region(0, kMarca, kMarca, 8, 8);
            d.CmdCopyBufferToImage(cmd, datos_, i, E, 1, &c);
            hecho = VK_ACCESS_TRANSFER_WRITE_BIT;
            de = E;
        }
        cambiar(i, hecho, 0, de, P, kCopia, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    };
    VkImageCopy todo{};
    todo.srcSubresource = todo.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    todo.extent = {tam_.width, tam_.height, 1};

    if (e.medido && reloj_) {
        d.CmdResetQueryPool(cmd, tiempos_, 2 * k, 2);
        d.CmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, tiempos_, 2 * k);
    }
    if (!iniciado_) motor_->grabarInicio(cmd);
    // Lo que el envio anterior leyo o escribio en las imagenes del motor.
    memoria(VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
            kCompute | kCopia, kCompute | kCopia);
    cambiar(im, 0, VK_ACCESS_TRANSFER_READ_BIT, P, L, kTodo, kCopia);
    d.CmdCopyImage(cmd, im, L, entrada, G, 1, &todo);
    terminar(im, VK_ACCESS_TRANSFER_READ_BIT, L);
    motor_->grabarPreparar(cmd, hueco_);
    if (!historia_) motor_->grabarReanudar(cmd);

    if (e.conIntermedio) {
        motor_->grabarInterpolar(cmd, hueco_);
        const VkImage g = imagenes_[intermedia];
        memoria(VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, kCompute | kCopia, kCopia);
        cambiar(g, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED, E, kTodo, kCopia);
        d.CmdCopyImage(cmd, motor_->salida(), G, g, E, 1, &todo);
        terminar(g, VK_ACCESS_TRANSFER_WRITE_BIT, E);
        if (e.medido && reloj_) d.CmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, tiempos_, 2 * k + 1);
        const VkBufferImageCopy corte = region(sitio(k), motor_->anchoCorte(), 1);
        d.CmdCopyImageToBuffer(cmd, motor_->corte(), G, datos_, 1, &corte);
        if (e.medido) {
            const VkBufferImageCopy c = region(sitio(k) + 256, kLado, kLado, (int32_t)(tam_.width - kLado) / 2, (int32_t)(tam_.height - kLado) / 2);
            d.CmdCopyImageToBuffer(cmd, motor_->salida(), G, datos_, 1, &c);
        }
        if (captura) {
            const VkImage tres[3] = {motor_->entrada(1 - hueco_), motor_->salida(), entrada};
            for (uint32_t n = 0; n < 3; ++n) {
                const VkBufferImageCopy c = region((VkDeviceSize)n * tam_.width * tam_.height * 4, tam_.width, tam_.height);
                d.CmdCopyImageToBuffer(cmd, tres[n], G, captura_, 1, &c);
            }
        }
        memoria(VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT, kCopia, VK_PIPELINE_STAGE_HOST_BIT);
    }
}

VkSemaphore Generador::fotograma(VkQueue cola, const VkPresentInfoKHR& p, bool marca, int64_t t) {
    ultimoGenerado_ = false;
    if (!activo_) return VK_NULL_HANDLE;
    Dispositivo& d = *d_;
    const uint32_t real = p.pImageIndices[0];
    if (real >= imagenes_.size()) return VK_NULL_HANDLE;
    uint32_t familia = UINT32_MAX;
    {
        std::shared_lock l(d.cerrojo);
        if (auto f = d.colas.find(cola); f != d.colas.end()) familia = f->second;
    }
    if (familia == UINT32_MAX) return apagar("cola desconocida", VK_SUCCESS), VK_NULL_HANDLE;
    if (familia_ == UINT32_MAX && !prepararOrdenes(familia)) return VK_NULL_HANDLE;
    // Sin este fotograma, el siguiente se emparejaria con uno ya mostrado.
    auto omitir = [&] { medidas_.omitidos++; historia_ = false; return VkSemaphore(VK_NULL_HANDLE); };
    if (familia_ != familia) return omitir();

    const uint32_t k = uint32_t(numero_ % envios_.size());
    Envio& e = envios_[k];
    if (e.enviado) {
        const VkResult r = d.WaitForFences(d.h, 1, &e.valla, VK_TRUE, kEsperaEnvio);
        if (r == VK_TIMEOUT) return omitir();
        if (r != VK_SUCCESS) return apagar("la espera fallo", r), VK_NULL_HANDLE;
        recoger(e, k);
    }
    uint32_t intermedia = 0;
    e.conIntermedio = false;
    if (historia_) {
        const int64_t t0 = ahora();
        const VkResult r = d.AcquireNextImageKHR(d.h, cadena_, kEsperaImagen, e.adquirida, VK_NULL_HANDLE, &intermedia);
        const int64_t dt = ahora() - t0;
        medidas_.imagenTotal += dt;
        medidas_.imagenMax = std::max(medidas_.imagenMax, dt);
        if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) e.conIntermedio = intermedia < imagenes_.size();
        else if (r == VK_TIMEOUT || r == VK_NOT_READY) medidas_.omitidos++;
        else return omitir();  // la presentacion original dira al juego que pasa
    }

    seguidos_ = e.conIntermedio ? seguidos_ + 1 : 0;
    e.medido = e.conIntermedio && numero_ % kCadaMuestra == 0;
    const bool captura = e.conIntermedio && !carpeta_.empty() && capturas_ < kMaxCapturas && envioCaptura_ < 0 && seguidos_ >= kAsentado &&
                         !escribiendo_ && proximaCaptura_ && t >= proximaCaptura_;
    if (!proximaCaptura_) proximaCaptura_ = t + entreCapturas_;
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VkResult r = d.BeginCommandBuffer(e.cmd, &bi);
    if (r == VK_SUCCESS) {
        grabar(e, k, real, intermedia, marca, captura);
        r = d.EndCommandBuffer(e.cmd);
    }
    if (r == VK_SUCCESS) r = d.ResetFences(d.h, 1, &e.valla);
    if (r != VK_SUCCESS) return apagar("no se pudo grabar", r), VK_NULL_HANDLE;

    esperar_.assign(p.pWaitSemaphores, p.pWaitSemaphores + p.waitSemaphoreCount);
    if (e.conIntermedio) esperar_.push_back(e.adquirida);
    etapas_.assign(esperar_.size(), kTodo);
    const VkSemaphore senales[2] = {listas_[real], e.conIntermedio ? listas_[intermedia] : VK_NULL_HANDLE};
    VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    s.waitSemaphoreCount = (uint32_t)esperar_.size();
    s.pWaitSemaphores = esperar_.data();
    s.pWaitDstStageMask = etapas_.data();
    s.commandBufferCount = 1;
    s.pCommandBuffers = &e.cmd;
    s.signalSemaphoreCount = e.conIntermedio ? 2 : 1;
    s.pSignalSemaphores = senales;
    // Si falla, los semaforos del juego siguen sin usar y se presenta lo original. La
    // imagen pedida para el intermedio se pierde; para eso la cadena tiene de sobra.
    if ((r = d.QueueSubmit(cola, 1, &s, e.valla)) != VK_SUCCESS) return apagar("el envio fallo", r), VK_NULL_HANDLE;
    e.enviado = iniciado_ = historia_ = true;
    numero_++;
    hueco_ ^= 1;
    if (captura) {
        envioCaptura_ = (int)k;
        capturas_++;
        proximaCaptura_ = t + entreCapturas_;
    }

    if (e.conIntermedio) {
        VkPresentInfoKHR otro{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        otro.waitSemaphoreCount = 1;
        otro.pWaitSemaphores = &listas_[intermedia];
        otro.swapchainCount = 1;
        otro.pSwapchains = &cadena_;
        otro.pImageIndices = &intermedia;
        r = d.QueuePresentKHR(cola, &otro);
        if (r >= 0) medidas_.generados++, ultimoGenerado_ = true;
        else if (r != VK_ERROR_OUT_OF_DATE_KHR) apagar("no se pudo presentar el intermedio", r);
    }
    return listas_[real];
}

Generador::~Generador() {
    if (!d_) return;
    Dispositivo& d = *d_;
    // Nunca se libera algo que la GPU pueda estar usando: si no termina, se abandona.
    for (uint32_t k = 0; k < envios_.size(); ++k)
        if (Envio& e = envios_[k]; e.enviado) {
            if (d.WaitForFences(d.h, 1, &e.valla, VK_TRUE, kSegundo) != VK_SUCCESS) {
                anotar("# aviso: un envio no termino en 1 s; sus recursos no se liberan");
                if (escritor_.joinable()) escritor_.join();
                (void)motor_.release();
                return;
            }
            recoger(e, k);
        }
    if (escritor_.joinable()) escritor_.join();
    if (motor_) motor_->destruir();
    {   // la pantalla puede seguir usando los semaforos: se liberan con el dispositivo
        std::unique_lock l(d.cerrojo);
        for (auto s : listas_) if (s) d.pendientes.push_back(s);
        for (auto& e : envios_) if (e.adquirida) d.pendientes.push_back(e.adquirida);
    }
    for (auto& e : envios_) if (e.valla) d.DestroyFence(d.h, e.valla, nullptr);
    if (reserva_) d.DestroyCommandPool(d.h, reserva_, nullptr);
    if (tiempos_) d.DestroyQueryPool(d.h, tiempos_, nullptr);
    for (VkBuffer b : {datos_, captura_}) if (b) d.DestroyBuffer(d.h, b, nullptr);
    for (VkDeviceMemory m : {memDatos_, memCaptura_}) if (m) d.FreeMemory(d.h, m, nullptr);
}

}  // namespace capa
