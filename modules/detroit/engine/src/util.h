// Detroit: Become Human Enhanced - Win32 / memory helpers.
#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace de {

std::wstring GetModulePath(HMODULE module);
std::wstring GetModuleDirectory(HMODULE module);
std::string WideToUtf8(const std::wstring& text);

// FNV-1a 64-bit.
std::uint64_t Fnv1a64(const void* data, std::size_t size);

// Reads game memory defensively: returns false if any page is unreadable.
bool SafeReadMemory(const void* address, void* buffer, std::size_t size);

// Writes already-committed executable memory (toggles protection, flushes the
// instruction cache and restores the old protection).
bool WriteCodeBytes(void* address, const void* bytes, std::size_t size);

// Allocates zeroed RW memory as close as possible to `module` (within +-2 GB),
// so RIP-relative displacements can reach it.
void* AllocateNearModule(HMODULE module, std::size_t size);

// Last Win32 error as text.
std::string Win32ErrorText(DWORD error);

}  // namespace de
