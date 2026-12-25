// NewLeaf — real application icons.
//
// Resolves each installed app's own icon (Windows DisplayIcon / exe icon
// resource, macOS .icns, Linux theme icon), decodes it off the UI thread,
// caches it in memory and on disk, and hands the UI an RGBA bitmap. The
// letter tile is only a fallback while loading or when no icon exists.
#pragma once

#include "app/Model.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nl {

struct IconImage {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;  // row-major RGBA, w*h*4
  bool valid() const { return w > 0 && h > 0 && rgba.size() == size_t(w) * size_t(h) * 4; }
};

namespace app_icons {

// Decoders (exposed for tests). Input is the raw file/resource bytes.
std::shared_ptr<const IconImage> decode_ico(const uint8_t* data, size_t size);
std::shared_ptr<const IconImage> decode_icns(const uint8_t* data, size_t size);
std::shared_ptr<const IconImage> decode_png(const uint8_t* data, size_t size);
std::shared_ptr<const IconImage> decode_pe_icon(const uint8_t* data, size_t size);

// Cached icon for an app, or nullptr while it loads / when none exists.
// Never blocks: first call queues background work.
std::shared_ptr<const IconImage> get(const InstalledApp& app);
std::shared_ptr<const IconImage> get_by_id(const std::string& app_id,
                                           const std::string& icon_source,
                                           const std::string& install_path);

// Harness/demo: register a generated sample icon so screenshots show the
// real-icon rendering path without touching the host system.
void set_sample_icon(const std::string& app_id, const std::string& name);
bool has_sample_icon(const std::string& app_id);

}  // namespace app_icons
}  // namespace nl
