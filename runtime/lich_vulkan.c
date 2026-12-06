/* ==========================================================================
 *  lich_vulkan.c — Vulkan para Lich (módulo std/vulkan.lich)
 *
 *  * Carga vulkan-1 en tiempo de ejecución: no hace falta el SDK para compilar.
 *    Si el equipo no tiene Vulkan, vk.available() devuelve false con un motivo.
 *  * Declara a mano sólo los tipos de Vulkan que usa (mismo diseño de memoria
 *    que vulkan_core.h).
 *  * Ofrece: información de GPUs, ventana + swapchain, limpiar, rectángulos,
 *    texto, y pipelines gráficos con tus propios shaders SPIR-V (glslc).
 *  * Superficie de ventana: Windows (Win32). En Linux/macOS funcionan
 *    available(), devices() e info(); la ventana llegará en una versión futura.
 * ========================================================================== */
#include "lich_rt.h"
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
#else
  #include <dlfcn.h>
#endif

/* ---------------------------------------------------------------- tipos */
typedef uint32_t VkFlags, VkBool32;
typedef int32_t VkResult;
typedef struct VkInstance_T* VkInstance;
typedef struct VkPhysicalDevice_T* VkPhysicalDevice;
typedef struct VkDevice_T* VkDevice;
typedef struct VkQueue_T* VkQueue;
typedef struct VkCommandBuffer_T* VkCommandBuffer;
typedef uint64_t VkSurfaceKHR, VkSwapchainKHR, VkImage, VkImageView, VkRenderPass, VkFramebuffer,
                 VkCommandPool, VkSemaphore, VkFence, VkShaderModule, VkPipelineLayout, VkPipeline;
typedef void (*PFN_vkVoidFunction)(void);
typedef PFN_vkVoidFunction (*PFN_vkGetInstanceProcAddr)(VkInstance, const char*);

typedef struct { int32_t sType; const void* pNext; const char* pApplicationName; uint32_t applicationVersion;
                 const char* pEngineName; uint32_t engineVersion; uint32_t apiVersion; } VkApplicationInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; const VkApplicationInfo* pApplicationInfo;
                 uint32_t enabledLayerCount; const char* const* ppEnabledLayerNames;
                 uint32_t enabledExtensionCount; const char* const* ppEnabledExtensionNames; } VkInstanceCreateInfo;
typedef struct { VkFlags queueFlags; uint32_t queueCount, timestampValidBits; uint32_t w, h, d; } VkQueueFamilyProperties;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t queueFamilyIndex, queueCount;
                 const float* pQueuePriorities; } VkDeviceQueueCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t queueCreateInfoCount;
                 const VkDeviceQueueCreateInfo* pQueueCreateInfos; uint32_t enabledLayerCount;
                 const char* const* ppEnabledLayerNames; uint32_t enabledExtensionCount;
                 const char* const* ppEnabledExtensionNames; const void* pEnabledFeatures; } VkDeviceCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; void* hinstance; void* hwnd; } VkWin32SurfaceCreateInfoKHR;
typedef struct { uint32_t width, height; } VkExtent2D;
typedef struct { int32_t x, y; } VkOffset2D;
typedef struct { VkOffset2D offset; VkExtent2D extent; } VkRect2D;
typedef struct { uint32_t minImageCount, maxImageCount; VkExtent2D currentExtent, minImageExtent, maxImageExtent;
                 uint32_t maxImageArrayLayers; VkFlags supportedTransforms; uint32_t currentTransform;
                 VkFlags supportedCompositeAlpha, supportedUsageFlags; } VkSurfaceCapabilitiesKHR;
typedef struct { uint32_t format, colorSpace; } VkSurfaceFormatKHR;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; VkSurfaceKHR surface; uint32_t minImageCount;
                 uint32_t imageFormat, imageColorSpace; VkExtent2D imageExtent; uint32_t imageArrayLayers;
                 VkFlags imageUsage; uint32_t imageSharingMode, queueFamilyIndexCount; const uint32_t* pQueueFamilyIndices;
                 uint32_t preTransform, compositeAlpha, presentMode; VkBool32 clipped; VkSwapchainKHR oldSwapchain; } VkSwapchainCreateInfoKHR;
typedef struct { uint32_t r, g, b, a; } VkComponentMapping;
typedef struct { VkFlags aspectMask; uint32_t baseMipLevel, levelCount, baseArrayLayer, layerCount; } VkImageSubresourceRange;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; VkImage image; uint32_t viewType, format;
                 VkComponentMapping components; VkImageSubresourceRange subresourceRange; } VkImageViewCreateInfo;
typedef struct { VkFlags flags; uint32_t format, samples, loadOp, storeOp, stencilLoadOp, stencilStoreOp,
                 initialLayout, finalLayout; } VkAttachmentDescription;
typedef struct { uint32_t attachment, layout; } VkAttachmentReference;
typedef struct { VkFlags flags; uint32_t pipelineBindPoint, inputAttachmentCount; const VkAttachmentReference* pInputAttachments;
                 uint32_t colorAttachmentCount; const VkAttachmentReference* pColorAttachments;
                 const VkAttachmentReference* pResolveAttachments; const VkAttachmentReference* pDepthStencilAttachment;
                 uint32_t preserveAttachmentCount; const uint32_t* pPreserveAttachments; } VkSubpassDescription;
typedef struct { uint32_t srcSubpass, dstSubpass; VkFlags srcStageMask, dstStageMask, srcAccessMask, dstAccessMask, dependencyFlags; } VkSubpassDependency;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t attachmentCount; const VkAttachmentDescription* pAttachments;
                 uint32_t subpassCount; const VkSubpassDescription* pSubpasses; uint32_t dependencyCount;
                 const VkSubpassDependency* pDependencies; } VkRenderPassCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; VkRenderPass renderPass; uint32_t attachmentCount;
                 const VkImageView* pAttachments; uint32_t width, height, layers; } VkFramebufferCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t queueFamilyIndex; } VkCommandPoolCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkCommandPool commandPool; uint32_t level, commandBufferCount; } VkCommandBufferAllocateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; const void* pInheritanceInfo; } VkCommandBufferBeginInfo;
