#include "fov.h"

#include <atomic>

#include "log.h"

namespace de::fov {
namespace {
std::atomic<bool> g_enabled{false};
std::atomic<float> g_vertical_degrees{0.0f};
std::atomic<float> g_scale{1.0f};
std::atomic<bool> g_installed{false};
}  // namespace

void SetConfig(bool enabled, float vertical_degrees, float scale) {
  g_enabled.store(enabled, std::memory_order_relaxed);
  g_vertical_degrees.store(vertical_degrees, std::memory_order_relaxed);
  g_scale.store(scale, std::memory_order_relaxed);
}

bool Install(std::uint8_t*, std::size_t, const std::uint8_t*, std::size_t) {
  DE_LOGI("FOV module: not available in this build (feature disabled).");
  return false;
}

bool Available() { return g_installed.load(std::memory_order_relaxed); }

}  // namespace de::fov
