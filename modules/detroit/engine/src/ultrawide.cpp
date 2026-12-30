#include "ultrawide.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "hud_fix.h"
#include "log.h"
#include "util.h"

namespace de::ultrawide {
namespace {

constexpr float kVanillaAspect = 16.f / 9.f;
constexpr float kNativeUiHalfExtent = 0.5f;

// Steam build 12158144, PE timestamp 0x64DD1BF3, SizeOfImage 0x038C1000.
constexpr std::uint32_t kSteamTimestamp = 0x64DD1BF3u;
constexpr std::uint32_t kSteamImageSize = 0x038C1000u;

// The aspect getter pattern (21 bytes): two tiny "return 16/9" helpers back to
// back. The first one is the aspect getter we redirect; the second (at +9) is
// kept as part of the signature.
constexpr std::array<std::uint8_t, 21> kAspectPattern = {
    0xF3, 0x0F, 0x10, 0x05, 0x3D, 0x0C, 0xD4, 0x01, 0xC3, 0xF3, 0x0F,
    0x10, 0x05, 0x80, 0x0C, 0xD4, 0x01, 0xC3, 0xCC, 0xCC, 0xCC};
constexpr std::size_t kAspectInstructionOffset = 9u;
constexpr std::size_t kAspectInstructionSize = 8u;
constexpr std::size_t kAspectDisplacementOffset = 4u;
constexpr std::uintptr_t kAspectExpectedInstructionRva = 0x15C50Cu;
constexpr std::uintptr_t kAspectExpectedTargetRva = 0x1E9D194u;

// The Scaleform HUD half-extent load (33 bytes) inside the HUD layout function.
constexpr std::array<std::uint8_t, 33> kUiPattern = {
    0x48, 0x8B, 0x03, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x10, 0x48, 0x8B, 0x03, 0x48, 0x8B, 0xCB, 0xF3, 0x44,
    0x0F, 0x10, 0x35, 0x3F, 0xB0, 0x2D, 0x01, 0x44, 0x0F, 0x28, 0xC0, 0xF3, 0x45, 0x0F, 0x59, 0xC6};
constexpr std::size_t kUiInstructionOffset = 15u;
constexpr std::size_t kUiInstructionSize = 9u;
constexpr std::size_t kUiDisplacementOffset = 5u;
constexpr std::uintptr_t kUiExpectedInstructionRva = 0xBC1F04u;
constexpr std::uintptr_t kUiExpectedTargetRva = 0x1E9CF4Cu;
constexpr std::size_t kHudLayoutLoadOffset = 0x2D4u;

struct PatchData {
  volatile float aspect_ratio;  // offset 0
  volatile float ui_half_extent;  // offset 4
};

struct State {
  std::mutex mutex;
  bool installed = false;
  bool aspect_patch = false;
  bool ui_patch = false;
  bool hud_hook = false;
  bool aspect_fix_enabled = true;
  bool hud_layout_fix_enabled = true;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uintptr_t aspect_site = 0;
  std::uintptr_t ui_site = 0;
  std::int32_t aspect_original_disp = 0;
  std::int32_t ui_original_disp = 0;
  std::atomic<PatchData*> data{nullptr};
};

State g_state;
std::mutex g_values_mutex;
float g_active_aspect = kVanillaAspect;   // read by diagnostics only
float g_active_ui = kNativeUiHalfExtent;  // read by diagnostics only

// Atomic 32-bit access to the floats the game reads.
void StoreFloat(volatile float* field, float value) {
  std::uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof(bits));
  InterlockedExchange(reinterpret_cast<volatile LONG*>(const_cast<float*>(field)), static_cast<LONG>(bits));
}

float LoadFloat(const volatile float* field) {
  const LONG bits = *reinterpret_cast<const volatile LONG*>(const_cast<float*>(field));
  const std::uint32_t raw = static_cast<std::uint32_t>(bits);
  float value = 0.f;
  std::memcpy(&value, &raw, sizeof(value));
  return value;
}

struct ActiveValues {
  float aspect_ratio;
  float ui_half_extent;
};

ActiveValues CalculateActiveValues(std::uint32_t width, std::uint32_t height, bool aspect_fix,
                                   bool hud_layout_fix) {
  float detected = kVanillaAspect;
  if (width != 0u && height != 0u) detected = static_cast<float>(width) / static_cast<float>(height);
  const bool wide = aspect_fix && detected > kVanillaAspect + 1e-4f;
  const float active = wide ? detected : kVanillaAspect;
  const float ui_half_extent =
      (wide && hud_layout_fix) ? kNativeUiHalfExtent * active / kVanillaAspect : kNativeUiHalfExtent;
  return {active, ui_half_extent};
}

// Writes the current values into the two floats the game reads. Caller holds g_state.mutex.
void RefreshValuesLocked(const char* reason) {
  const ActiveValues values =
      CalculateActiveValues(g_state.width, g_state.height, g_state.aspect_fix_enabled,
                            g_state.hud_layout_fix_enabled && g_state.hud_hook);
  if (PatchData* const data = g_state.data.load(std::memory_order_relaxed); data != nullptr) {
    StoreFloat(&data->aspect_ratio, values.aspect_ratio);
    StoreFloat(&data->ui_half_extent, values.ui_half_extent);
  }
  {
    std::lock_guard<std::mutex> lock(g_values_mutex);
    g_active_aspect = values.aspect_ratio;
    g_active_ui = values.ui_half_extent;
  }
  const float detected = (g_state.width != 0u && g_state.height != 0u)
                             ? static_cast<float>(g_state.width) / static_cast<float>(g_state.height)
                             : kVanillaAspect;
  DE_LOGI("Widescreen values updated (%s): extent %ux%u, detected aspect %.6f, active aspect %.6f, "
          "UI half-extent %.6f (AspectRatioFix=%d, HudLayoutFix=%d).",
          reason, g_state.width, g_state.height, detected, values.aspect_ratio, values.ui_half_extent,
          g_state.aspect_fix_enabled ? 1 : 0, (g_state.hud_layout_fix_enabled && g_state.hud_hook) ? 1 : 0);
}

// Returns the number of occurrences and, when exactly one, its offset.
std::size_t FindPattern(const std::uint8_t* begin, std::size_t size, const std::uint8_t* pattern,
                        std::size_t pattern_size, std::size_t* found_offset) {
  std::size_t count = 0;
  if (pattern_size == 0 || size < pattern_size) return 0;
  const std::uint8_t* cursor = begin;
  const std::uint8_t* const end = begin + size;
  while (cursor + pattern_size <= end) {
    const void* hit = std::memchr(cursor, pattern[0], static_cast<std::size_t>(end - cursor) - pattern_size + 1);
    if (hit == nullptr) break;
    cursor = static_cast<const std::uint8_t*>(hit);
    if (std::memcmp(cursor, pattern, pattern_size) == 0) {
      ++count;
      if (count == 1 && found_offset != nullptr) *found_offset = static_cast<std::size_t>(cursor - begin);
      if (count > 1) break;
    }
    ++cursor;
  }
  return count;
}

struct PatchSite {
  std::uintptr_t instruction_rva = 0;
  std::uintptr_t original_target_rva = 0;
  std::size_t instruction_size = 0;
  std::size_t displacement_offset = 0;
  std::int32_t original_displacement = 0;
};

bool VerifySite(std::uint8_t* module_base, const PatchSite& expected, const std::uint8_t* instruction_bytes,
                std::size_t instruction_size, std::string* error) {
  const auto* instruction = module_base + expected.instruction_rva;
  if (std::memcmp(instruction, instruction_bytes, instruction_size) != 0) {
    *error = "instruction bytes changed before patching";
    return false;
  }
  std::int32_t displacement = 0;
  std::memcpy(&displacement, instruction + expected.displacement_offset, sizeof(displacement));
  const auto next = static_cast<std::intptr_t>(expected.instruction_rva + instruction_size);
  const auto target = static_cast<std::intptr_t>(next + displacement);
  if (target != static_cast<std::intptr_t>(expected.original_target_rva)) {
    char text[128];
    std::snprintf(text, sizeof(text), "instruction at RVA 0x%zX points to RVA 0x%zX, expected 0x%zX",
                  static_cast<std::size_t>(expected.instruction_rva), static_cast<std::size_t>(target),
                  static_cast<std::size_t>(expected.original_target_rva));
    *error = text;
    return false;
  }
  return true;
}

// Patches one RIP displacement to point at `target`. Returns false on failure.
bool ApplyRipPatch(std::uint8_t* instruction, std::size_t instruction_size, std::size_t displacement_offset,
                   const volatile void* target, std::int32_t* original_displacement, std::string* error) {
  std::int32_t old_disp = 0;
  std::memcpy(&old_disp, instruction + displacement_offset, sizeof(old_disp));
  const auto next = reinterpret_cast<std::intptr_t>(instruction + instruction_size);
  const auto delta = reinterpret_cast<std::intptr_t>(const_cast<const void*>(target)) - next;
  if (delta < INT32_MIN || delta > INT32_MAX) {
    *error = "patch data is out of RIP-relative range";
    return false;
  }
  const auto new_disp = static_cast<std::int32_t>(delta);
  if (old_disp == new_disp) {
    if (original_displacement != nullptr) *original_displacement = old_disp;
    return true;
  }
  if (!WriteCodeBytes(instruction + displacement_offset, &new_disp, sizeof(new_disp))) {
    *error = "could not change the code page protection";
    return false;
  }
  if (original_displacement != nullptr) *original_displacement = old_disp;
  return true;
}

}  // namespace

