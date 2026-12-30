// Detroit: Become Human Enhanced - mod lifecycle (config, patches, watcher).
#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

namespace de {

// Called from DllMain on DLL_PROCESS_ATTACH / DLL_PROCESS_DETACH.
void ModOnProcessAttach(HMODULE self);
void ModOnProcessDetach();

// Called by the first intercepted Vulkan export (never from DllMain): starts
// the configuration watcher thread.
void ModOnFirstHookCall();

// Called by the Vulkan proxy after a swapchain was created.
void ModOnSwapchainCreated(std::uint32_t width, std::uint32_t height);
// Called by the Vulkan proxy after a swapchain was destroyed.
void ModOnSwapchainDestroyed();
// Called by the Vulkan proxy after every vkQueuePresentKHR (any thread).
void ModOnPresent();

const std::wstring& ModDirectory();

}  // namespace de
