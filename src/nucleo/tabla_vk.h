// Funciones de Vulkan cargadas a mano. El nucleo no enlaza con el cargador:
// dentro de una capa hay que llamar al siguiente eslabon, no al principio.
#pragma once
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#define FG_FUNCIONES_DISPOSITIVO(X) \
    X(AllocateMemory) X(FreeMemory) X(CreateImage) X(DestroyImage) \
    X(GetImageMemoryRequirements) X(BindImageMemory) X(CreateImageView) X(DestroyImageView) \
    X(CreateSampler) X(DestroySampler) X(CreateDescriptorSetLayout) X(DestroyDescriptorSetLayout) \
    X(CreateDescriptorPool) X(DestroyDescriptorPool) X(AllocateDescriptorSets) X(UpdateDescriptorSets) \
    X(CreatePipelineLayout) X(DestroyPipelineLayout) X(CreateShaderModule) X(DestroyShaderModule) \
    X(CreateComputePipelines) X(DestroyPipeline) \
    X(CmdBindPipeline) X(CmdBindDescriptorSets) X(CmdPushConstants) X(CmdDispatch) X(CmdPipelineBarrier) \
    X(CreateBuffer) X(DestroyBuffer) X(GetBufferMemoryRequirements) X(BindBufferMemory) X(MapMemory) \
    X(CmdClearColorImage) X(CmdFillBuffer)

namespace fg {
struct TablaVk {
#define X(n) PFN_vk##n n = nullptr;
    FG_FUNCIONES_DISPOSITIVO(X)
#undef X
    // Devuelve false si falta alguna funcion.
    bool cargar(PFN_vkGetDeviceProcAddr obtener, VkDevice dispositivo) {
        bool bien = true;
#define X(n) bien &= (n = reinterpret_cast<PFN_vk##n>(obtener(dispositivo, "vk" #n))) != nullptr;
        FG_FUNCIONES_DISPOSITIVO(X)
#undef X
        return bien;
    }
};
}  // namespace fg
