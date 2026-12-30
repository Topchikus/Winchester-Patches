// Detroit: Become Human Enhanced - gameplay field-of-view adjustment.
#pragma once

#include <cstddef>
#include <cstdint>

namespace de::fov {

// From the INI. Safe to call from any thread at any time.
void SetConfig(bool enabled, float vertical_degrees, float scale);

// Called once at process attach after the module was validated. Returns true
// when the FOV hooks are installed.
bool Install(std::uint8_t* module_base, std::size_t image_size, const std::uint8_t* text_begin,
             std::size_t text_size);

bool Available();

}  // namespace de::fov