typedef union { float f[4]; int32_t i[4]; uint32_t u[4]; } VkClearValue;
typedef struct { int32_t sType; const void* pNext; VkRenderPass renderPass; VkFramebuffer framebuffer; VkRect2D renderArea;
                 uint32_t clearValueCount; const VkClearValue* pClearValues; } VkRenderPassBeginInfo;
typedef struct { VkFlags aspectMask; uint32_t colorAttachment; VkClearValue clearValue; } VkClearAttachment;
typedef struct { VkRect2D rect; uint32_t baseArrayLayer, layerCount; } VkClearRect;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; } VkSemaphoreCreateInfo, VkFenceCreateInfo;
typedef struct { int32_t sType; const void* pNext; uint32_t waitSemaphoreCount; const VkSemaphore* pWaitSemaphores;
                 const VkFlags* pWaitDstStageMask; uint32_t commandBufferCount; const VkCommandBuffer* pCommandBuffers;
                 uint32_t signalSemaphoreCount; const VkSemaphore* pSignalSemaphores; } VkSubmitInfo;
typedef struct { int32_t sType; const void* pNext; uint32_t waitSemaphoreCount; const VkSemaphore* pWaitSemaphores;
                 uint32_t swapchainCount; const VkSwapchainKHR* pSwapchains; const uint32_t* pImageIndices; VkResult* pResults; } VkPresentInfoKHR;
/* pipelines */
typedef struct { int32_t sType; const void* pNext; VkFlags flags; size_t codeSize; const uint32_t* pCode; } VkShaderModuleCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t stage; VkShaderModule module; const char* pName;
                 const void* pSpecializationInfo; } VkPipelineShaderStageCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t vertexBindingDescriptionCount; const void* pVertexBindingDescriptions;
                 uint32_t vertexAttributeDescriptionCount; const void* pVertexAttributeDescriptions; } VkPipelineVertexInputStateCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t topology; VkBool32 primitiveRestartEnable; } VkPipelineInputAssemblyStateCreateInfo;
typedef struct { float x, y, width, height, minDepth, maxDepth; } VkViewport;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t viewportCount; const VkViewport* pViewports;
                 uint32_t scissorCount; const VkRect2D* pScissors; } VkPipelineViewportStateCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; VkBool32 depthClampEnable, rasterizerDiscardEnable;
                 uint32_t polygonMode; VkFlags cullMode; uint32_t frontFace; VkBool32 depthBiasEnable;
                 float depthBiasConstantFactor, depthBiasClamp, depthBiasSlopeFactor, lineWidth; } VkPipelineRasterizationStateCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t rasterizationSamples; VkBool32 sampleShadingEnable;
                 float minSampleShading; const uint32_t* pSampleMask; VkBool32 alphaToCoverageEnable, alphaToOneEnable; } VkPipelineMultisampleStateCreateInfo;
typedef struct { VkBool32 blendEnable; uint32_t srcColorBlendFactor, dstColorBlendFactor, colorBlendOp,
                 srcAlphaBlendFactor, dstAlphaBlendFactor, alphaBlendOp; VkFlags colorWriteMask; } VkPipelineColorBlendAttachmentState;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; VkBool32 logicOpEnable; uint32_t logicOp; uint32_t attachmentCount;
                 const VkPipelineColorBlendAttachmentState* pAttachments; float blendConstants[4]; } VkPipelineColorBlendStateCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t dynamicStateCount; const uint32_t* pDynamicStates; } VkPipelineDynamicStateCreateInfo;
typedef struct { VkFlags stageFlags; uint32_t offset, size; } VkPushConstantRange;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t setLayoutCount; const void* pSetLayouts;
                 uint32_t pushConstantRangeCount; const VkPushConstantRange* pPushConstantRanges; } VkPipelineLayoutCreateInfo;
typedef struct { int32_t sType; const void* pNext; VkFlags flags; uint32_t stageCount; const VkPipelineShaderStageCreateInfo* pStages;
                 const VkPipelineVertexInputStateCreateInfo* pVertexInputState; const VkPipelineInputAssemblyStateCreateInfo* pInputAssemblyState;
                 const void* pTessellationState; const VkPipelineViewportStateCreateInfo* pViewportState;
                 const VkPipelineRasterizationStateCreateInfo* pRasterizationState; const VkPipelineMultisampleStateCreateInfo* pMultisampleState;
                 const void* pDepthStencilState; const VkPipelineColorBlendStateCreateInfo* pColorBlendState;
                 const VkPipelineDynamicStateCreateInfo* pDynamicState; VkPipelineLayout layout; VkRenderPass renderPass;
                 uint32_t subpass; VkPipeline basePipelineHandle; int32_t basePipelineIndex; } VkGraphicsPipelineCreateInfo;

#define VK_API_1_0 (1u << 22)
#define VK_SUBOPTIMAL 1000001003
#define VK_OUT_OF_DATE (-1000001004)
#define LAYOUT_PRESENT 1000001002u

