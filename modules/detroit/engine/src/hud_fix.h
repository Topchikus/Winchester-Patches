// Detroit: Become Human Enhanced - Scaleform HUD layout fix for ultrawide.
//
// When the UI half-extent is widened from 0.5 to 0.5 * aspect / (16/9), the
// game's HUD layout function places edge-aligned HUD pieces outside the screen
// (a 3440x1440 screen shifts top/bottom pieces by ~250 px). This hook is
// installed into the HUD piece vtable slot (no game code bytes are changed):
// before calling the original layout function it nudges the piece's own
// offset fields by the difference between the widened layout and the vanilla
// 16:9 layout, then restores them. Inactive while the half-extent is 0.5.
#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace de::hud {

// Verifies the layout function bytes, its jump table and the HUD piece vtable,
// then swaps the vtable slot to our hook. `layout_function` is the start of the
// game's HUD layout function (ui half-extent load address - 0x2D4).
bool Install(std::uint8_t* module_base, const std::uint8_t* layout_function, std::size_t image_size,
             const std::uint8_t* text_begin, std::size_t text_size, std::string* error);
void Restore();

// Diagnostics (relaxed atomics, safe from any thread).
std::uint64_t LayoutCalls();
std::uint64_t LayoutWorkedOut();
std::uint64_t LayoutMoved();
// QueryPerformanceCounter ticks spent inside the layout hook (including the
// original layout call).
std::uint64_t HookTicks();
std::uint64_t RectTicks();
std::uint64_t ProbeTicks();
std::uint64_t ReadTicks();
std::uint64_t ReadCalls();
std::uint64_t OriginalTicks();
std::uint64_t LogTicks();
void LogSummary();

}  // namespace de::hud
