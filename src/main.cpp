// NewLeaf — entry point.
#include "core/Log.h"
#include "ui/App.h"

#include <SDL.h>

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  nl::App app;
  if (!app.init()) {
    NL_LOGE("NewLeaf failed to start.");
    return 1;
  }
  app.run();
  app.shutdown();
  return 0;
}
