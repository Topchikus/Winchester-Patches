#include "util.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace de {

std::wstring GetModulePath(HMODULE module) {
  std::wstring buffer(MAX_PATH, L'\0');
  for (;;) {
    const DWORD length = GetModuleFileNameW(module, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0) return {};
    if (length < buffer.size() - 1) {
      buffer.resize(length);
      return buffer;
    }
    buffer.resize(buffer.size() * 2);
  }
}

std::wstring GetModuleDirectory(HMODULE module) {
  std::wstring path = GetModulePath(module);
  const std::size_t slash = path.find_last_of(L"\\/");
  return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
}

std::string WideToUtf8(const std::wstring& text) {
  if (text.empty()) return {};
  const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                                       nullptr, 0, nullptr, nullptr);
  if (size <= 0) return {};
  std::string out(static_cast<std::size_t>(size), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size,
                      nullptr, nullptr);
  return out;
}

std::uint64_t Fnv1a64(const void* data, std::size_t size) {
  const auto* bytes = static_cast<const std::uint8_t*>(data);
  std::uint64_t hash = 0xCBF29CE484222325ull;
  for (std::size_t i = 0; i < size; ++i) {
    hash ^= bytes[i];
    hash *= 0x100000001B3ull;
  }
  return hash;
}

bool SafeReadMemory(const void* address, void* buffer, std::size_t size) {
  if (address == nullptr || size == 0) return size == 0;
  const auto* cursor = static_cast<const std::uint8_t*>(address);
  auto* out = static_cast<std::uint8_t*>(buffer);
  std::size_t remaining = size;
  while (remaining > 0) {
    MEMORY_BASIC_INFORMATION info = {};
    if (VirtualQuery(cursor, &info, sizeof(info)) == 0) return false;
    if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) return false;
    const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                           PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if ((info.Protect & readable) == 0) return false;
    const std::size_t page_end = static_cast<std::size_t>(
        reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize);
    const std::size_t here = reinterpret_cast<std::uintptr_t>(cursor);
    if (page_end <= here) return false;
    const std::size_t chunk = std::min(remaining, page_end - here);
    std::memcpy(out, cursor, chunk);
    cursor += chunk;
    out += chunk;
    remaining -= chunk;
  }
  return true;
}

bool WriteCodeBytes(void* address, const void* bytes, std::size_t size) {
  if (address == nullptr || bytes == nullptr || size == 0) return false;
  DWORD old_protect = 0;
  if (VirtualProtect(address, size, PAGE_EXECUTE_READWRITE, &old_protect) == FALSE) return false;
  std::memcpy(address, bytes, size);
  FlushInstructionCache(GetCurrentProcess(), address, size);
  DWORD ignored = 0;
  const BOOL restored = VirtualProtect(address, size, old_protect, &ignored);
  return restored != FALSE;
}

void* AllocateNearModule(HMODULE module, std::size_t size) {
  const auto base = reinterpret_cast<std::uintptr_t>(module);
  if (base == 0 || size == 0) return nullptr;
  SYSTEM_INFO si = {};
  GetSystemInfo(&si);
  const std::uintptr_t granularity =
      si.dwAllocationGranularity != 0 ? static_cast<std::uintptr_t>(si.dwAllocationGranularity) : 0x10000u;
  const std::uintptr_t max_distance = 0x70000000u;  // comfortably inside the +-2 GB RIP range
  const std::uintptr_t low = base > max_distance ? (base - max_distance) : 0x10000u;
  const std::uintptr_t high = std::min<std::uintptr_t>(base + max_distance, 0x7FFFFFFE0000u);

  const auto try_allocate = [&](std::uintptr_t address) -> void* {
    void* memory = VirtualAlloc(reinterpret_cast<void*>(address), size, MEM_RESERVE | MEM_COMMIT,
                                PAGE_READWRITE);
    return memory;
  };

  // First sweep: free regions above the module, then below it, closest first.
  for (int pass = 0; pass < 2; ++pass) {
    std::uintptr_t cursor = pass == 0 ? (base + granularity) : low;
    const std::uintptr_t end = pass == 0 ? high : (base > granularity ? base - granularity : low);
    cursor = (cursor + granularity - 1u) & ~(granularity - 1u);
    while (cursor < end) {
      MEMORY_BASIC_INFORMATION info = {};
      if (VirtualQuery(reinterpret_cast<void*>(cursor), &info, sizeof(info)) == 0) break;
      const std::uintptr_t region_base = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
      const std::uintptr_t region_end = region_base + info.RegionSize;
      if (info.State == MEM_FREE && info.RegionSize >= size) {
        const std::uintptr_t candidate = (region_base + granularity - 1u) & ~(granularity - 1u);
        if (candidate >= low && candidate + size <= high) {
          if (void* memory = try_allocate(candidate); memory != nullptr) return memory;
        }
      }
      if (region_end <= cursor) break;
      cursor = (region_end + granularity - 1u) & ~(granularity - 1u);
    }
  }
  return nullptr;
}

std::string Win32ErrorText(DWORD error) {
  char* message = nullptr;
  const DWORD length = FormatMessageA(
      FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
      nullptr, error, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), reinterpret_cast<char*>(&message), 0,
      nullptr);
  std::string text = length != 0 && message != nullptr ? std::string(message, length) : std::string();
  if (message != nullptr) LocalFree(message);
  while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) text.pop_back();
  char code[32];
  std::snprintf(code, sizeof(code), " (error %lu)", static_cast<unsigned long>(error));
  return text + code;
}

}  // namespace de
