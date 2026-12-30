// Detroit: Become Human Enhanced - INI configuration.
#pragma once

#include <cstdint>
#include <string>

namespace de {

struct Config {
  // [Widescreen]
  bool aspect_fix = true;       // AspectRatioFix
  bool hud_layout_fix = true;   // HudLayoutFix

  // [FOV]
  bool fov_enabled = false;         // FOV.Enabled
  float fov_vertical_degrees = 0.0f; // FOV.VerticalDegrees (0 = use Scale and the game's own FOV)
  float fov_scale = 1.0f;           // FOV.Scale (1.0 = the game's own field of view)

  // [General]
  bool verbose_log = false;  // VerboseLog
};

struct FileStamp {
  std::uint64_t size = 0;
  std::uint64_t write_time = 0;
  bool valid = false;

  bool operator==(const FileStamp& other) const {
    return size == other.size && write_time == other.write_time && valid == other.valid;
  }
  bool operator!=(const FileStamp& other) const { return !(*this == other); }
};

// Loads the INI file. If it does not exist and create_if_missing is set, a
// commented default file is written first.
Config LoadConfig(const std::wstring& path, bool create_if_missing);
FileStamp GetFileStamp(const std::wstring& path);

}  // namespace de
