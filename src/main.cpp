// NewLeaf — entry point.
//
// A GUI-subsystem app has no console, so a startup failure must never be
// silent (v1.0.0 just exited and the user saw "nothing happens"): any
// failure is written to newleaf.log in the config folder AND shown in a
// visible error dialog with the reason.
#include "core/Log.h"
#include "platform/Platform.h"
#include "ui/App.h"

#include <SDL.h>

#include <exception>
#include <string>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace {

// Append the failure to <config>/newleaf.log (best effort) and return the
// log path for the dialog, or "" if even that failed.
std::string write_error_log(const std::string& message) {
  try {
    std::string dir = nl::platform::config_dir();
    if (dir.empty()) return {};
    std::string path = dir + "/newleaf.log";
    std::string existing;
    nl::platform::read_file(path, &existing);
    if (existing.size() > 256 * 1024) existing.clear();  // keep it bounded
    if (nl::platform::write_file(path, existing + "[NewLeaf][ERROR] " + message + "\n"))
      return path;
  } catch (...) {
  }
  return {};
}

void show_startup_error(const std::string& message) {
  NL_LOGE("%s", message.c_str());
  std::string log_path = write_error_log(message);
  std::string body = "NewLeaf could not start.\n\n" + message;
  if (!log_path.empty()) body += "\n\nDetails were saved to:\n" + log_path;
#if defined(_WIN32)
  // Direct Win32 dialog: works even when SDL itself failed to initialise.
  auto widen = [](const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(n > 0 ? size_t(n) : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
  };
  MessageBoxW(nullptr, widen(body).c_str(), L"NewLeaf", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
#else
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "NewLeaf", body.c_str(), nullptr);
#endif
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  try {
    nl::App app;
    if (!app.init()) {
      show_startup_error(app.last_error().empty() ? "NewLeaf failed to start."
                                                  : app.last_error());
      return 1;
    }
    app.run();
    app.shutdown();
    return 0;
  } catch (const std::exception& e) {
    show_startup_error(std::string("Unexpected error: ") + e.what());
    return 1;
  } catch (...) {
    show_startup_error("Unexpected unknown error.");
    return 1;
  }
}
