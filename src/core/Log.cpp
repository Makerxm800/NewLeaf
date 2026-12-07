#include "core/Log.h"

namespace nl {

void log_message(LogLevel level, const char* fmt, ...) {
  const char* tag = "INFO";
  switch (level) {
    case LogLevel::Debug: tag = "DEBUG"; break;
    case LogLevel::Info:  tag = "INFO";  break;
    case LogLevel::Warn:  tag = "WARN";  break;
    case LogLevel::Error: tag = "ERROR"; break;
  }
  std::fprintf(stderr, "[NewLeaf][%s] ", tag);
  va_list args;
  va_start(args, fmt);
  std::vfprintf(stderr, fmt, args);
  va_end(args);
  std::fputc('\n', stderr);
}

} // namespace nl
