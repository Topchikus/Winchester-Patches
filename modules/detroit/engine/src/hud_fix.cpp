#include "hud_fix.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <optional>
#include <vector>

#include "log.h"
#include "ultrawide.h"
#include "util.h"

namespace de::hud {
namespace {

// ---- Piece / context layout (Steam build 12158144, verified by BE_LAYOUT_HASH) ----
constexpr std::size_t kPieceAttachment = 0xC8u;    // non-null: piece attached to a 3D object
constexpr std::size_t kPieceScaleX = 0xD0u;
constexpr std::size_t kPieceScaleY = 0xD4u;
constexpr std::size_t kPieceOffsetX = 0xD8u;
constexpr std::size_t kPieceOffsetY = 0xDCu;
constexpr std::size_t kPieceVisibility = 0xE0u;
constexpr std::size_t kPieceFlags = 0xE8u;      // bit 3: layout is computed in this call
constexpr std::size_t kPieceKind = 0xECu;       // layout only when 3
constexpr std::size_t kPieceAlignment = 0xEDu;  // 0..8: rows top/middle/bottom, columns left/centre/right
constexpr std::size_t kPieceMovie = 0x1B0u;
constexpr std::size_t kPieceName = 0x1D8u;
constexpr std::size_t kPieceStageWidth = 0x228u;
constexpr std::size_t kPieceStageHeight = 0x22Cu;
constexpr std::size_t kContextSizeSelect = 0x1208u;
constexpr std::size_t kContextSizeFirst = 0x119Cu;   // width, height
constexpr std::size_t kContextSizeSecond = 0x11ACu;  // width, height
constexpr std::size_t kMovieFrameRectSlot = 0x98u / sizeof(void*);

// ---- Layout function verification (same bytes as the known builds) ----
constexpr std::size_t kLoadOffset = 0x2D4u;  // ui half-extent load is this far into the function
constexpr std::size_t kLayoutCodeEnd = 0x449u;
constexpr std::size_t kJumpTableDisplacement = 0x367u;
constexpr std::uint64_t kLayoutCodeHash = 0x577C1CDD5FB5CD90ull;
constexpr std::size_t kVtableIndex = 4u;

struct CodeRange {
  std::size_t offset;
  std::size_t size;
};
constexpr std::array<CodeRange, 10u> kLayoutCodeRanges = {{
    {0x000u, 0x21u}, {0x1FAu, 0x0Cu}, {0x24Fu, 0x06u}, {0x271u, 0x07u}, {0x27Au, 0x0Du},
    {0x289u, 0x0Du}, {0x2DDu, 0x80u}, {0x36Bu, 0x05u}, {0x370u, 0x93u}, {0x403u, 0x46u},
}};
constexpr std::array<std::size_t, 9u> kCaseOffsets = {0x370u, 0x37Fu, 0x38Au, 0x39Au, 0x3A5u,
                                                     0x3AFu, 0x3BEu, 0x3CEu, 0x3DDu};
constexpr std::array<std::uint8_t, 9u> kStageWidthGetter = {0xF3, 0x0F, 0x10, 0x81, 0x28,
                                                            0x02, 0x00, 0x00, 0xC3};
constexpr std::array<std::uint8_t, 9u> kStageHeightGetter = {0xF3, 0x0F, 0x10, 0x81, 0x2C,
                                                             0x02, 0x00, 0x00, 0xC3};

constexpr std::size_t kLogNames = 48u;    // distinct piece names logged per run
constexpr std::size_t kLogPieces = 192u;  // piece objects tracked for the fast path

using LayoutFn = void (*)(std::uint8_t* piece, std::uint8_t* context, float delta);
using MovieFrameRectFn = float* (*)(void* movie, float* rect);

enum class Skip : std::uint8_t { kMoved, kKind, kVisibility, kAlignment, kNoMovie, kNoSize, kAspect, kMath, kCount };
constexpr const char* kSkipNames[] = {"moved", "kind is not 3", "not visible", "alignment above 8",
                                      "no Scaleform movie", "no HUD size", "HUD aspect differs",
                                      "no valid result"};
static_assert(std::size(kSkipNames) == static_cast<std::size_t>(Skip::kCount));

struct Inputs {
  float scale_x = 0.f;
  float scale_y = 0.f;
  float stage_width = 0.f;
  float stage_height = 0.f;
  float rect_left = 0.f;
  float rect_right = 0.f;
  float rect_bottom = 0.f;
  std::uint8_t alignment = 0u;
};

struct Alignment {
  float x = 0.f;
  float y = 0.f;
};

struct Correction {
  float offset_x_delta = 0.f;
  float offset_y_delta = 0.f;
  float shift_x = 0.f;
  float shift_y = 0.f;
};

template <typename T>
T ReadField(const std::uint8_t* base, std::size_t offset) {
  T value;
  std::memcpy(&value, base + offset, sizeof(T));
  return value;
}

template <typename T>
void WriteField(std::uint8_t* base, std::size_t offset, T value) {
  std::memcpy(base + offset, &value, sizeof(T));
}

// The game's own alignment terms (all of the placement except the offset fields).
Alignment GameAlignment(const Inputs& in, float half_extent, float aspect) {
  const float column_extent = in.stage_width * half_extent;
  const float row_extent = in.stage_height * half_extent;
  const float row_screen = row_extent / aspect;
  const bool has_rect = !(in.rect_right - in.rect_left == 0.f);
  const float column_rect = (has_rect ? in.rect_right * half_extent : column_extent) * in.scale_x;
  const float row_rect = (has_rect ? in.rect_bottom * half_extent : row_extent) * in.scale_y;

  Alignment result;
  switch (in.alignment % 3u) {
    case 0u: result.x = column_rect - column_extent; break;
    case 2u: result.x = column_extent - column_rect; break;
    default: break;
  }
  switch (in.alignment / 3u) {
    case 0u: result.y = row_rect - row_screen; break;
    case 2u: result.y = row_screen - row_rect; break;
    default: break;
  }
  result.x += (1.f - in.scale_x) * column_extent;
  result.y += (1.f - in.scale_y) * row_extent;
  return result;
}

// How much to add to the piece's offset fields so the widened layout lands
// where the 16:9 game (half-extent 0.5, aspect 16:9) would put the piece.
std::optional<Correction> ComputeCorrection(const Inputs& in, float offset_y, float half_extent,
                                            float hud_aspect) {
  constexpr float kVanillaAspect = 16.f / 9.f;
  constexpr float kNativeHalfExtent = 0.5f;
  if (in.alignment > 8u || !(in.stage_width > 0.f) || !(in.stage_height > 0.f) || !(hud_aspect > 0.f) ||
      !(half_extent > 0.f)) {
    return std::nullopt;
  }
  const bool has_rect = !(in.rect_right - in.rect_left == 0.f);
  const float game_aspect = has_rect ? hud_aspect : 1.f;
  const float vanilla_aspect = has_rect ? kVanillaAspect : 1.f;
  const Alignment game = GameAlignment(in, half_extent, game_aspect);
  const Alignment vanilla = GameAlignment(in, kNativeHalfExtent, vanilla_aspect);

  const float shift_x = vanilla.x - game.x;
  const float shift_y = (vanilla.y - in.stage_height * offset_y / vanilla_aspect) -
                        (game.y - in.stage_height * offset_y / game_aspect);
  Correction result;
  result.offset_x_delta = shift_x / in.stage_width;
  result.offset_y_delta = -shift_y * game_aspect / in.stage_height;
  result.shift_x = shift_x;
  result.shift_y = shift_y;
  const auto finite = [](float v) { return v == v && v - v == 0.f; };
  if (!finite(result.offset_x_delta) || !finite(result.offset_y_delta)) return std::nullopt;
  return result;
}

struct HookState {
  void** slot = nullptr;
  void* original = nullptr;
};
HookState g_hook;
std::atomic<void*> g_original{nullptr};
std::atomic<std::uint64_t> g_calls{0};
std::atomic<std::uint64_t> g_worked_out{0};
std::atomic<std::uint64_t> g_moved{0};
std::atomic<std::uint64_t> g_hook_ticks{0};
std::atomic<std::uint64_t> g_rect_ticks{0};
std::atomic<std::uint64_t> g_probe_ticks{0};
std::atomic<std::uint64_t> g_read_ticks{0};
std::atomic<std::uint64_t> g_read_calls{0};
std::atomic<std::uint64_t> g_orig_ticks{0};
std::atomic<std::uint64_t> g_log_ticks{0};
std::array<std::atomic<std::uint64_t>, static_cast<std::size_t>(Skip::kCount)> g_results{};
std::atomic<std::uint32_t> g_logged{0};
std::mutex g_log_mutex;
std::vector<std::string> g_logged_names;
std::vector<const std::uint8_t*> g_logged_pieces;

struct Probe {
  Skip skip = Skip::kMoved;
  bool active = false;
  bool attached = false;
  bool second_size = false;
  std::uint8_t kind = 0;
  std::uint32_t flags = 0;
  std::uint32_t hud_width = 0;
  std::uint32_t hud_height = 0;
  float visibility = 0.f;
  float half_extent = 0.f;
  float hud_aspect = 0.f;
  float offset_x = 0.f;
  float offset_y = 0.f;
  std::array<float, 4> rect = {};
  Inputs inputs;
  Correction correction;
};

// Resolves the movie's frame-rect getter (vtable slot 0x98). Direct reads
// under SEH instead of SafeReadMemory/VirtualQuery: VirtualQuery costs about
// 0.7 ms per call inside the game process, which made the layout hook the
// dominant frame cost during gameplay (dozens of HUD pieces per frame).
bool ReadMovieFrameRectFn(void* movie, MovieFrameRectFn* out) {
  __try {
    void* vtable = *static_cast<void**>(movie);
    if (vtable == nullptr) return false;
    const auto fn = *reinterpret_cast<MovieFrameRectFn*>(
        static_cast<std::uint8_t*>(vtable) + kMovieFrameRectSlot * sizeof(void*));
    if (fn == nullptr) return false;
    *out = fn;
    return true;
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return false;
  }
}

std::string ReadPieceName(const std::uint8_t* piece) {
  const auto* name = ReadField<const char*>(piece, kPieceName);
  if (name == nullptr) return "?";
  char buffer[96] = {};
  // One bulk read (SafeReadMemory steps page by page) instead of a read per
  // byte; falls back to byte-wise reading when the string runs into an
  // unreadable page.
  if (!SafeReadMemory(name, buffer, sizeof(buffer) - 1)) {
    std::memset(buffer, 0, sizeof(buffer));
    for (std::size_t i = 0; i + 1 < sizeof(buffer); ++i) {
      if (!SafeReadMemory(name + i, &buffer[i], 1) || buffer[i] == '\0') break;
    }
  }
  buffer[sizeof(buffer) - 1] = '\0';
  const std::size_t length = std::strlen(buffer);
  std::string result;
  result.reserve(length);
  for (std::size_t i = 0; i < length; ++i) {
    const char c = buffer[i];
    result.push_back(c >= 0x20 && c < 0x7F ? c : '?');
  }
  return result.empty() ? "?" : result;
}

void LogPiece(const std::uint8_t* piece, const Probe& probe) {
  if (!LogIsVerbose()) return;
  if (g_logged.load(std::memory_order_relaxed) >= kLogNames) return;
  // Hot path: the same piece object is laid out again and again. A pointer
  // cache hit must stay cheap (a lock and a short scan, no string reads).
  {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (g_logged.load(std::memory_order_relaxed) >= kLogNames) return;
    for (const auto* logged : g_logged_pieces) {
      if (logged == piece) return;
    }
  }
  auto name = ReadPieceName(piece);
  {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (g_logged.load(std::memory_order_relaxed) >= kLogNames) return;
    for (const auto* logged : g_logged_pieces) {
      if (logged == piece) return;
    }
    if (g_logged_pieces.size() >= kLogPieces) return;
    const bool known_name =
        std::find(g_logged_names.begin(), g_logged_names.end(), name) != g_logged_names.end();
    g_logged_pieces.push_back(piece);
    if (known_name) return;
    if (g_logged_names.size() >= kLogNames) return;
    g_logged_names.push_back(name);
    g_logged.fetch_add(1u, std::memory_order_relaxed);
  }
  const char* result = probe.skip == Skip::kMoved
                           ? "moved"
                           : kSkipNames[static_cast<std::size_t>(probe.skip)];
  DE_LOGD("HUD piece \"%s\": kind %u, flags 0x%X, visible %.2f, attached %s, alignment %u, scale %.3f %.3f, "
          "offset %.4f %.4f, stage %.0fx%.0f, frame rect %.1f %.1f %.1f %.1f, HUD size %ux%u (pair %d), "
          "half-extent %.4f: %s (shift %.1f, %.1f)",
          name.c_str(), static_cast<unsigned>(probe.kind), probe.flags, probe.visibility,
          probe.attached ? "yes" : "no", static_cast<unsigned>(probe.inputs.alignment), probe.inputs.scale_x,
          probe.inputs.scale_y, probe.offset_x, probe.offset_y, probe.inputs.stage_width,
          probe.inputs.stage_height, probe.rect[0], probe.rect[1], probe.rect[2], probe.rect[3],
          probe.hud_width, probe.hud_height, probe.second_size ? 2 : 1, probe.half_extent, result,
          probe.correction.shift_x, probe.correction.shift_y);
}

// Fills `probe` when the game works out a layout for this piece while the HUD
// is widened. Returns false when the fix is inactive or this call lays out nothing.
bool ProbeLayout(std::uint8_t* piece, std::uint8_t* context, Probe& probe) {
  if (piece == nullptr || context == nullptr) return false;
  probe.half_extent = ultrawide::GetUiHalfExtent();
  constexpr float kNativeHalfExtent = 0.5f;
  if (!(probe.half_extent > kNativeHalfExtent + 1e-4f)) return false;
  probe.active = true;

  probe.flags = ReadField<std::uint32_t>(piece, kPieceFlags);
  if ((probe.flags & 0x8u) == 0u) return false;

  probe.attached = ReadField<const void*>(piece, kPieceAttachment) != nullptr;
  probe.kind = ReadField<std::uint8_t>(piece, kPieceKind);
  probe.visibility = ReadField<float>(piece, kPieceVisibility);
  probe.offset_x = ReadField<float>(piece, kPieceOffsetX);
  probe.offset_y = ReadField<float>(piece, kPieceOffsetY);
  probe.inputs.scale_x = ReadField<float>(piece, kPieceScaleX);
  probe.inputs.scale_y = ReadField<float>(piece, kPieceScaleY);
  probe.inputs.stage_width = ReadField<float>(piece, kPieceStageWidth);
  probe.inputs.stage_height = ReadField<float>(piece, kPieceStageHeight);
  probe.inputs.alignment = ReadField<std::uint8_t>(piece, kPieceAlignment);
  probe.second_size = ReadField<std::int32_t>(context, kContextSizeSelect) != 0;
  const std::size_t size_offset = probe.second_size ? kContextSizeSecond : kContextSizeFirst;
  probe.hud_width = ReadField<std::uint32_t>(context, size_offset);
  probe.hud_height = ReadField<std::uint32_t>(context, size_offset + sizeof(std::uint32_t));

  if (probe.kind != 3u) { probe.skip = Skip::kKind; return true; }
  if (!(probe.visibility > 0.f)) { probe.skip = Skip::kVisibility; return true; }
  if (probe.inputs.alignment > 8u) { probe.skip = Skip::kAlignment; return true; }
  void* const movie = ReadField<void*>(piece, kPieceMovie);
  if (movie == nullptr) { probe.skip = Skip::kNoMovie; return true; }
  if (probe.hud_width == 0u || probe.hud_height == 0u) { probe.skip = Skip::kNoSize; return true; }
  probe.hud_aspect = static_cast<float>(probe.hud_width) / static_cast<float>(probe.hud_height);
  const float expected_aspect = probe.half_extent * (16.f / 9.f) / kNativeHalfExtent;
  if (std::abs(probe.hud_aspect - expected_aspect) > 0.01f * expected_aspect) {
    probe.skip = Skip::kAspect;
    return true;
  }

  MovieFrameRectFn get_frame_rect = nullptr;
  LARGE_INTEGER r0 = {};
  LARGE_INTEGER r1 = {};
  QueryPerformanceCounter(&r0);
  const bool fn_ok = ReadMovieFrameRectFn(movie, &get_frame_rect);
  QueryPerformanceCounter(&r1);
  g_read_ticks.fetch_add(static_cast<std::uint64_t>(r1.QuadPart - r0.QuadPart),
                         std::memory_order_relaxed);
  g_read_calls.fetch_add(1u, std::memory_order_relaxed);
  if (!fn_ok) {
    probe.skip = Skip::kNoMovie;
    return true;
  }
  LARGE_INTEGER rect_begin = {};
  QueryPerformanceCounter(&rect_begin);
  get_frame_rect(movie, probe.rect.data());
  LARGE_INTEGER rect_end = {};
  QueryPerformanceCounter(&rect_end);
  g_rect_ticks.fetch_add(static_cast<std::uint64_t>(rect_end.QuadPart - rect_begin.QuadPart),
                         std::memory_order_relaxed);
  probe.inputs.rect_left = probe.rect[0];
  probe.inputs.rect_right = probe.rect[2];
  probe.inputs.rect_bottom = probe.rect[3];

  const auto correction = ComputeCorrection(probe.inputs, probe.offset_y, probe.half_extent, probe.hud_aspect);
  if (!correction.has_value()) { probe.skip = Skip::kMath; return true; }
  probe.correction = correction.value();
  return true;
}

void HookLayout(std::uint8_t* piece, std::uint8_t* context, float delta) {
  LARGE_INTEGER tick_begin = {};
  QueryPerformanceCounter(&tick_begin);
  const auto original = reinterpret_cast<LayoutFn>(g_original.load(std::memory_order_acquire));
  g_calls.fetch_add(1u, std::memory_order_relaxed);
  Probe probe;
  LARGE_INTEGER probe_begin = {};
  QueryPerformanceCounter(&probe_begin);
  const bool worked_out = ProbeLayout(piece, context, probe);
  LARGE_INTEGER probe_end = {};
  QueryPerformanceCounter(&probe_end);
  g_probe_ticks.fetch_add(static_cast<std::uint64_t>(probe_end.QuadPart - probe_begin.QuadPart),
                          std::memory_order_relaxed);
  const bool move = worked_out && probe.skip == Skip::kMoved;
  const float adjusted_x = probe.offset_x + probe.correction.offset_x_delta;
  const float adjusted_y = probe.offset_y + probe.correction.offset_y_delta;
  if (move) {
    WriteField(piece, kPieceOffsetX, adjusted_x);
    WriteField(piece, kPieceOffsetY, adjusted_y);
  }

  LARGE_INTEGER orig_begin = {};
  QueryPerformanceCounter(&orig_begin);
  original(piece, context, delta);
  LARGE_INTEGER orig_end = {};
  QueryPerformanceCounter(&orig_end);
  g_orig_ticks.fetch_add(static_cast<std::uint64_t>(orig_end.QuadPart - orig_begin.QuadPart),
                         std::memory_order_relaxed);

  if (worked_out) {
    if (move) {
      // Put the game's own offsets back, unless a script changed them in the meantime.
      if (std::bit_cast<std::uint32_t>(ReadField<float>(piece, kPieceOffsetX)) ==
          std::bit_cast<std::uint32_t>(adjusted_x)) {
        WriteField(piece, kPieceOffsetX, probe.offset_x);
      }
      if (std::bit_cast<std::uint32_t>(ReadField<float>(piece, kPieceOffsetY)) ==
          std::bit_cast<std::uint32_t>(adjusted_y)) {
        WriteField(piece, kPieceOffsetY, probe.offset_y);
      }
    }
    g_worked_out.fetch_add(1u, std::memory_order_relaxed);
    g_results[static_cast<std::size_t>(probe.skip)].fetch_add(1u, std::memory_order_relaxed);
    if (move) g_moved.fetch_add(1u, std::memory_order_relaxed);
    LARGE_INTEGER log_begin = {};
    QueryPerformanceCounter(&log_begin);
    LogPiece(piece, probe);
    LARGE_INTEGER log_end = {};
    QueryPerformanceCounter(&log_end);
    g_log_ticks.fetch_add(static_cast<std::uint64_t>(log_end.QuadPart - log_begin.QuadPart),
                          std::memory_order_relaxed);
  }
  LARGE_INTEGER tick_end = {};
  QueryPerformanceCounter(&tick_end);
  g_hook_ticks.fetch_add(static_cast<std::uint64_t>(tick_end.QuadPart - tick_begin.QuadPart),
                         std::memory_order_relaxed);
}

bool WriteVtableSlot(void** slot, void* expected, void* replacement) {
  DWORD old_protect = 0;
  if (VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old_protect) == FALSE) return false;
  const bool swapped = InterlockedCompareExchangePointer(slot, replacement, expected) == expected;
  DWORD restored = 0;
  VirtualProtect(slot, sizeof(void*), old_protect, &restored);
  return swapped;
}

bool MatchesText(const std::uint8_t* text_begin, std::size_t text_size, const void* code,
                 const std::uint8_t* bytes, std::size_t size) {
  const auto* p = static_cast<const std::uint8_t*>(code);
  if (p < text_begin || p + size > text_begin + text_size) return false;
  return std::memcmp(p, bytes, size) == 0;
}

std::uint64_t HashLayoutCode(const std::uint8_t* function) {
  std::uint64_t hash = 0xCBF29CE484222325ull;
  for (const auto& range : kLayoutCodeRanges) {
    for (std::size_t i = 0; i < range.size; ++i) {
      hash ^= function[range.offset + i];
      hash *= 0x100000001B3ull;
    }
  }
  return hash;
}

}  // namespace

