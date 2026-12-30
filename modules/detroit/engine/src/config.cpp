#include "config.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>

#include "log.h"

namespace de {
namespace {

const char kDefaultConfig[] =
    "; Detroit: Become Human Enhanced - configuration\r\n"
    "; 1 = on, 0 = off. The file is re-read automatically about once a second.\r\n"
    "; Comments can be in any language; keep the keys and section names as they are.\r\n"
    "\r\n"
    "[Widescreen]\r\n"
    "; Lets the 3D scene use the full width on 21:9 / 32:9 displays (no stretching, no pillarbox).\r\n"
    "AspectRatioFix=1\r\n"
    "; Keeps HUD widgets on screen when the HUD is widened (edge-anchored layout).\r\n"
    "; 0 = HUD stays in the central 16:9 area.\r\n"
    "HudLayoutFix=1\r\n"
    "\r\n"
    "[FOV]\r\n"
    "; Gameplay field-of-view adjustment. 0 = off (the game's own FOV).\r\n"
    "Enabled=0\r\n"
    "; Field of view in degrees, vertical (top to bottom). 0 = use Scale instead.\r\n"
    "VerticalDegrees=0\r\n"
    "; Multiplier for the game's own FOV: 1.0 = unchanged, 1.1 = 10% wider, 0.9 = 10% narrower.\r\n"
    "Scale=1.0\r\n"
    "\r\n"
    "[General]\r\n"
    "; Writes extra diagnostics to DetroitEnhanced.log (HUD pieces, FOV samples, ...).\r\n"
    "VerboseLog=0\r\n";

void WriteDefaultConfig(const std::wstring& path) {
  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return;
  DWORD written = 0;
  WriteFile(file, kDefaultConfig, static_cast<DWORD>(sizeof(kDefaultConfig) - 1), &written, nullptr);
  CloseHandle(file);
}

int ReadInt(const std::wstring& path, const wchar_t* section, const wchar_t* key, int fallback) {
  return static_cast<int>(GetPrivateProfileIntW(section, key, fallback, path.c_str()));
}

float ReadFloat(const std::wstring& path, const wchar_t* section, const wchar_t* key, float fallback) {
  wchar_t buffer[64] = {};
  GetPrivateProfileStringW(section, key, L"", buffer, static_cast<DWORD>(std::size(buffer)), path.c_str());
  if (buffer[0] == L'\0') return fallback;
  wchar_t* end = nullptr;
  const float value = std::wcstof(buffer, &end);
  if (end == buffer || value != value) return fallback;
  return value;
}

}  // namespace

Config LoadConfig(const std::wstring& path, bool create_if_missing) {
  Config config;
  const DWORD attributes = GetFileAttributesW(path.c_str());
  if (attributes == INVALID_FILE_ATTRIBUTES) {
    if (create_if_missing) WriteDefaultConfig(path);
    return config;
  }

  config.aspect_fix = ReadInt(path, L"Widescreen", L"AspectRatioFix", 1) != 0;
  config.hud_layout_fix = ReadInt(path, L"Widescreen", L"HudLayoutFix", 1) != 0;

  config.fov_enabled = ReadInt(path, L"FOV", L"Enabled", 0) != 0;
  config.fov_vertical_degrees = ReadFloat(path, L"FOV", L"VerticalDegrees", 0.0f);
  config.fov_scale = ReadFloat(path, L"FOV", L"Scale", 1.0f);

  config.verbose_log = ReadInt(path, L"General", L"VerboseLog", 0) != 0;

  if (!(config.fov_scale >= 0.5f && config.fov_scale <= 2.0f)) config.fov_scale = 1.0f;
  if (config.fov_vertical_degrees != 0.0f &&
      !(config.fov_vertical_degrees >= 20.0f && config.fov_vertical_degrees <= 140.0f)) {
    config.fov_vertical_degrees = 0.0f;
  }
  return config;
}

FileStamp GetFileStamp(const std::wstring& path) {
  WIN32_FILE_ATTRIBUTE_DATA data = {};
  FileStamp stamp;
  if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) == FALSE) return stamp;
  stamp.size = (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
  stamp.write_time = (static_cast<std::uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) |
                     data.ftLastWriteTime.dwLowDateTime;
  stamp.valid = true;
  return stamp;
}

}  // namespace de