bool Install(std::uint8_t* module_base, std::size_t image_size, const std::uint8_t* text_begin,
             std::size_t text_size, std::string* error) {
  std::lock_guard<std::mutex> lock(g_state.mutex);
  if (g_state.installed) return true;
  const auto fail = [&](const std::string& reason) {
    if (error != nullptr) *error = reason;
    return false;
  };

  std::size_t aspect_offset = 0;
  const std::size_t aspect_matches = FindPattern(text_begin, text_size, kAspectPattern.data(),
                                                 kAspectPattern.size(), &aspect_offset);
  if (aspect_matches != 1) {
    return fail("aspect getter pattern matched " + std::to_string(aspect_matches) + " times, expected 1");
  }
  const std::uintptr_t aspect_pattern_rva = reinterpret_cast<const std::uint8_t*>(text_begin) - module_base + aspect_offset;
  const std::uintptr_t aspect_instruction_rva = aspect_pattern_rva + kAspectInstructionOffset;
  if (aspect_instruction_rva != kAspectExpectedInstructionRva) {
    char text[128];
    std::snprintf(text, sizeof(text), "aspect getter found at RVA 0x%zX, expected 0x%zX",
                  static_cast<std::size_t>(aspect_instruction_rva),
                  static_cast<std::size_t>(kAspectExpectedInstructionRva));
    return fail(text);
  }

  std::size_t ui_offset = 0;
  const std::size_t ui_matches = FindPattern(text_begin, text_size, kUiPattern.data(), kUiPattern.size(), &ui_offset);
  if (ui_matches != 1) {
    return fail("UI half-extent pattern matched " + std::to_string(ui_matches) + " times, expected 1");
  }
  const std::uintptr_t ui_pattern_rva = reinterpret_cast<const std::uint8_t*>(text_begin) - module_base + ui_offset;
  const std::uintptr_t ui_instruction_rva = ui_pattern_rva + kUiInstructionOffset;
  if (ui_instruction_rva != kUiExpectedInstructionRva) {
    char text[128];
    std::snprintf(text, sizeof(text), "UI half-extent load found at RVA 0x%zX, expected 0x%zX",
                  static_cast<std::size_t>(ui_instruction_rva), static_cast<std::size_t>(kUiExpectedInstructionRva));
    return fail(text);
  }

  PatchSite aspect_site;
  aspect_site.instruction_rva = aspect_instruction_rva;
  aspect_site.original_target_rva = kAspectExpectedTargetRva;
  aspect_site.instruction_size = kAspectInstructionSize;
  aspect_site.displacement_offset = kAspectDisplacementOffset;
  PatchSite ui_site = aspect_site;
  ui_site.instruction_rva = ui_instruction_rva;
  ui_site.original_target_rva = kUiExpectedTargetRva;
  ui_site.instruction_size = kUiInstructionSize;
  ui_site.displacement_offset = kUiDisplacementOffset;

  if (!VerifySite(module_base, aspect_site, &kAspectPattern[kAspectInstructionOffset], kAspectInstructionSize, error)) {
    return false;
  }
  if (!VerifySite(module_base, ui_site, &kUiPattern[kUiInstructionOffset], kUiInstructionSize, error)) {
    return false;
  }

  auto* data = static_cast<PatchData*>(AllocateNearModule(reinterpret_cast<HMODULE>(module_base), sizeof(PatchData)));
  if (data == nullptr) return fail("could not allocate the patch data near the game module");
  // Start with vanilla values so the game behaves normally until the first refresh.
  data->aspect_ratio = kVanillaAspect;
  data->ui_half_extent = kNativeUiHalfExtent;

  std::int32_t aspect_old_disp = 0;
  if (!ApplyRipPatch(module_base + aspect_instruction_rva, kAspectInstructionSize, kAspectDisplacementOffset,
                     &data->aspect_ratio, &aspect_old_disp, error)) {
    return false;
  }
  std::int32_t ui_old_disp = 0;
  if (!ApplyRipPatch(module_base + ui_instruction_rva, kUiInstructionSize, kUiDisplacementOffset,
                     &data->ui_half_extent, &ui_old_disp, error)) {
    // Roll the aspect patch back so we never leave a half-applied state.
    std::int32_t ignored = 0;
    std::string ignored_error;
    ApplyRipPatch(module_base + aspect_instruction_rva, kAspectInstructionSize, kAspectDisplacementOffset,
                  module_base + kAspectExpectedTargetRva, &ignored, &ignored_error);
    return false;
  }

  g_state.data.store(data, std::memory_order_release);
  g_state.aspect_site = aspect_instruction_rva;
  g_state.ui_site = ui_instruction_rva;
  g_state.aspect_original_disp = aspect_old_disp;
  g_state.ui_original_disp = ui_old_disp;
  g_state.aspect_patch = true;
  g_state.ui_patch = true;

  DE_LOGI("Ultrawide patches installed: aspect load RVA 0x%zX, UI half-extent load RVA 0x%zX, data at %p.",
          static_cast<std::size_t>(aspect_instruction_rva), static_cast<std::size_t>(ui_instruction_rva),
          static_cast<void*>(data));
  DE_LOGI("Redirected: aspect getter 0x%zX -> 0x%llX; UI half-extent 0x%zX -> 0x%llX.",
          static_cast<std::size_t>(kAspectExpectedTargetRva),
          static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(&data->aspect_ratio)),
          static_cast<std::size_t>(kUiExpectedTargetRva),
          static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(&data->ui_half_extent)));

  // HUD layout hook (vtable swap; no code bytes are changed). A failure only
  // leaves the HUD as the game lays it out without the hook.
  const std::uint8_t* layout_function =
      module_base + ui_instruction_rva - kHudLayoutLoadOffset;
  std::string hud_error;
  if (hud::Install(module_base, layout_function, image_size, text_begin, text_size, &hud_error)) {
    g_state.hud_hook = true;
  } else {
    DE_LOGW("HUD layout fix not installed: %s. With HudLayoutFix=1 the HUD is kept at its native half-extent 0.5.",
            hud_error.c_str());
  }

  g_state.installed = true;
  // Initial extent: desktop resolution. The real swapchain extent replaces it
  // as soon as the game creates its swapchain.
  g_state.width = static_cast<std::uint32_t>(GetSystemMetrics(SM_CXSCREEN));
  g_state.height = static_cast<std::uint32_t>(GetSystemMetrics(SM_CYSCREEN));
  RefreshValuesLocked("initial");
  return true;
}