/* ---------------------------------------------------------------- funciones */
#define VKF(X) \
  X(VkResult, vkCreateInstance, (const VkInstanceCreateInfo*, const void*, VkInstance*)) \
  X(void, vkDestroyInstance, (VkInstance, const void*)) \
  X(VkResult, vkEnumeratePhysicalDevices, (VkInstance, uint32_t*, VkPhysicalDevice*)) \
  X(void, vkGetPhysicalDeviceProperties, (VkPhysicalDevice, void*)) \
  X(void, vkGetPhysicalDeviceQueueFamilyProperties, (VkPhysicalDevice, uint32_t*, VkQueueFamilyProperties*)) \
  X(VkResult, vkCreateDevice, (VkPhysicalDevice, const VkDeviceCreateInfo*, const void*, VkDevice*)) \
  X(void, vkDestroyDevice, (VkDevice, const void*)) \
  X(void, vkGetDeviceQueue, (VkDevice, uint32_t, uint32_t, VkQueue*)) \
  X(VkResult, vkDeviceWaitIdle, (VkDevice)) \
  X(VkResult, vkCreateWin32SurfaceKHR, (VkInstance, const VkWin32SurfaceCreateInfoKHR*, const void*, VkSurfaceKHR*)) \
  X(void, vkDestroySurfaceKHR, (VkInstance, VkSurfaceKHR, const void*)) \
  X(VkResult, vkGetPhysicalDeviceSurfaceSupportKHR, (VkPhysicalDevice, uint32_t, VkSurfaceKHR, VkBool32*)) \
  X(VkResult, vkGetPhysicalDeviceSurfaceCapabilitiesKHR, (VkPhysicalDevice, VkSurfaceKHR, VkSurfaceCapabilitiesKHR*)) \
  X(VkResult, vkGetPhysicalDeviceSurfaceFormatsKHR, (VkPhysicalDevice, VkSurfaceKHR, uint32_t*, VkSurfaceFormatKHR*)) \
  X(VkResult, vkGetPhysicalDeviceSurfacePresentModesKHR, (VkPhysicalDevice, VkSurfaceKHR, uint32_t*, uint32_t*)) \
  X(VkResult, vkCreateSwapchainKHR, (VkDevice, const VkSwapchainCreateInfoKHR*, const void*, VkSwapchainKHR*)) \
  X(void, vkDestroySwapchainKHR, (VkDevice, VkSwapchainKHR, const void*)) \
  X(VkResult, vkGetSwapchainImagesKHR, (VkDevice, VkSwapchainKHR, uint32_t*, VkImage*)) \
  X(VkResult, vkAcquireNextImageKHR, (VkDevice, VkSwapchainKHR, uint64_t, VkSemaphore, VkFence, uint32_t*)) \
  X(VkResult, vkQueuePresentKHR, (VkQueue, const VkPresentInfoKHR*)) \
  X(VkResult, vkCreateImageView, (VkDevice, const VkImageViewCreateInfo*, const void*, VkImageView*)) \
  X(void, vkDestroyImageView, (VkDevice, VkImageView, const void*)) \
  X(VkResult, vkCreateRenderPass, (VkDevice, const VkRenderPassCreateInfo*, const void*, VkRenderPass*)) \
  X(void, vkDestroyRenderPass, (VkDevice, VkRenderPass, const void*)) \
  X(VkResult, vkCreateFramebuffer, (VkDevice, const VkFramebufferCreateInfo*, const void*, VkFramebuffer*)) \
  X(void, vkDestroyFramebuffer, (VkDevice, VkFramebuffer, const void*)) \
  X(VkResult, vkCreateCommandPool, (VkDevice, const VkCommandPoolCreateInfo*, const void*, VkCommandPool*)) \
  X(void, vkDestroyCommandPool, (VkDevice, VkCommandPool, const void*)) \
  X(VkResult, vkAllocateCommandBuffers, (VkDevice, const VkCommandBufferAllocateInfo*, VkCommandBuffer*)) \
  X(VkResult, vkBeginCommandBuffer, (VkCommandBuffer, const VkCommandBufferBeginInfo*)) \
  X(VkResult, vkEndCommandBuffer, (VkCommandBuffer)) \
  X(VkResult, vkResetCommandBuffer, (VkCommandBuffer, VkFlags)) \
  X(void, vkCmdBeginRenderPass, (VkCommandBuffer, const VkRenderPassBeginInfo*, uint32_t)) \
  X(void, vkCmdEndRenderPass, (VkCommandBuffer)) \
  X(void, vkCmdClearAttachments, (VkCommandBuffer, uint32_t, const VkClearAttachment*, uint32_t, const VkClearRect*)) \
  X(void, vkCmdBindPipeline, (VkCommandBuffer, uint32_t, VkPipeline)) \
  X(void, vkCmdSetViewport, (VkCommandBuffer, uint32_t, uint32_t, const VkViewport*)) \
  X(void, vkCmdSetScissor, (VkCommandBuffer, uint32_t, uint32_t, const VkRect2D*)) \
  X(void, vkCmdPushConstants, (VkCommandBuffer, VkPipelineLayout, VkFlags, uint32_t, uint32_t, const void*)) \
  X(void, vkCmdDraw, (VkCommandBuffer, uint32_t, uint32_t, uint32_t, uint32_t)) \
  X(VkResult, vkCreateSemaphore, (VkDevice, const VkSemaphoreCreateInfo*, const void*, VkSemaphore*)) \
  X(void, vkDestroySemaphore, (VkDevice, VkSemaphore, const void*)) \
  X(VkResult, vkCreateFence, (VkDevice, const VkFenceCreateInfo*, const void*, VkFence*)) \
  X(void, vkDestroyFence, (VkDevice, VkFence, const void*)) \
  X(VkResult, vkWaitForFences, (VkDevice, uint32_t, const VkFence*, VkBool32, uint64_t)) \
  X(VkResult, vkResetFences, (VkDevice, uint32_t, const VkFence*)) \
  X(VkResult, vkQueueSubmit, (VkQueue, uint32_t, const VkSubmitInfo*, VkFence)) \
  X(VkResult, vkCreateShaderModule, (VkDevice, const VkShaderModuleCreateInfo*, const void*, VkShaderModule*)) \
  X(void, vkDestroyShaderModule, (VkDevice, VkShaderModule, const void*)) \
  X(VkResult, vkCreatePipelineLayout, (VkDevice, const VkPipelineLayoutCreateInfo*, const void*, VkPipelineLayout*)) \
  X(void, vkDestroyPipelineLayout, (VkDevice, VkPipelineLayout, const void*)) \
  X(VkResult, vkCreateGraphicsPipelines, (VkDevice, uint64_t, uint32_t, const VkGraphicsPipelineCreateInfo*, const void*, VkPipeline*)) \
  X(void, vkDestroyPipeline, (VkDevice, VkPipeline, const void*))

