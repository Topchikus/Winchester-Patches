// Detroit: Become Human Enhanced - small thread-safe logger.
#pragma once

#include <string>

namespace de {

enum class LogLevel : int { Debug = 0, Info = 1, Warn = 2, Error = 3 };

// Opens the log file (truncating an existing one) and writes a banner.
void LogInit(const std::wstring& path, bool verbose);
void LogShutdown();
void LogSetVerbose(bool verbose);
bool LogIsVerbose();

void LogWrite(LogLevel level, const char* text);
void LogPrintf(LogLevel level, const char* fmt, ...);

#define DE_LOGD(...) ::de::LogPrintf(::de::LogLevel::Debug, __VA_ARGS__)
#define DE_LOGI(...) ::de::LogPrintf(::de::LogLevel::Info, __VA_ARGS__)
#define DE_LOGW(...) ::de::LogPrintf(::de::LogLevel::Warn, __VA_ARGS__)
#define DE_LOGE(...) ::de::LogPrintf(::de::LogLevel::Error, __VA_ARGS__)

}  // namespace de
