// Renders the NewLeaf app icon at high resolution using the exact same vector
// logo code the app draws with, then writes PNGs for packaging (icns/ico).
#include "gfx/Canvas.h"
#include "ui/Icons.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb/stb_image_write.h"

#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
  const char* out = argc > 1 ? argv[1] : "assets/icon-1024.png";
  int size = 1024;
  nl::Canvas c;
  c.resize(size, size);
  c.set_scale(1.0f);
  c.clear(nl::Color(0, 0, 0, 0));
  // Full-bleed rounded badge with the same leaf mark as the in-app logo.
  nl::Rect box(0, 0, float(size), float(size));
  nl::draw_logo(&c, box, nl::Color::rgb(0x22A45D), nl::Color(255, 255, 255));
  // Ensure the icon has rounded corners (Apple masks, but Windows/Store want it).
  stbi_write_png(out, size, size, 4, c.pixels(), size * 4);
  std::printf("wrote %s (%dx%d)\n", out, size, size);
  return 0;
}
