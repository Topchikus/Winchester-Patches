#include "log.h"

#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

namespace de {
namespace {

std::mutex g_log_mutex;
FILE* g_log_file = nullptr;
std::atomic<bool> g_verbose{false};

const char* LevelName(LogLevel level) {
  switch (level) {
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info: return "INFO";
    case LogLevel::Warn: return "WARN";
    case LogLevel::Error: return "ERROR";
  }
  return "INFO";
}

}  // namespace

void LogInit(const std::wstring& path, bool verbose) {
  std::lock_guard<std::mutex> lock(g_log_mutex);
  g_verbose.store(verbose, std::memory_order_relaxed);
  if (g_log_file != nullptr) {
    std::fclose(g_log_file);
    g_log_file = nullptr;
  }
  if (!path.empty()) {
    g_log_file = _wfsopen(path.c_str(), L"w", _SH_DENYNO);
  }
}

void LogShutdown() {
  std::lock_guard<std::mutex> lock(g_log_mutex);
  if (g_log_file != nullptr) {
    std::fflush(g_log_file);
    std::fclose(g_log_file);
    g_log_file = nullptr;
  }
}

void LogSetVerbose(bool verbose) { g_verbose.store(verbose, std::memory_order_relaxed); }
bool LogIsVerbose() { return g_verbose.load(std::memory_order_relaxed); }

void LogWrite(LogLevel level, const char* text) {
  if (level == LogLevel::Debug && !g_verbose.load(std::memory_order_relaxed)) return;
  SYSTEMTIME st = {};
  GetLocalTime(&st);
  char line[2048];
  int n = std::snprintf(line, sizeof(line), "[%02u:%02u:%02u.%03u] [%s] %s\n",
                        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                        LevelName(level), text != nullptr ? text : "");
  if (n < 0) return;
  std::lock_guard<std::mutex> lock(g_log_mutex);
  if (g_log_file != nullptr) {
    std::fwrite(line, 1, static_cast<size_t>(n) < sizeof(line) ? static_cast<size_t>(n) : sizeof(line) - 1,
                g_log_file);
    std::fflush(g_log_file);
  }
  OutputDebugStringA(line);
}

void LogPrintf(LogLevel level, const char* fmt, ...) {
  if (level == LogLevel::Debug && !g_verbose.load(std::memory_order_relaxed)) return;
  char buffer[1800];
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(buffer, sizeof(buffer), fmt, args);
  va_end(args);
  buffer[sizeof(buffer) - 1] = '\0';
  LogWrite(level, buffer);
}

}  // namespace de
