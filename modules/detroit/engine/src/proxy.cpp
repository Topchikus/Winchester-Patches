// Detroit: Become Human Enhanced - vulkan-1.dll proxy.
//
// The game imports 128 functions from vulkan-1.dll. This DLL is placed next to
// DetroitBecomeHuman.exe so Windows loads it instead of the system loader. It
// loads the real system Vulkan loader (%SystemRoot%\System32\vulkan-1.dll) by
// full path and forwards every export to it through naked MASM jumps
// (proxy_stubs.asm). Only vkCreateInstance, vkCreateSwapchainKHR,
// vkGetInstanceProcAddr and vkGetDeviceProcAddr run C++ code here: they start
// the mod's watcher thread and report the swapchain extent to the ultrawide
// fix. No DRM, anticheat or network functionality is involved.
#define VK_NO_PROTOTYPES

#include <windows.h>

#include <vulkan/vulkan.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "log.h"
#include "mod.h"
#include "util.h"

// Real loader entry points, one pointer slot per export. The generated stubs
// in proxy_stubs.asm jump through these (or through the C++ hooks below).
extern "C" {
#define X(name) void* g_real_##name = nullptr;
#include "proxy_real.inc"
DE_VULKAN_EXPORTS
#undef X
}

// C++ hooks called by the MASM stubs for the intercepted exports.
extern "C" {
VKAPI_ATTR VkResult VKAPI_CALL de_vkCreateInstance(const VkInstanceCreateInfo* create_info,
                                                   const VkAllocationCallbacks* allocator,
                                                   VkInstance* instance);
VKAPI_ATTR VkResult VKAPI_CALL de_vkCreateSwapchainKHR(VkDevice device,
                                                       const VkSwapchainCreateInfoKHR* create_info,
                                                       const VkAllocationCallbacks* allocator,
                                                       VkSwapchainKHR* swapchain);
VKAPI_ATTR void VKAPI_CALL de_vkDestroySwapchainKHR(VkDevice device, VkSwapchainKHR swapchain,
                                                    const VkAllocationCallbacks* allocator);
VKAPI_ATTR VkResult VKAPI_CALL de_vkQueuePresentKHR(VkQueue queue, const VkPresentInfoKHR* present_info);
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL de_vkGetInstanceProcAddr(VkInstance instance, const char* name);
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL de_vkGetDeviceProcAddr(VkDevice device, const char* name);
}

namespace {

struct RealEntry {
  const char* name;
  void** slot;
  void* gipa_hook;  // returned by vkGetInstanceProcAddr, or null
  void* gdpa_hook;  // returned by vkGetDeviceProcAddr, or null
};

const RealEntry kEntries[] = {
#include "proxy_table.inc"
};
constexpr std::size_t kEntryCount = sizeof(kEntries) / sizeof(kEntries[0]);

HMODULE g_self_module = nullptr;
HMODULE g_real_module = nullptr;

// Fallback for exports the real loader did not provide: returns
// VK_ERROR_INITIALIZATION_FAILED so the caller fails cleanly instead of crashing.
extern "C" VkResult VKAPI_CALL de_unsupported_stub() { return VK_ERROR_INITIALIZATION_FAILED; }

template <typename T>
T Real(void** slot) {
  return reinterpret_cast<T>(*slot);
}

void ResolveExports(HMODULE real) {
  for (const RealEntry& entry : kEntries) {
    FARPROC proc = real != nullptr ? GetProcAddress(real, entry.name) : nullptr;
    if (proc == nullptr) {
      *entry.slot = reinterpret_cast<void*>(&de_unsupported_stub);
    } else {
      *entry.slot = reinterpret_cast<void*>(proc);
    }
  }
}

void ResolveRealLoader() {
  wchar_t system_dir[MAX_PATH] = {};
  const UINT length = GetSystemDirectoryW(system_dir, MAX_PATH);
  if (length == 0 || length >= MAX_PATH - 16) return;
  std::wstring path(system_dir, length);
  path += L"\\vulkan-1.dll";

  const HMODULE real = LoadLibraryExW(path.c_str(), nullptr, 0);
  if (real == nullptr) {
    DE_LOGE("Could not load the system Vulkan loader %s: %s", de::WideToUtf8(path).c_str(),
            de::Win32ErrorText(GetLastError()).c_str());
    return;
  }
  if (real == g_self_module) {
    DE_LOGE("Loading %s returned the proxy itself; refusing to forward to ourselves.", de::WideToUtf8(path).c_str());
    return;
  }
  g_real_module = real;
  ResolveExports(real);
  DE_LOGI("Real Vulkan loader loaded: %s (base %p).", de::WideToUtf8(path).c_str(), static_cast<void*>(real));
}

void* FindHook(const char* name, bool instance_lookup) {
  if (name == nullptr) return nullptr;
  for (const RealEntry& entry : kEntries) {
    if (std::strcmp(entry.name, name) == 0) {
      return instance_lookup ? entry.gipa_hook : entry.gdpa_hook;
    }
  }
  return nullptr;
}

}  // namespace

