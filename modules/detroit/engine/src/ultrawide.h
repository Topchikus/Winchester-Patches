// Detroit: Become Human Enhanced - ultrawide aspect fix (game side).
//
// Two RIP-relative float loads inside the game are redirected to two floats we
// own (in memory allocated within +-2 GB of the game module):
//   * the aspect-ratio getter (drives the 3D scene projection), and
//   * the Scaleform HUD half-extent used by the HUD layout function.
// The original game files on disk are never modified; the patches live in the
// process memory only and only after every byte was verified against the known
// Steam build (12158144).
#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

namespace de::ultrawide {

struct Status {
  bool installed = false;
  bool aspect_patch = false;
  bool ui_patch = false;
  bool hud_hook = false;
  std::uint32_t detected_width = 0;
  std::uint32_t detected_height = 0;
  float detected_aspect = 16.f / 9.f;
  float active_aspect = 16.f / 9.f;
  float ui_half_extent = 0.5f;
  bool aspect_fix_enabled = true;
  bool hud_layout_fix_enabled = true;
};

// Finds and verifies the two patch sites in the mapped .text section, allocates
// the float storage near the module and rewrites the two RIP displacements.
// Also installs the HUD layout hook (hud_fix) when the UI load is verified.
bool Install(std::uint8_t* module_base, std::size_t image_size, const std::uint8_t* text_begin,
             std::size_t text_size, std::string* error);

// Feature switches (from the INI). The patches stay in place; values simply
// return to the game's native 16:9 / half-extent 0.5 when a feature is off.
void SetFeatures(bool aspect_fix, bool hud_layout_fix);

// Called from the Vulkan proxy when the swapchain extent is known.
void SetExtent(std::uint32_t width, std::uint32_t height);

// Values the game reads through the patched instructions.
float GetAspectRatio();
float GetUiHalfExtent();

Status GetStatus();

}  // namespace de::ultrawide
