#include "mod.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <string>

#include "config.h"
#include "fov.h"
#include "hud_fix.h"
#include "log.h"
#include "ultrawide.h"
#include "util.h"
#include "version.h"
#include "winchester.h"

namespace de {
namespace {

constexpr std::uint32_t kSteamTimestamp = 0x64DD1BF3u;
constexpr std::uint32_t kSteamImageSize = 0x038C1000u;
constexpr const wchar_t* kConfigFileName = L"DetroitEnhanced.ini";
constexpr const wchar_t* kLogFileName = L"DetroitEnhanced.log";

struct GameModule {
  std::uint8_t* base = nullptr;
  std::size_t image_size = 0;
  std::uint32_t timestamp = 0;
  std::uint8_t* text = nullptr;
  std::size_t text_size = 0;
  bool parsed = false;
  bool supported = false;
};

GameModule g_module;
std::wstring g_directory;
std::wstring g_config_path;
std::wstring g_log_path;
Config g_config;
volatile LONG g_present_count = 0;  // incremented on every vkQueuePresentKHR
volatile LONG g_watcher_started = 0;
volatile LONG g_attach_count = 0;

ULONGLONG QpcFrequency() {
  LARGE_INTEGER frequency = {};
  QueryPerformanceFrequency(&frequency);
  return frequency.QuadPart > 0 ? static_cast<ULONGLONG>(frequency.QuadPart) : 1u;
}

bool ParseGameModule(HMODULE module, GameModule& out) {
  auto* base = reinterpret_cast<std::uint8_t*>(module);
  auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  out.base = base;
  if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
  auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
  out.image_size = nt->OptionalHeader.SizeOfImage;
  out.timestamp = nt->FileHeader.TimeDateStamp;
  const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
  for (std::uint16_t i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
    const char* name = reinterpret_cast<const char*>(section[i].Name);
    if (std::strncmp(name, ".text", 8) == 0 && (section[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0) {
      out.text = base + section[i].VirtualAddress;
      out.text_size = std::min<std::size_t>(section[i].Misc.VirtualSize,
                                            out.image_size - section[i].VirtualAddress);
      break;
    }
  }
  out.parsed = out.text != nullptr && out.text_size > 0;
  out.supported = out.parsed && out.timestamp == kSteamTimestamp && out.image_size == kSteamImageSize;
  return out.parsed;
}

std::wstring BaseNameUpper(const std::wstring& path) {
  const std::size_t slash = path.find_last_of(L"\\/");
  std::wstring name = slash == std::wstring::npos ? path : path.substr(slash + 1);
  std::transform(name.begin(), name.end(), name.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towupper(c)); });
  return name;
}

void ApplyConfig(const Config& config, bool first_time) {
  LogSetVerbose(config.verbose_log);
  ultrawide::SetFeatures(config.aspect_fix, config.hud_layout_fix);
  fov::SetConfig(config.fov_enabled, config.fov_vertical_degrees, config.fov_scale);

  // Whenever the HUD layout fix is off, or the HUD hook is unavailable, make
  // sure the widened half-extent never reaches the game without the hook.
  const ultrawide::Status status = ultrawide::GetStatus();
  if (status.installed && config.aspect_fix && config.hud_layout_fix && !status.hud_hook) {
    if (!first_time) DE_LOGW("HudLayoutFix=1 was requested, but the HUD layout hook is not available; HUD stays at 16:9.");
  }
  if (!first_time) {
    DE_LOGI("Configuration reloaded: AspectRatioFix=%d HudLayoutFix=%d FOV.Enabled=%d FOV.Scale=%.3f "
            "FOV.VerticalDegrees=%.2f VerboseLog=%d.",
            config.aspect_fix ? 1 : 0, config.hud_layout_fix ? 1 : 0, config.fov_enabled ? 1 : 0,
            config.fov_scale, config.fov_vertical_degrees, config.verbose_log ? 1 : 0);
  }
}

DWORD WINAPI WatcherThread(LPVOID) {
  const auto support=ultrawide::GetStatus();
  if (!support.installed) return 0;
  dbh_panel::Started(support.hud_hook);
  FileStamp last_stamp = GetFileStamp(g_config_path);
  ULONGLONG last_tick = GetTickCount64();
  ULONG last_presents = g_present_count;
  ULONGLONG last_log = last_tick;
  const ULONGLONG qpc_freq = QpcFrequency();
  ULONGLONG last_hud_ticks = hud::HookTicks();
  ULONGLONG last_probe_ticks = hud::ProbeTicks();
  ULONGLONG last_rect_ticks = hud::RectTicks();
  ULONGLONG last_read_ticks = hud::ReadTicks();
  ULONGLONG last_orig_ticks = hud::OriginalTicks();
  ULONGLONG last_log_ticks = hud::LogTicks();
  ULONG last_hud_calls = static_cast<ULONG>(hud::LayoutCalls());
  for (;;) {
    Sleep(500);
    dbh_panel::Poll(g_config.aspect_fix,g_config.hud_layout_fix,[](bool aspect,bool hudOn) {
      g_config.aspect_fix=aspect;
      g_config.hud_layout_fix=hudOn;
      ApplyConfig(g_config,false);
    });
    const ULONGLONG now = GetTickCount64();
    const ULONGLONG elapsed = now - last_tick;
    if (elapsed < 1000) continue;
    const ULONG presents = g_present_count;
    const double fps = static_cast<double>(presents - last_presents) * 1000.0 / static_cast<double>(elapsed);
    const ULONG hud_calls = static_cast<ULONG>(hud::LayoutCalls());
    const ULONGLONG hud_ticks = hud::HookTicks();
    const ULONGLONG probe_ticks = hud::ProbeTicks();
    const ULONGLONG rect_ticks = hud::RectTicks();
    const ULONGLONG read_ticks = hud::ReadTicks();
    const ULONGLONG orig_ticks = hud::OriginalTicks();
    const ULONGLONG log_ticks = hud::LogTicks();
    const auto to_ms = [qpc_freq](ULONGLONG ticks) {
      return static_cast<double>(ticks) * 1000.0 / static_cast<double>(qpc_freq != 0 ? qpc_freq : 1);
    };
    const double hud_us = to_ms(hud_ticks - last_hud_ticks) * 1000.0;
    const ULONG hud_calls_delta = hud_calls - last_hud_calls;
    const ULONGLONG log_interval = LogIsVerbose() ? 2000u : 10000u;
    if (now - last_log >= log_interval) {
      last_log = now;
      const auto status = ultrawide::GetStatus();
      DE_LOGI("Frame rate %.1f fps (%u presents in %llu ms); HUD layout hook: %u calls, total %.1f ms, "
              "probe %.1f ms (safe-read %.1f ms, movie-rect call %.1f ms), original %.1f ms, logging %.1f ms "
              "in this interval; extent %ux%u, aspect %.4f, half-extent %.4f, HUD hook %s.",
              fps, presents - last_presents, static_cast<unsigned long long>(elapsed), hud_calls_delta,
              to_ms(hud_ticks - last_hud_ticks), to_ms(probe_ticks - last_probe_ticks),
              to_ms(read_ticks - last_read_ticks), to_ms(rect_ticks - last_rect_ticks),
              to_ms(orig_ticks - last_orig_ticks), to_ms(log_ticks - last_log_ticks),
              status.detected_width, status.detected_height, status.active_aspect,
              status.ui_half_extent, status.hud_hook ? "installed" : "not installed");
    }
    last_tick = now;
    last_presents = presents;
    last_hud_ticks = hud_ticks;
    last_probe_ticks = probe_ticks;
    last_read_ticks = read_ticks;
    last_rect_ticks = rect_ticks;
    last_orig_ticks = orig_ticks;
    last_log_ticks = log_ticks;
    last_hud_calls = hud_calls;

    const FileStamp stamp = GetFileStamp(g_config_path);
    if (!stamp.valid || stamp == last_stamp) continue;
    last_stamp = stamp;
    const Config fresh = LoadConfig(g_config_path, false);
    g_config = fresh;
    ApplyConfig(g_config, false);
  }
  return 0;
}

}  // namespace

const std::wstring& ModDirectory() { return g_directory; }

void ModOnProcessAttach(HMODULE self) {
  if (InterlockedIncrement(&g_attach_count) > 1) return;
  g_directory = GetModuleDirectory(self);
  g_config_path = g_directory + L"\\" + kConfigFileName;
  g_log_path = g_directory + L"\\" + kLogFileName;

  const bool first_run_config = GetFileAttributesW(g_config_path.c_str()) == INVALID_FILE_ATTRIBUTES;
  g_config = LoadConfig(g_config_path, true);
  LogInit(g_log_path, g_config.verbose_log);

  DE_LOGI("%s %s (proxy built %s %s)", DE_PRODUCT_NAME, DE_VERSION_STRING, __DATE__, __TIME__);
  const HMODULE host = GetModuleHandleW(nullptr);
  const std::wstring host_path = GetModulePath(nullptr);
  DE_LOGI("Host process: %s (module base %p).", WideToUtf8(host_path).c_str(), static_cast<void*>(host));
  DE_LOGI("Proxy directory: %s; config: %s", WideToUtf8(g_directory).c_str(),
          first_run_config ? "default file created" : "existing file");

  const std::wstring host_name = BaseNameUpper(host_path);
  const bool is_game = host_name == L"DETROITBECOMEHUMAN.EXE";
  if (!is_game) {
    DE_LOGW("The host is not DetroitBecomeHuman.exe; the mod stays passive and only forwards Vulkan.");
    ApplyConfig(g_config, false);
    return;
  }
  if (!ParseGameModule(host, g_module)) {
    DE_LOGE("Could not parse the game's PE headers; the mod stays passive.");
    ApplyConfig(g_config, false);
    return;
  }
  DE_LOGI("Game module: base %p, SizeOfImage 0x%zX, PE timestamp 0x%08X, .text %p (0x%zX bytes).",
          static_cast<void*>(g_module.base), g_module.image_size, g_module.timestamp,
          static_cast<void*>(g_module.text), g_module.text_size);
  if (!g_module.supported) {
    DE_LOGE("Unsupported game build (expected Steam build 12158144: PE timestamp 0x%08X, SizeOfImage 0x%08X). "
            "No patches were applied; the proxy still forwards Vulkan.",
            kSteamTimestamp, kSteamImageSize);
    ApplyConfig(g_config, false);
    return;
  }
  DE_LOGI("Game build: Steam build 12158144 (supported).");

  // Apply the feature switches before installing so the first values honor the INI.
  ultrawide::SetFeatures(g_config.aspect_fix, g_config.hud_layout_fix);
  fov::SetConfig(g_config.fov_enabled, g_config.fov_vertical_degrees, g_config.fov_scale);

  std::string error;
  const bool installed = ultrawide::Install(g_module.base, g_module.image_size, g_module.text,
                                            g_module.text_size, &error);
  if (!installed) {
    DE_LOGE("Ultrawide installation failed: %s. The mod stays passive for widescreen features.", error.c_str());
    return;
  }
  fov::Install(g_module.base, g_module.image_size, g_module.text, g_module.text_size);

  const ultrawide::Status status = ultrawide::GetStatus();
  DE_LOGI("Active features: AspectRatioFix=%s, HudLayoutFix=%s, FOV.Enabled=%s.",
          status.installed && g_config.aspect_fix ? "on" : "off",
          status.installed && g_config.aspect_fix && g_config.hud_layout_fix && status.hud_hook ? "on" : "off",
          g_config.fov_enabled ? "on" : "off");
}

void ModOnProcessDetach() {
  if (InterlockedDecrement(&g_attach_count) > 0) return;
  hud::Restore();
  LogShutdown();
}

void ModOnFirstHookCall() {
  if (InterlockedCompareExchange(&g_watcher_started, 1, 0) == 0) {
    HANDLE thread = CreateThread(nullptr, 0, &WatcherThread, nullptr, 0, nullptr);
    if (thread != nullptr) CloseHandle(thread);
  }
}

void ModOnSwapchainCreated(std::uint32_t width, std::uint32_t height) {
  DE_LOGI("Swapchain created: %ux%u (aspect %.6f).", width, height,
          height != 0u ? static_cast<double>(width) / static_cast<double>(height) : 0.0);
  ultrawide::SetExtent(width, height);
  dbh_panel::Extent(width,height);
}

void ModOnSwapchainDestroyed() {
  DE_LOGI("Swapchain destroyed.");
}

void ModOnPresent() {
  // Only present-rate accounting; nothing is allocated or logged here.
  InterlockedIncrement(&g_present_count);
  if(g_module.supported)dbh_panel::Presented();
}

}  // namespace de