// ---- Intercepted exports ---------------------------------------------------

extern "C" VKAPI_ATTR VkResult VKAPI_CALL de_vkCreateInstance(const VkInstanceCreateInfo* create_info,
                                                              const VkAllocationCallbacks* allocator,
                                                              VkInstance* instance) {
  de::ModOnFirstHookCall();
  const auto real = Real<PFN_vkCreateInstance>(&g_real_vkCreateInstance);
  const VkResult result = real(create_info, allocator, instance);
  if (result == VK_SUCCESS) {
    DE_LOGI("vkCreateInstance succeeded.");
  } else {
    DE_LOGW("vkCreateInstance failed: VkResult %d.", static_cast<int>(result));
  }
  return result;
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL de_vkCreateSwapchainKHR(VkDevice device,
                                                                  const VkSwapchainCreateInfoKHR* create_info,
                                                                  const VkAllocationCallbacks* allocator,
                                                                  VkSwapchainKHR* swapchain) {
  de::ModOnFirstHookCall();
  const auto real = Real<PFN_vkCreateSwapchainKHR>(&g_real_vkCreateSwapchainKHR);
  const VkResult result = real(device, create_info, allocator, swapchain);
  if (result == VK_SUCCESS && create_info != nullptr) {
    const std::uint32_t width = create_info->imageExtent.width;
    const std::uint32_t height = create_info->imageExtent.height;
    if (width != 0u && height != 0u && width != 0xFFFFFFFFu && height != 0xFFFFFFFFu) {
      de::ModOnSwapchainCreated(width, height);
    } else {
      DE_LOGW("Swapchain created with undefined extent %ux%u; keeping the previous extent.", width, height);
    }
  } else if (result != VK_SUCCESS) {
    DE_LOGW("vkCreateSwapchainKHR failed: VkResult %d.", static_cast<int>(result));
  }
  return result;
}

extern "C" VKAPI_ATTR void VKAPI_CALL de_vkDestroySwapchainKHR(VkDevice device, VkSwapchainKHR swapchain,
                                                               const VkAllocationCallbacks* allocator) {
  const auto real = Real<PFN_vkDestroySwapchainKHR>(&g_real_vkDestroySwapchainKHR);
  real(device, swapchain, allocator);
  de::ModOnSwapchainDestroyed();
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL de_vkQueuePresentKHR(VkQueue queue, const VkPresentInfoKHR* present_info) {
  const auto real = Real<PFN_vkQueuePresentKHR>(&g_real_vkQueuePresentKHR);
  const VkResult result = real(queue, present_info);
  if ((result==VK_SUCCESS||result==VK_SUBOPTIMAL_KHR)&&present_info&&present_info->swapchainCount)
    de::ModOnPresent();
  return result;
}

extern "C" VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL de_vkGetInstanceProcAddr(VkInstance instance,
                                                                             const char* name) {
  de::ModOnFirstHookCall();
  if (void* hook = FindHook(name, true); hook != nullptr) {
    return reinterpret_cast<PFN_vkVoidFunction>(hook);
  }
  const auto real = Real<PFN_vkGetInstanceProcAddr>(&g_real_vkGetInstanceProcAddr);
  return real(instance, name);
}

extern "C" VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL de_vkGetDeviceProcAddr(VkDevice device, const char* name) {
  de::ModOnFirstHookCall();
  if (void* hook = FindHook(name, false); hook != nullptr) {
    return reinterpret_cast<PFN_vkVoidFunction>(hook);
  }
  const auto real = Real<PFN_vkGetDeviceProcAddr>(&g_real_vkGetDeviceProcAddr);
  return real(device, name);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
  if (reason == DLL_PROCESS_ATTACH) {
    g_self_module = instance;
    DisableThreadLibraryCalls(instance);
    de::ModOnProcessAttach(instance);
    ResolveRealLoader();
    if (g_real_module == nullptr) {
      // Still point every slot at the safe stub so forwarded calls fail cleanly.
      ResolveExports(nullptr);
    }
  } else if (reason == DLL_PROCESS_DETACH) {
    if (reserved == nullptr) de::ModOnProcessDetach();
  }
  return TRUE;
}