#define DECL(r, n, a) static r (*n) a;
VKF(DECL)

static void* g_lib;
static PFN_vkGetInstanceProcAddr g_gipa;
static char g_err[512] = "";
static int g_loaded = -1;

static void set_err(const char* fmt, const char* a) { snprintf(g_err, sizeof g_err, fmt, a ? a : ""); }

static int load_lib(void) {
    if (g_loaded >= 0) return g_loaded;
    g_loaded = 0;
#ifdef _WIN32
    g_lib = (void*)LoadLibraryA("vulkan-1.dll");
    if (g_lib) g_gipa = (PFN_vkGetInstanceProcAddr)(void*)GetProcAddress((HMODULE)g_lib, "vkGetInstanceProcAddr");
#elif defined(__APPLE__)
    g_lib = dlopen("libvulkan.1.dylib", RTLD_NOW); if (!g_lib) g_lib = dlopen("libMoltenVK.dylib", RTLD_NOW);
    if (g_lib) g_gipa = (PFN_vkGetInstanceProcAddr)dlsym(g_lib, "vkGetInstanceProcAddr");
#elif !defined(__wasi__)
    g_lib = dlopen("libvulkan.so.1", RTLD_NOW); if (!g_lib) g_lib = dlopen("libvulkan.so", RTLD_NOW);
    if (g_lib) g_gipa = (PFN_vkGetInstanceProcAddr)dlsym(g_lib, "vkGetInstanceProcAddr");
#endif
    if (!g_lib || !g_gipa) {
        set_err("no se encontró el cargador de Vulkan (vulkan-1). Instala o actualiza el controlador de tu tarjeta gráfica%s", "");
        return 0;
    }
    vkCreateInstance = (void*)g_gipa(NULL, "vkCreateInstance");
    if (!vkCreateInstance) { set_err("el cargador de Vulkan está incompleto%s", ""); return 0; }
    g_loaded = 1;
    return 1;
}

static void load_instance_fns(VkInstance inst) {
#define LOADF(r, n, a) if (strcmp(#n, "vkCreateInstance")) n = (void*)g_gipa(inst, #n);
    VKF(LOADF)
}

/* ---------------------------------------------------------------- estado */
typedef struct {
    VkInstance inst; VkPhysicalDevice gpu; VkDevice dev; VkQueue queue; uint32_t qfam;
    VkSurfaceKHR surface; VkSwapchainKHR swap; uint32_t format; VkExtent2D ext;
    uint32_t nimg; VkImage img[8]; VkImageView view[8]; VkFramebuffer fb[8]; VkSemaphore done[8];
    VkRenderPass rp; VkCommandPool pool; VkCommandBuffer cmd; VkSemaphore avail; VkFence fence;
    uint32_t cur; int in_frame, resized, vsync;
    char gpu_name[256];
#ifdef _WIN32
    HWND hwnd;
#endif
    int open, should_close, keys[256], mouse[3]; double mx, my;
    double t0, last, dt; int frames; double fps_t; double fps;
} vk_state;
static vk_state V;

typedef struct { VkPipeline pipe; VkPipelineLayout layout; } vk_pipe;
static vk_pipe g_pipes[32]; static int g_npipes;
static float g_push[32];

static double now_s(void) {
#ifdef _WIN32
    LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / (double)f.QuadPart;
#else
    return lich_time_now();
#endif
}

/* ---------------------------------------------------------------- información */
static VkInstance make_instance(int with_surface) {
    VkApplicationInfo app = { 0, NULL, "Lich", 1, "Lich", 1, VK_API_1_0 };
    const char* exts[2] = { "VK_KHR_surface", "VK_KHR_win32_surface" };
    VkInstanceCreateInfo ci = { 1, NULL, 0, &app, 0, NULL, with_surface ? 2u : 0u, exts };
    VkInstance inst = NULL;
    VkResult r = vkCreateInstance(&ci, NULL, &inst);
    if (r != 0) { char b[32]; snprintf(b, sizeof b, "%d", (int)r); set_err("vkCreateInstance falló (código %s)", b); return NULL; }
    load_instance_fns(inst);
    return inst;
}

static const char* type_name(uint32_t t) {
    switch (t) { case 1: return "integrada"; case 2: return "dedicada"; case 3: return "virtual"; case 4: return "CPU"; default: return "otra"; }
}

bool lich_vk_available(void) {
    if (!load_lib()) return false;
    VkInstance inst = make_instance(0);
    if (!inst) return false;
    uint32_t n = 0; vkEnumeratePhysicalDevices(inst, &n, NULL);
    vkDestroyInstance(inst, NULL);
    if (n == 0) { set_err("Vulkan está instalado pero no hay ninguna GPU compatible%s", ""); return false; }
    return true;
}

lich_str lich_vk_error(void) { return lich_str_from_cstr(g_err); }

lich_list lich_vk_devices(void) {
    lich_list out = { 0 };
    if (!load_lib()) return out;
    VkInstance inst = make_instance(0);
    if (!inst) return out;
    uint32_t n = 0; vkEnumeratePhysicalDevices(inst, &n, NULL);
    VkPhysicalDevice devs[16]; if (n > 16) n = 16;
    vkEnumeratePhysicalDevices(inst, &n, devs);
    for (uint32_t i = 0; i < n; i++) {
        unsigned char props[2048]; memset(props, 0, sizeof props);
        vkGetPhysicalDeviceProperties(devs[i], props);
        uint32_t api = *(uint32_t*)(props + 0), type = *(uint32_t*)(props + 16);
        char line[400];
        snprintf(line, sizeof line, "%s (GPU %s, Vulkan %u.%u.%u)", (char*)(props + 20), type_name(type),
                 api >> 22, (api >> 12) & 0x3FF, api & 0xFFF);
        lich_str s = lich_str_own(lich_str_from_cstr(line));
        lich_list_push(&out, &s, sizeof s);
    }
    vkDestroyInstance(inst, NULL);
    return out;
}

