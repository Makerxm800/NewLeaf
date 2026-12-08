// NewLeaf — tiny logging helper.
#pragma once

#include <cstdio>
#include <cstdarg>
#include <string>

namespace nl {

enum class LogLevel { Debug, Info, Warn, Error };

void log_message(LogLevel level, const char* fmt, ...);

#define NL_LOGD(...) ::nl::log_message(::nl::LogLevel::Debug, __VA_ARGS__)
#define NL_LOGI(...) ::nl::log_message(::nl::LogLevel::Info, __VA_ARGS__)
#define NL_LOGW(...) ::nl::log_message(::nl::LogLevel::Warn, __VA_ARGS__)
#define NL_LOGE(...) ::nl::log_message(::nl::LogLevel::Error, __VA_ARGS__)

} // namespace nl