bool Install(std::uint8_t* module_base, const std::uint8_t* layout_function, std::size_t image_size,
             const std::uint8_t* text_begin, std::size_t text_size, std::string* error) {
  const auto refuse = [&](const std::string& reason) {
    if (error != nullptr) *error = reason;
    return false;
  };
  if (g_hook.slot != nullptr) return true;
  const auto* function = layout_function;
  if (function < text_begin || function + kLayoutCodeEnd > text_begin + text_size) {
    return refuse("the layout function is outside the game's code");
  }
  const std::uint64_t hash = HashLayoutCode(function);
  if (hash != kLayoutCodeHash) {
    char text[96];
    std::snprintf(text, sizeof(text), "layout code differs from the known build (hash 0x%016llX)",
                  static_cast<unsigned long long>(hash));
    return refuse(text);
  }
  const std::size_t function_rva = static_cast<std::size_t>(function - module_base);
  const std::int32_t jump_table_rva = ReadField<std::int32_t>(function, kJumpTableDisplacement);
  if (jump_table_rva <= 0 ||
      static_cast<std::size_t>(jump_table_rva) + kCaseOffsets.size() * sizeof(std::uint32_t) > image_size) {
    return refuse("the alignment jump table is outside the image");
  }
  const auto* jump_table = module_base + jump_table_rva;
  for (std::size_t i = 0; i < kCaseOffsets.size(); ++i) {
    if (ReadField<std::uint32_t>(jump_table, i * sizeof(std::uint32_t)) != function_rva + kCaseOffsets[i]) {
      return refuse("the alignment cases differ from the known build");
    }
  }

  // Find the one vtable slot that holds the layout function in the read-only data sections.
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module_base);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE) return refuse("bad DOS header");
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(module_base + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE) return refuse("bad NT header");
  if (nt->OptionalHeader.SizeOfImage != image_size) return refuse("image size mismatch");
  const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
  void** slot = nullptr;
  std::size_t slot_count = 0;
  for (std::uint16_t i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
    const DWORD characteristics = section[i].Characteristics;
    if ((characteristics & IMAGE_SCN_MEM_READ) == 0u ||
        (characteristics & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE)) != 0u) {
      continue;
    }
    auto* begin = module_base + section[i].VirtualAddress;
    const std::size_t size = section[i].Misc.VirtualSize;
    for (std::size_t offset = 0; offset + sizeof(void*) <= size; offset += sizeof(void*)) {
      if (ReadField<const void*>(begin, offset) != function) continue;
      slot = reinterpret_cast<void**>(begin + offset);
      ++slot_count;
    }
  }
  if (slot_count != 1u) {
    char text[96];
    std::snprintf(text, sizeof(text), "the layout function is in %zu vtable slots, expected 1", slot_count);
    return refuse(text);
  }
  void** vtable = slot - kVtableIndex;
  if (!MatchesText(text_begin, text_size, vtable[1], kStageWidthGetter.data(), kStageWidthGetter.size()) ||
      !MatchesText(text_begin, text_size, vtable[2], kStageHeightGetter.data(), kStageHeightGetter.size())) {
    return refuse("the HUD piece class differs from the known build");
  }

  g_original.store(const_cast<std::uint8_t*>(function), std::memory_order_release);
  if (!WriteVtableSlot(slot, const_cast<std::uint8_t*>(function), reinterpret_cast<void*>(&HookLayout))) {
    g_original.store(nullptr, std::memory_order_release);
    return refuse("the vtable slot could not be written");
  }
  g_hook.slot = slot;
  g_hook.original = const_cast<std::uint8_t*>(function);

  char text[160];
  std::snprintf(text, sizeof(text),
                "HUD layout fix installed (layout function RVA 0x%zX, vtable slot RVA 0x%zX).",
                function_rva, static_cast<std::size_t>(reinterpret_cast<std::uint8_t*>(slot) - module_base));
  DE_LOGI("%s", text);
  return true;
}