/* ---------------------------------------------------------------- ventana (Win32) */
#ifdef _WIN32
static LRESULT CALLBACK vk_wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CLOSE: V.should_close = 1; return 0;
    case WM_SIZE: V.resized = 1; return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: if (w < 256) V.keys[w] = 1; if (w == VK_ESCAPE) V.should_close = 1; return 0;
    case WM_KEYUP: case WM_SYSKEYUP: if (w < 256) V.keys[w] = 0; return 0;
    case WM_MOUSEMOVE: V.mx = (short)LOWORD(l); V.my = (short)HIWORD(l); return 0;
    case WM_LBUTTONDOWN: V.mouse[0] = 1; return 0; case WM_LBUTTONUP: V.mouse[0] = 0; return 0;
    case WM_RBUTTONDOWN: V.mouse[1] = 1; return 0; case WM_RBUTTONUP: V.mouse[1] = 0; return 0;
    case WM_MBUTTONDOWN: V.mouse[2] = 1; return 0; case WM_MBUTTONUP: V.mouse[2] = 0; return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
#endif

/* ---------------------------------------------------------------- swapchain */
static void destroy_swap(int keep_swapchain) {
    for (uint32_t i = 0; i < V.nimg; i++) {
        if (V.fb[i]) vkDestroyFramebuffer(V.dev, V.fb[i], NULL);
        if (V.view[i]) vkDestroyImageView(V.dev, V.view[i], NULL);
        if (V.done[i]) vkDestroySemaphore(V.dev, V.done[i], NULL);
        V.fb[i] = 0; V.view[i] = 0; V.done[i] = 0;
    }
    if (!keep_swapchain && V.swap) { vkDestroySwapchainKHR(V.dev, V.swap, NULL); V.swap = 0; }
}

static int make_swap(void) {
    VkSurfaceCapabilitiesKHR caps; vkGetPhysicalDeviceSurfaceCapabilitiesKHR(V.gpu, V.surface, &caps);
    VkExtent2D ext = caps.currentExtent;
    if (ext.width == 0xFFFFFFFFu) {
#ifdef _WIN32
        RECT rc; GetClientRect(V.hwnd, &rc); ext.width = rc.right; ext.height = rc.bottom;
#endif
    }
    if (ext.width == 0 || ext.height == 0) return 0;   /* ventana minimizada */
    uint32_t count = caps.minImageCount + 1;
    if (caps.maxImageCount && count > caps.maxImageCount) count = caps.maxImageCount;
    if (count > 8) count = 8;
    uint32_t pm[16], npm = 16; vkGetPhysicalDeviceSurfacePresentModesKHR(V.gpu, V.surface, &npm, pm);
    uint32_t mode = 2; /* FIFO (vsync), siempre disponible */
    if (!V.vsync) for (uint32_t i = 0; i < npm; i++) { if (pm[i] == 1) { mode = 1; break; } if (pm[i] == 0) mode = 0; }
    VkSwapchainKHR old = V.swap;
    VkSwapchainCreateInfoKHR ci = { 1000001000, NULL, 0, V.surface, count, V.format, 0, ext, 1, 0x10 | 0x2, 0, 0, NULL,
                                    caps.currentTransform, 1, mode, 1, old };
    if (!(caps.supportedCompositeAlpha & 1)) ci.compositeAlpha = caps.supportedCompositeAlpha & -caps.supportedCompositeAlpha;
    if (vkCreateSwapchainKHR(V.dev, &ci, NULL, &V.swap) != 0) { set_err("no se pudo crear la swapchain%s", ""); return 0; }
    if (old) vkDestroySwapchainKHR(V.dev, old, NULL);
    V.ext = ext;
    V.nimg = 8; vkGetSwapchainImagesKHR(V.dev, V.swap, &V.nimg, V.img);
    for (uint32_t i = 0; i < V.nimg; i++) {
        VkImageViewCreateInfo vi = { 15, NULL, 0, V.img[i], 1, V.format, { 0, 0, 0, 0 }, { 1, 0, 1, 0, 1 } };
        vkCreateImageView(V.dev, &vi, NULL, &V.view[i]);
        VkFramebufferCreateInfo fi = { 37, NULL, 0, V.rp, 1, &V.view[i], ext.width, ext.height, 1 };
        vkCreateFramebuffer(V.dev, &fi, NULL, &V.fb[i]);
        VkSemaphoreCreateInfo si = { 9, NULL, 0 };
        vkCreateSemaphore(V.dev, &si, NULL, &V.done[i]);
    }
    V.resized = 0;
    return 1;
}

static void recreate(void) {
    vkDeviceWaitIdle(V.dev);
    destroy_swap(1);
    make_swap();
}