void SetFeatures(bool aspect_fix, bool hud_layout_fix) {
  std::lock_guard<std::mutex> lock(g_state.mutex);
  if (g_state.aspect_fix_enabled == aspect_fix && g_state.hud_layout_fix_enabled == hud_layout_fix) return;
  g_state.aspect_fix_enabled = aspect_fix;
  g_state.hud_layout_fix_enabled = hud_layout_fix;
  if (g_state.installed) RefreshValuesLocked("configuration changed");
}

void SetExtent(std::uint32_t width, std::uint32_t height) {
  std::lock_guard<std::mutex> lock(g_state.mutex);
  if (!g_state.installed || width == 0u || height == 0u) return;
  if (g_state.width == width && g_state.height == height) return;
  g_state.width = width;
  g_state.height = height;
  RefreshValuesLocked("swapchain created");
}

float GetAspectRatio() {
  PatchData* const data = g_state.data.load(std::memory_order_acquire);
  return data != nullptr ? LoadFloat(&data->aspect_ratio) : kVanillaAspect;
}

float GetUiHalfExtent() {
  PatchData* const data = g_state.data.load(std::memory_order_acquire);
  return data != nullptr ? LoadFloat(&data->ui_half_extent) : kNativeUiHalfExtent;
}

Status GetStatus() {
  std::lock_guard<std::mutex> lock(g_state.mutex);
  Status status;
  status.installed = g_state.installed;
  status.aspect_patch = g_state.aspect_patch;
  status.ui_patch = g_state.ui_patch;
  status.hud_hook = g_state.hud_hook;
  status.detected_width = g_state.width;
  status.detected_height = g_state.height;
  if (g_state.width != 0u && g_state.height != 0u) {
    status.detected_aspect = static_cast<float>(g_state.width) / static_cast<float>(g_state.height);
  }
  {
    std::lock_guard<std::mutex> values_lock(g_values_mutex);
    status.active_aspect = g_active_aspect;
    status.ui_half_extent = g_active_ui;
  }
  status.aspect_fix_enabled = g_state.aspect_fix_enabled;
  status.hud_layout_fix_enabled = g_state.hud_layout_fix_enabled && g_state.hud_hook;
  return status;
}

}  // namespace de::ultrawide