void Restore() {
  if (g_hook.slot == nullptr) return;
  LogSummary();
  if (!WriteVtableSlot(g_hook.slot, reinterpret_cast<void*>(&HookLayout), g_hook.original)) {
    DE_LOGE("HUD layout fix could not be removed from the vtable.");
    return;
  }
  g_hook = {};
  g_original.store(nullptr, std::memory_order_release);
}

std::uint64_t LayoutCalls() { return g_calls.load(std::memory_order_relaxed); }
std::uint64_t LayoutWorkedOut() { return g_worked_out.load(std::memory_order_relaxed); }
std::uint64_t LayoutMoved() { return g_moved.load(std::memory_order_relaxed); }
std::uint64_t HookTicks() { return g_hook_ticks.load(std::memory_order_relaxed); }
std::uint64_t RectTicks() { return g_rect_ticks.load(std::memory_order_relaxed); }
std::uint64_t ProbeTicks() { return g_probe_ticks.load(std::memory_order_relaxed); }
std::uint64_t ReadTicks() { return g_read_ticks.load(std::memory_order_relaxed); }
std::uint64_t ReadCalls() { return g_read_calls.load(std::memory_order_relaxed); }
std::uint64_t OriginalTicks() { return g_orig_ticks.load(std::memory_order_relaxed); }
std::uint64_t LogTicks() { return g_log_ticks.load(std::memory_order_relaxed); }

void LogSummary() {
  char text[320];
  std::snprintf(text, sizeof(text),
                "HUD layout summary: %llu layout calls, %llu worked out while widened, %llu moved.",
                static_cast<unsigned long long>(LayoutCalls()),
                static_cast<unsigned long long>(LayoutWorkedOut()),
                static_cast<unsigned long long>(LayoutMoved()));
  DE_LOGI("%s", text);
}

}  // namespace de::hud