bool lich_vk_open(int64_t w, int64_t h, lich_str title) {
#ifndef _WIN32
    (void)w; (void)h; (void)title;
    set_err("las ventanas Vulkan de Lich sólo están disponibles en Windows por ahora%s", "");
    return false;
#else
    if (V.open) return true;
    if (!load_lib()) return false;
    memset(&V, 0, sizeof V);
    V.vsync = 1;
    V.inst = make_instance(1);
    if (!V.inst) return false;
    /* ventana */
    WNDCLASSW wc = { 0 }; wc.lpfnWndProc = vk_wndproc; wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"LichVulkan"; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassW(&wc);
    RECT rc = { 0, 0, (LONG)w, (LONG)h }; AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    wchar_t wt[256]; int n = MultiByteToWideChar(CP_UTF8, 0, title.ptr, (int)title.len, wt, 255); wt[n] = 0;
    V.hwnd = CreateWindowExW(0, L"LichVulkan", wt, WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
                             rc.right - rc.left, rc.bottom - rc.top, NULL, NULL, wc.hInstance, NULL);
    VkWin32SurfaceCreateInfoKHR si = { 1000009000, NULL, 0, wc.hInstance, V.hwnd };
    if (!vkCreateWin32SurfaceKHR || vkCreateWin32SurfaceKHR(V.inst, &si, NULL, &V.surface) != 0) {
        set_err("no se pudo crear la superficie Vulkan de la ventana%s", ""); return false;
    }
    /* GPU con cola gráfica que pueda presentar (prefiere la dedicada) */
    uint32_t nd = 16; VkPhysicalDevice devs[16]; vkEnumeratePhysicalDevices(V.inst, &nd, devs);
    int best = -1, best_score = -1; uint32_t best_q = 0;
    for (uint32_t i = 0; i < nd; i++) {
        uint32_t nq = 16; VkQueueFamilyProperties qf[16]; vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &nq, qf);
        for (uint32_t q = 0; q < nq; q++) {
            VkBool32 pres = 0; vkGetPhysicalDeviceSurfaceSupportKHR(devs[i], q, V.surface, &pres);
            if ((qf[q].queueFlags & 1) && pres) {
                unsigned char props[2048]; vkGetPhysicalDeviceProperties(devs[i], props);
                uint32_t type = *(uint32_t*)(props + 16);
                int score = type == 2 ? 3 : type == 1 ? 2 : 1;
                if (score > best_score) { best = (int)i; best_score = score; best_q = q; snprintf(V.gpu_name, sizeof V.gpu_name, "%s", (char*)(props + 20)); }
                break;
            }
        }
    }
    if (best < 0) { set_err("ninguna GPU puede dibujar en esta ventana%s", ""); return false; }
    V.gpu = devs[best]; V.qfam = best_q;
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qi = { 2, NULL, 0, V.qfam, 1, &prio };
    const char* dext[1] = { "VK_KHR_swapchain" };
    VkDeviceCreateInfo di = { 3, NULL, 0, 1, &qi, 0, NULL, 1, dext, NULL };
    if (vkCreateDevice(V.gpu, &di, NULL, &V.dev) != 0) { set_err("vkCreateDevice falló%s", ""); return false; }
    vkGetDeviceQueue(V.dev, V.qfam, 0, &V.queue);
    /* formato de la superficie: BGRA8 si se puede */
    uint32_t nf = 32; VkSurfaceFormatKHR fm[32]; vkGetPhysicalDeviceSurfaceFormatsKHR(V.gpu, V.surface, &nf, fm);
    V.format = nf ? fm[0].format : 44;
    for (uint32_t i = 0; i < nf; i++) if (fm[i].format == 44 || fm[i].format == 37) { V.format = fm[i].format; break; }
    /* render pass: un adjunto de color que se limpia y se presenta */
    VkAttachmentDescription att = { 0, V.format, 1, 1, 0, 2, 1, 0, LAYOUT_PRESENT };
    VkAttachmentReference ref = { 0, 2 };
    VkSubpassDescription sub = { 0, 0, 0, NULL, 1, &ref, NULL, NULL, 0, NULL };
    VkSubpassDependency dep = { 0xFFFFFFFFu, 0, 0x400, 0x400, 0, 0x100, 0 };
    VkRenderPassCreateInfo rpi = { 38, NULL, 0, 1, &att, 1, &sub, 1, &dep };
    if (vkCreateRenderPass(V.dev, &rpi, NULL, &V.rp) != 0) { set_err("vkCreateRenderPass falló%s", ""); return false; }
    VkCommandPoolCreateInfo pci = { 39, NULL, 2, V.qfam };
    vkCreateCommandPool(V.dev, &pci, NULL, &V.pool);
    VkCommandBufferAllocateInfo ai = { 40, NULL, V.pool, 0, 1 };
    vkAllocateCommandBuffers(V.dev, &ai, &V.cmd);
    VkSemaphoreCreateInfo sci = { 9, NULL, 0 }; vkCreateSemaphore(V.dev, &sci, NULL, &V.avail);
    VkFenceCreateInfo fci = { 8, NULL, 1 }; vkCreateFence(V.dev, &fci, NULL, &V.fence);
    if (!make_swap()) return false;
    V.open = 1; V.t0 = V.last = V.fps_t = now_s(); V.dt = 1.0 / 60.0;
    return true;
#endif
}

void lich_vk_vsync(bool on) { V.vsync = on; if (V.open) V.resized = 1; }

bool lich_vk_running(void) {
#ifdef _WIN32
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
#endif
    return V.open && !V.should_close;
}

/* ---------------------------------------------------------------- dibujo */
static VkClearValue rgb(uint32_t c) {
    /* mismo formato que std/game: 0xRRGGBBAA */
    VkClearValue v; v.f[0] = ((c >> 24) & 255) / 255.0f; v.f[1] = ((c >> 16) & 255) / 255.0f; v.f[2] = ((c >> 8) & 255) / 255.0f; v.f[3] = (c & 255) / 255.0f;
    return v;
}

bool lich_vk_begin(uint32_t color) {
    if (!V.open) return false;
    double t = now_s(); V.dt = t - V.last; V.last = t; V.frames++;
    if (t - V.fps_t >= 0.5) { V.fps = V.frames / (t - V.fps_t); V.frames = 0; V.fps_t = t; }
    if (V.resized) recreate();
    if (!V.fb[0]) {
#ifdef _WIN32
        Sleep(16);
#endif
        recreate(); if (!V.fb[0]) return false; }
    vkWaitForFences(V.dev, 1, &V.fence, 1, UINT64_MAX);
    VkResult r = vkAcquireNextImageKHR(V.dev, V.swap, UINT64_MAX, V.avail, 0, &V.cur);
    if (r == VK_OUT_OF_DATE) { recreate(); return false; }
    vkResetFences(V.dev, 1, &V.fence);
    vkResetCommandBuffer(V.cmd, 0);
    VkCommandBufferBeginInfo bi = { 42, NULL, 1, NULL };
    vkBeginCommandBuffer(V.cmd, &bi);
    VkClearValue cv = rgb(color);
    VkRenderPassBeginInfo rb = { 43, NULL, V.rp, V.fb[V.cur], { { 0, 0 }, V.ext }, 1, &cv };
    vkCmdBeginRenderPass(V.cmd, &rb, 0);
    V.in_frame = 1;
    return true;
}

static void clip_rect(double x, double y, double w, double h, VkClearRect* out, int* ok) {
    double x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    double x1 = x + w > V.ext.width ? V.ext.width : x + w, y1 = y + h > V.ext.height ? V.ext.height : y + h;
    *ok = x1 > x0 && y1 > y0;
    out->rect.offset.x = (int32_t)x0; out->rect.offset.y = (int32_t)y0;
    out->rect.extent.width = (uint32_t)(x1 - x0 + 0.5); out->rect.extent.height = (uint32_t)(y1 - y0 + 0.5);
    out->baseArrayLayer = 0; out->layerCount = 1;
    if (out->rect.extent.width == 0 || out->rect.extent.height == 0) *ok = 0;
}

void lich_vk_rect(double x, double y, double w, double h, uint32_t color) {
    if (!V.in_frame) return;
    VkClearRect cr; int ok; clip_rect(x, y, w, h, &cr, &ok);
    if (!ok) return;
    VkClearAttachment ca = { 1, 0, rgb(color) };
    vkCmdClearAttachments(V.cmd, 1, &ca, 1, &cr);
}

/* texto: se rasteriza con GDI y se dibuja como tiras horizontales de píxeles */
void lich_vk_text(double x, double y, lich_str s, double size, uint32_t color) {
#ifdef _WIN32
    if (!V.in_frame || s.len == 0) return;
    int px = (int)(size < 6 ? 6 : size);
    wchar_t ws[512]; int n = MultiByteToWideChar(CP_UTF8, 0, s.ptr, (int)(s.len > 500 ? 500 : s.len), ws, 511);
    HDC dc = CreateCompatibleDC(NULL);
    HFONT f = CreateFontW(-px, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, NONANTIALIASED_QUALITY, 0, L"Segoe UI");
    HGDIOBJ of = SelectObject(dc, f);
    SIZE sz; GetTextExtentPoint32W(dc, ws, n, &sz);
    if (sz.cx <= 0 || sz.cy <= 0 || sz.cx > 4096) { SelectObject(dc, of); DeleteObject(f); DeleteDC(dc); return; }
    BITMAPINFO bi = { 0 }; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = sz.cx; bi.bmiHeader.biHeight = -sz.cy;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    uint32_t* bits = NULL; HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
    HGDIOBJ ob = SelectObject(dc, bmp);
    memset(bits, 0, (size_t)sz.cx * sz.cy * 4);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255)); TextOutW(dc, 0, 0, ws, n);
    GdiFlush();
    VkClearRect rects[1024]; int nr = 0;
    VkClearAttachment ca = { 1, 0, rgb(color) };
    for (int row = 0; row < sz.cy; row++) {
        int start = -1;
        for (int col = 0; col <= sz.cx; col++) {
            int on = col < sz.cx && (bits[row * sz.cx + col] & 0xFF) > 100;
            if (on && start < 0) start = col;
            if (!on && start >= 0) {
                int ok; clip_rect(x + start, y + row, col - start, 1, &rects[nr], &ok);
                if (ok) nr++;
                start = -1;
                if (nr == 1024) { vkCmdClearAttachments(V.cmd, 1, &ca, nr, rects); nr = 0; }
            }
        }
    }
    if (nr) vkCmdClearAttachments(V.cmd, 1, &ca, nr, rects);
    SelectObject(dc, ob); DeleteObject(bmp); SelectObject(dc, of); DeleteObject(f); DeleteDC(dc);
#else
    (void)x; (void)y; (void)s; (void)size; (void)color;
#endif
}

void lich_vk_end(void) {
    if (!V.in_frame) return;
    vkCmdEndRenderPass(V.cmd);
    vkEndCommandBuffer(V.cmd);
    VkFlags stage = 0x400;
    VkSubmitInfo si = { 4, NULL, 1, &V.avail, &stage, 1, &V.cmd, 1, &V.done[V.cur] };
    vkQueueSubmit(V.queue, 1, &si, V.fence);
    VkPresentInfoKHR pi = { 1000001001, NULL, 1, &V.done[V.cur], 1, &V.swap, &V.cur, NULL };
    VkResult r = vkQueuePresentKHR(V.queue, &pi);
    if (r == VK_OUT_OF_DATE || r == VK_SUBOPTIMAL) V.resized = 1;
    V.in_frame = 0;
}

/* ---------------------------------------------------------------- pipelines con shaders propios */
static int load_file(const char* path, uint32_t** out, size_t* size) {
    FILE* f = fopen(path, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n <= 0 || n % 4) { fclose(f); return 0; }
    *out = (uint32_t*)malloc((size_t)n); *size = (size_t)fread(*out, 1, (size_t)n, f); fclose(f);
    return *size == (size_t)n;
}

static int64_t make_pipeline(const uint32_t* vs, size_t vn, const uint32_t* fs, size_t fn, int blend) {
    if (!V.open) { set_err("abre primero la ventana con vk.open()%s", ""); return -1; }
    if (g_npipes >= 32) { set_err("demasiados pipelines (máximo 32)%s", ""); return -1; }
    VkShaderModule mv = 0, mf = 0;
    VkShaderModuleCreateInfo a = { 16, NULL, 0, vn, vs }, b = { 16, NULL, 0, fn, fs };
    if (vkCreateShaderModule(V.dev, &a, NULL, &mv) != 0 || vkCreateShaderModule(V.dev, &b, NULL, &mf) != 0) {
        set_err("SPIR-V inválido: compila tus shaders con  glslc shader.vert -o shader.vert.spv%s", ""); return -1;
    }
    VkPipelineShaderStageCreateInfo st[2] = { { 18, NULL, 0, 1, mv, "main", NULL }, { 18, NULL, 0, 0x10, mf, "main", NULL } };
    VkPipelineVertexInputStateCreateInfo vi = { 19, NULL, 0, 0, NULL, 0, NULL };
    VkPipelineInputAssemblyStateCreateInfo ia = { 20, NULL, 0, 3, 0 };
    VkPipelineViewportStateCreateInfo vp = { 22, NULL, 0, 1, NULL, 1, NULL };
    VkPipelineRasterizationStateCreateInfo rs = { 23, NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.0f };
    VkPipelineMultisampleStateCreateInfo ms = { 24, NULL, 0, 1, 0, 0, NULL, 0, 0 };
    VkPipelineColorBlendAttachmentState cba = { (VkBool32)blend, 6, 7, 0, 1, 7, 0, 0xF };
    VkPipelineColorBlendStateCreateInfo cb = { 26, NULL, 0, 0, 0, 1, &cba, { 0, 0, 0, 0 } };
    uint32_t dyn[2] = { 0, 1 };
    VkPipelineDynamicStateCreateInfo ds = { 27, NULL, 0, 2, dyn };
    VkPushConstantRange pr = { 0x11, 0, 128 };
    VkPipelineLayoutCreateInfo li = { 30, NULL, 0, 0, NULL, 1, &pr };
    vk_pipe* p = &g_pipes[g_npipes];
    vkCreatePipelineLayout(V.dev, &li, NULL, &p->layout);
    VkGraphicsPipelineCreateInfo gi = { 28, NULL, 0, 2, st, &vi, &ia, NULL, &vp, &rs, &ms, NULL, &cb, &ds, p->layout, V.rp, 0, 0, -1 };
    VkResult r = vkCreateGraphicsPipelines(V.dev, 0, 1, &gi, NULL, &p->pipe);
    vkDestroyShaderModule(V.dev, mv, NULL); vkDestroyShaderModule(V.dev, mf, NULL);
    if (r != 0) { set_err("no se pudo crear el pipeline gráfico (¿shaders incompatibles?)%s", ""); return -1; }
    return g_npipes++;
}

int64_t lich_vk_pipeline(lich_str vert_path, lich_str frag_path, bool blend) {
    uint32_t *vs = NULL, *fs = NULL; size_t vn = 0, fn = 0;
    if (!load_file(lich_str_cstr(vert_path), &vs, &vn)) { set_err("no se pudo leer el shader %s", lich_str_cstr(vert_path)); return -1; }
    if (!load_file(lich_str_cstr(frag_path), &fs, &fn)) { free(vs); set_err("no se pudo leer el shader %s", lich_str_cstr(frag_path)); return -1; }
    int64_t id = make_pipeline(vs, vn, fs, fn, blend);
    free(vs); free(fs);
    return id;
}

int64_t lich_vk_pipeline_words(lich_list vert, lich_list frag, bool blend) {
    return make_pipeline((const uint32_t*)vert.data, (size_t)vert.len * 4, (const uint32_t*)frag.data, (size_t)frag.len * 4, blend);
}

void lich_vk_param(int64_t i, double v) { if (i >= 0 && i < 32) g_push[i] = (float)v; }

void lich_vk_draw(int64_t id, int64_t vertices) {
    if (!V.in_frame || id < 0 || id >= g_npipes) return;
    vk_pipe* p = &g_pipes[id];
    vkCmdBindPipeline(V.cmd, 0, p->pipe);
    VkViewport vp = { 0, 0, (float)V.ext.width, (float)V.ext.height, 0, 1 };
    VkRect2D sc = { { 0, 0 }, V.ext };
    vkCmdSetViewport(V.cmd, 0, 1, &vp); vkCmdSetScissor(V.cmd, 0, 1, &sc);
    vkCmdPushConstants(V.cmd, p->layout, 0x11, 0, 128, g_push);
    vkCmdDraw(V.cmd, (uint32_t)vertices, 1, 0, 0);
}

/* ---------------------------------------------------------------- consultas y cierre */
int64_t lich_vk_width(void) { return V.ext.width; }
int64_t lich_vk_height(void) { return V.ext.height; }
double lich_vk_dt(void) { return V.dt; }
double lich_vk_time(void) { return V.open ? now_s() - V.t0 : 0; }
double lich_vk_fps(void) { return V.fps; }
lich_str lich_vk_gpu(void) { return lich_str_from_cstr(V.gpu_name); }
bool lich_vk_key(int64_t k) { return k >= 0 && k < 256 && V.keys[k]; }
double lich_vk_mouse_x(void) { return V.mx; }
double lich_vk_mouse_y(void) { return V.my; }
bool lich_vk_mouse_down(int64_t b) { return b >= 0 && b < 3 && V.mouse[b]; }

void lich_vk_close(void) {
    if (!V.open) return;
    vkDeviceWaitIdle(V.dev);
    for (int i = 0; i < g_npipes; i++) { vkDestroyPipeline(V.dev, g_pipes[i].pipe, NULL); vkDestroyPipelineLayout(V.dev, g_pipes[i].layout, NULL); }
    g_npipes = 0;
    destroy_swap(0);
    vkDestroySemaphore(V.dev, V.avail, NULL); vkDestroyFence(V.dev, V.fence, NULL);
    vkDestroyCommandPool(V.dev, V.pool, NULL); vkDestroyRenderPass(V.dev, V.rp, NULL);
    vkDestroyDevice(V.dev, NULL);
    vkDestroySurfaceKHR(V.inst, V.surface, NULL); vkDestroyInstance(V.inst, NULL);
#ifdef _WIN32
    DestroyWindow(V.hwnd);
#endif
    V.open = 0;
}
