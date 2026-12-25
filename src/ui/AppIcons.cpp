#include "ui/AppIcons.h"

#include "core/Log.h"
#include "platform/Platform.h"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "../../third_party/stb/stb_image.h"

namespace nl {
namespace app_icons {
namespace {

uint16_t rd16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t rd32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
uint32_t rd32be(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

bool is_png(const uint8_t* d, size_t n) {
  static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
  return n >= 8 && std::memcmp(d, sig, 8) == 0;
}

// Decode one ICO image entry: PNG-compressed, or a BMP/DIB (BITMAPINFOHEADER
// + XOR mask + AND mask, height doubled).
std::shared_ptr<const IconImage> decode_ico_entry(const uint8_t* d, size_t n) {
  if (is_png(d, n)) return decode_png(d, n);
  if (n < 40) return nullptr;
  uint32_t header = rd32(d);
  if (header < 40 || header > n) return nullptr;
  int w = int32_t(rd32(d + 4));
  int h2 = int32_t(rd32(d + 8));
  int planes = rd16(d + 12);
  int bpp = rd16(d + 14);
  uint32_t compression = rd32(d + 16);
  if (w <= 0 || w > 512 || h2 <= 0 || h2 > 1024 || planes != 1 || compression != 0) return nullptr;
  int h = h2 / 2;
  if (h <= 0) return nullptr;
  size_t palette_entries = 0;
  if (bpp <= 8) {
    uint32_t used = rd32(d + 32);
    palette_entries = used ? used : (size_t(1) << bpp);
  }
  size_t bits_off = header + palette_entries * 4;
  if (bits_off >= n) return nullptr;
  auto img = std::make_shared<IconImage>();
  img->w = w;
  img->h = h;
  img->rgba.assign(size_t(w) * h * 4, 0);
  size_t row_bytes = ((size_t(w) * bpp + 31) / 32) * 4;
  bool any_alpha = false;
  for (int y = 0; y < h; ++y) {
    int src_y = h - 1 - y;  // DIB rows are bottom-up
    size_t row_off = bits_off + size_t(src_y) * row_bytes;
    if (row_off >= n) break;
    for (int x = 0; x < w; ++x) {
      uint8_t r = 0, g = 0, b = 0, a = 255;
      if (bpp == 32) {
        size_t o = row_off + size_t(x) * 4;
        if (o + 4 > n) continue;
        b = d[o]; g = d[o + 1]; r = d[o + 2]; a = d[o + 3];
        if (a) any_alpha = true;
      } else if (bpp == 24) {
        size_t o = row_off + size_t(x) * 3;
        if (o + 3 > n) continue;
        b = d[o]; g = d[o + 1]; r = d[o + 2];
      } else if (bpp == 8 || bpp == 4 || bpp == 1) {
        int idx = 0;
        if (bpp == 8) {
          size_t o = row_off + x;
          if (o >= n) continue;
          idx = d[o];
        } else if (bpp == 4) {
          size_t o = row_off + x / 2;
          if (o >= n) continue;
          idx = (x % 2 == 0) ? (d[o] >> 4) : (d[o] & 0xF);
        } else {
          size_t o = row_off + x / 8;
          if (o >= n) continue;
          idx = (d[o] >> (7 - (x % 8))) & 1;
        }
        size_t po = header + size_t(idx) * 4;
        if (po + 4 > n) continue;
        b = d[po]; g = d[po + 1]; r = d[po + 2];
      } else {
        return nullptr;
      }
      size_t o = (size_t(y) * w + x) * 4;
      img->rgba[o] = r; img->rgba[o + 1] = g; img->rgba[o + 2] = b; img->rgba[o + 3] = a;
    }
  }
  if (!any_alpha) {
    // AND mask follows the XOR mask: 1bpp, 1 = transparent.
    size_t and_off = bits_off + row_bytes * size_t(h);
    size_t and_row = ((size_t(w) + 31) / 32) * 4;
    for (int y = 0; y < h; ++y) {
      int src_y = h - 1 - y;
      size_t row_off = and_off + size_t(src_y) * and_row;
      if (row_off >= n) break;
      for (int x = 0; x < w; ++x) {
        size_t o = row_off + x / 8;
        if (o >= n) continue;
        if ((d[o] >> (7 - (x % 8))) & 1) img->rgba[(size_t(y) * w + x) * 4 + 3] = 0;
      }
    }
  }
  return img->valid() ? img : nullptr;
}

}  // namespace

std::shared_ptr<const IconImage> decode_png(const uint8_t* data, size_t size) {
  if (!data || size == 0 || size > 32 * 1024 * 1024) return nullptr;
  int w = 0, h = 0, comp = 0;
  uint8_t* px = stbi_load_from_memory(data, int(size), &w, &h, &comp, 4);
  if (!px || w <= 0 || h <= 0 || w > 2048 || h > 2048) {
    if (px) stbi_image_free(px);
    return nullptr;
  }
  auto img = std::make_shared<IconImage>();
  img->w = w;
  img->h = h;
  img->rgba.assign(px, px + size_t(w) * h * 4);
  stbi_image_free(px);
  return img;
}

std::shared_ptr<const IconImage> decode_ico(const uint8_t* d, size_t n) {
  if (!d || n < 6) return nullptr;
  if (rd16(d) != 0 || (rd16(d + 2) != 1 && rd16(d + 2) != 2)) return nullptr;
  int count = rd16(d + 4);
  if (count <= 0 || count > 256) return nullptr;
  // Pick the entry closest to 64px (crisp at 40 logical px, any DPI).
  int best = -1;
  int best_score = 1 << 30;
  for (int i = 0; i < count; ++i) {
    size_t e = 6 + size_t(i) * 16;
    if (e + 16 > n) break;
    int w = d[e] ? d[e] : 256;
    int score = std::abs(w - 64) + (w < 32 ? 200 : 0);
    uint32_t bytes = rd32(d + e + 8);
    uint32_t off = rd32(d + e + 12);
    if (off >= n || bytes == 0 || off + bytes > n + 0) {
      if (off >= n) continue;
    }
    if (score < best_score) { best_score = score; best = i; }
  }
  if (best < 0) return nullptr;
  size_t e = 6 + size_t(best) * 16;
  uint32_t bytes = rd32(d + e + 8);
  uint32_t off = rd32(d + e + 12);
  if (off >= n) return nullptr;
  size_t avail = std::min<size_t>(bytes, n - off);
  return decode_ico_entry(d + off, avail);
}

std::shared_ptr<const IconImage> decode_icns(const uint8_t* d, size_t n) {
  if (!d || n < 8 || std::memcmp(d, "icns", 4) != 0) return nullptr;
  // Prefer PNG payloads around 64-256px.
  static const char* kPref[] = {"ic07", "ic08", "ic13", "ic14", "ic09", "ic10", "icp6", "icp5", "icp4"};
  for (const char* want : kPref) {
    size_t pos = 8;
    while (pos + 8 <= n) {
      uint32_t len = rd32be(d + pos + 4);
      if (len < 8 || pos + len > n) break;
      if (std::memcmp(d + pos, want, 4) == 0 && is_png(d + pos + 8, len - 8))
        return decode_png(d + pos + 8, len - 8);
      pos += len;
    }
  }
  // Any PNG entry at all.
  size_t pos = 8;
  while (pos + 8 <= n) {
    uint32_t len = rd32be(d + pos + 4);
    if (len < 8 || pos + len > n) break;
    if (is_png(d + pos + 8, len - 8)) return decode_png(d + pos + 8, len - 8);
    pos += len;
  }
  return nullptr;
}

std::shared_ptr<const IconImage> decode_pe_icon(const uint8_t* d, size_t n) {
  // Minimal PE resource walk: RT_GROUP_ICON -> first group -> its RT_ICON
  // entries. Handles PE32 and PE32+.
  if (!d || n < 0x40 || d[0] != 'M' || d[1] != 'Z') return nullptr;
  uint32_t pe_off = rd32(d + 0x3C);
  if (pe_off + 24 > n || std::memcmp(d + pe_off, "PE\0\0", 4) != 0) return nullptr;
  int sections = rd16(d + pe_off + 6);
  int opt_size = rd16(d + pe_off + 20);
  size_t opt = pe_off + 24;
  if (opt + opt_size > n || opt_size < 96) return nullptr;
  bool pe32plus = rd16(d + opt) == 0x20B;
  size_t dirs = opt + (pe32plus ? 112 : 96);
  if (dirs + 3 * 8 > opt + opt_size) return nullptr;
  uint32_t rsrc_rva = rd32(d + dirs + 2 * 8);
  if (!rsrc_rva) return nullptr;
  size_t sec_off = opt + opt_size;
  auto rva_to_off = [&](uint32_t rva) -> size_t {
    for (int i = 0; i < sections; ++i) {
      size_t s = sec_off + size_t(i) * 40;
      if (s + 40 > n) break;
      uint32_t vsize = rd32(d + s + 8);
      uint32_t vaddr = rd32(d + s + 12);
      uint32_t raw_size = rd32(d + s + 16);
      uint32_t raw_ptr = rd32(d + s + 20);
      uint32_t span = std::max(vsize, raw_size);
      if (rva >= vaddr && rva < vaddr + span) {
        size_t off = raw_ptr + (rva - vaddr);
        return off < n ? off : size_t(-1);
      }
    }
    return size_t(-1);
  };
  size_t rsrc = rva_to_off(rsrc_rva);
  if (rsrc == size_t(-1)) return nullptr;

  struct Entry { uint32_t id; size_t dir_off; bool is_dir; };
  auto read_dir = [&](size_t dir, std::vector<Entry>* out) {
    if (dir + 16 > n) return;
    int named = rd16(d + dir + 12);
    int ids = rd16(d + dir + 14);
    for (int i = 0; i < named + ids && i < 512; ++i) {
      size_t e = dir + 16 + size_t(i) * 8;
      if (e + 8 > n) break;
      uint32_t name = rd32(d + e);
      uint32_t target = rd32(d + e + 4);
      out->push_back({name & 0x7FFFFFFF, rsrc + (target & 0x7FFFFFFF), (target & 0x80000000) != 0});
    }
  };
  auto data_entry = [&](size_t off, const uint8_t** ptr, size_t* len) -> bool {
    // off points at a language dir whose first entry is the data entry.
    std::vector<Entry> langs;
    read_dir(off, &langs);
    if (langs.empty()) return false;
    size_t de = langs[0].dir_off;
    if (de + 16 > n) return false;
    uint32_t rva = rd32(d + de);
    uint32_t size = rd32(d + de + 4);
    size_t fo = rva_to_off(rva);
    if (fo == size_t(-1) || size == 0) return false;
    *ptr = d + fo;
    *len = std::min<size_t>(size, n - fo);
    return true;
  };

  std::vector<Entry> types;
  read_dir(rsrc, &types);
  size_t group_dir = 0, icon_dir = 0;
  for (const auto& e : types) {
    if (e.id == 14) group_dir = e.dir_off;  // RT_GROUP_ICON
    if (e.id == 3) icon_dir = e.dir_off;    // RT_ICON
  }
  if (!group_dir || !icon_dir) return nullptr;
  std::vector<Entry> groups;
  read_dir(group_dir, &groups);
  if (groups.empty()) return nullptr;
  const uint8_t* grp = nullptr;
  size_t grp_len = 0;
  if (!data_entry(groups[0].dir_off, &grp, &grp_len) || grp_len < 6) return nullptr;
  int count = rd16(grp + 4);
  // Choose entry closest to 64px, remember its resource id (last u16).
  int best_id = -1, best_score = 1 << 30;
  for (int i = 0; i < count; ++i) {
    size_t e = 6 + size_t(i) * 14;
    if (e + 14 > grp_len) break;
    int w = grp[e] ? grp[e] : 256;
    int score = std::abs(w - 64) + (w < 32 ? 200 : 0);
    if (score < best_score) { best_score = score; best_id = rd16(grp + e + 12); }
  }
  if (best_id < 0) return nullptr;
  std::vector<Entry> icons;
  read_dir(icon_dir, &icons);
  for (const auto& e : icons) {
    if (int(e.id) != best_id) continue;
    const uint8_t* ptr = nullptr;
    size_t len = 0;
    if (data_entry(e.dir_off, &ptr, &len)) return decode_ico_entry(ptr, len);
  }
  return nullptr;
}

namespace {

// ---- cache + background loader -------------------------------------------
struct Cache {
  std::mutex mu;
  std::condition_variable cv;
  std::map<std::string, std::shared_ptr<const IconImage>> ready;
  std::set<std::string> queued;
  std::deque<std::pair<std::string, InstalledApp>> jobs;
  bool started = false;
};
Cache& cache() {
  // Leaked on purpose: the detached loader thread waits on this cache for
  // the life of the process; destroying it at exit hangs shutdown.
  static Cache* c = new Cache();
  return *c;
}

std::string lower(std::string s) {
  for (auto& ch : s) ch = char(std::tolower((unsigned char)ch));
  return s;
}
bool ends_with(const std::string& s, const char* suf) {
  size_t n = std::strlen(suf);
  return s.size() >= n && lower(s.substr(s.size() - n)) == suf;
}

std::shared_ptr<const IconImage> decode_file(const std::string& path) {
  std::string bytes;
  if (!platform::read_file(path, &bytes) || bytes.empty()) return nullptr;
  const uint8_t* d = reinterpret_cast<const uint8_t*>(bytes.data());
  size_t n = bytes.size();
  if (is_png(d, n)) return decode_png(d, n);
  if (n >= 4 && std::memcmp(d, "icns", 4) == 0) return decode_icns(d, n);
  if (ends_with(path, ".ico")) return decode_ico(d, n);
  if (ends_with(path, ".exe") || ends_with(path, ".dll")) return decode_pe_icon(d, n);
  if (auto img = decode_ico(d, n)) return img;
  return decode_pe_icon(d, n);
}

// Linux theme-icon lookup (hicolor + common dirs, PNG only).
std::string find_theme_icon(const std::string& name) {
  if (name.empty()) return {};
  if (name.find('/') != std::string::npos) return name;
  const char* home = getenv("HOME");
  std::vector<std::string> roots = {"/usr/share/icons/hicolor", "/usr/local/share/icons/hicolor",
                                    "/usr/share/pixmaps"};
  if (home) roots.insert(roots.begin(), std::string(home) + "/.local/share/icons/hicolor");
  const char* sizes[] = {"64x64", "128x128", "48x48", "256x256", "32x32", "512x512"};
  for (const auto& root : roots) {
    for (const char* size : sizes) {
      std::string p = root + "/" + size + "/apps/" + name + ".png";
      if (platform::file_exists(p)) return p;
    }
    std::string p = root + "/" + name + ".png";
    if (platform::file_exists(p)) return p;
  }
  return {};
}

std::string disk_cache_path(const std::string& app_id) {
  uint32_t h = 2166136261u;
  for (char ch : app_id) { h ^= uint8_t(ch); h *= 16777619u; }
  char buf[32];
  std::snprintf(buf, sizeof(buf), "/icons/%08x.rgba", h);
  return platform::data_dir() + buf;
}

std::shared_ptr<const IconImage> load_disk_cache(const std::string& app_id) {
  std::string bytes;
  if (!platform::read_file(disk_cache_path(app_id), &bytes) || bytes.size() < 8) return nullptr;
  const uint8_t* d = reinterpret_cast<const uint8_t*>(bytes.data());
  int w = int32_t(rd32(d)), h = int32_t(rd32(d + 4));
  if (w <= 0 || h <= 0 || w > 512 || h > 512) return nullptr;
  if (bytes.size() != 8 + size_t(w) * h * 4) return nullptr;
  auto img = std::make_shared<IconImage>();
  img->w = w; img->h = h;
  img->rgba.assign(d + 8, d + bytes.size());
  return img;
}

void store_disk_cache(const std::string& app_id, const IconImage& img) {
  std::string path = disk_cache_path(app_id);
  // data_dir()/icons may not exist yet; write_file creates only the file.
  platform::ensure_dir(path.substr(0, path.rfind('/')));
  std::string out;
  out.resize(8 + img.rgba.size());
  auto put32 = [&](size_t off, uint32_t v) {
    out[off] = char(v & 0xFF); out[off + 1] = char((v >> 8) & 0xFF);
    out[off + 2] = char((v >> 16) & 0xFF); out[off + 3] = char((v >> 24) & 0xFF);
  };
  put32(0, uint32_t(img.w));
  put32(4, uint32_t(img.h));
  std::memcpy(&out[8], img.rgba.data(), img.rgba.size());
  platform::write_file(path, out);  // best effort; memory cache still works
}

std::shared_ptr<const IconImage> load_icon(const InstalledApp& app) {
  if (auto cached = load_disk_cache(app.id)) return cached;
  std::vector<std::string> candidates;
  if (!app.icon_source.empty()) {
    std::string src = app.icon_source;
    // Windows DisplayIcon may be "C:\path\app.exe,0" or quoted.
    if (!src.empty() && src.front() == '"') {
      size_t end = src.find('"', 1);
      if (end != std::string::npos) src = src.substr(1, end - 1);
    } else {
      size_t comma = src.rfind(',');
      if (comma != std::string::npos && src.find_first_of("/\\") < comma) {
        std::string tail = src.substr(comma + 1);
        bool numeric = !tail.empty() &&
            tail.find_first_not_of("-0123456789") == std::string::npos;
        if (numeric) src = src.substr(0, comma);
      }
    }
    candidates.push_back(src);
    std::string themed = find_theme_icon(src);
    if (!themed.empty() && themed != src) candidates.push_back(themed);
  }
  if (!app.install_path.empty()) {
    candidates.push_back(app.install_path);
    // macOS bundle icon fallback.
    candidates.push_back(app.install_path + "/Contents/Resources/AppIcon.icns");
  }
  for (const auto& path : candidates) {
    if (auto img = decode_file(path)) {
      store_disk_cache(app.id, *img);
      return img;
    }
  }
  return nullptr;
}

void worker_main() {
  Cache& c = cache();
  while (true) {
    std::pair<std::string, InstalledApp> job;
    {
      std::unique_lock<std::mutex> lk(c.mu);
      c.cv.wait(lk, [&] { return !c.jobs.empty(); });
      job = std::move(c.jobs.front());
      c.jobs.pop_front();
    }
    std::shared_ptr<const IconImage> img;
    try {
      img = load_icon(job.second);
    } catch (...) {
      img = nullptr;
    }
    std::lock_guard<std::mutex> lk(c.mu);
    c.ready[job.first] = img;  // nullptr = known-missing, don't retry
    c.queued.erase(job.first);
  }
}

}  // namespace

std::shared_ptr<const IconImage> get_by_id(const std::string& app_id,
                                           const std::string& icon_source,
                                           const std::string& install_path) {
  Cache& c = cache();
  std::lock_guard<std::mutex> lk(c.mu);
  auto it = c.ready.find(app_id);
  if (it != c.ready.end()) return it->second;
  if (c.queued.insert(app_id).second) {
    InstalledApp app;
    app.id = app_id;
    app.icon_source = icon_source;
    app.install_path = install_path;
    c.jobs.push_back({app_id, app});
    if (!c.started) {
      c.started = true;
      std::thread(worker_main).detach();
    }
    c.cv.notify_one();
  }
  return nullptr;
}

std::shared_ptr<const IconImage> get(const InstalledApp& app) {
  if (app.is_demo) {
    Cache& c = cache();
    std::lock_guard<std::mutex> lk(c.mu);
    auto it = c.ready.find(app.id);
    return it == c.ready.end() ? nullptr : it->second;
  }
  return get_by_id(app.id, app.icon_source, app.install_path);
}

bool has_sample_icon(const std::string& app_id) {
  Cache& c = cache();
  std::lock_guard<std::mutex> lk(c.mu);
  return c.ready.count(app_id) > 0;
}

void set_sample_icon(const std::string& app_id, const std::string& name) {
  // Polished abstract sample icon: gradient rounded square + white glyph
  // shape, distinct per app. Demonstrates the real-icon path in screenshots.
  const int S = 96;
  auto img = std::make_shared<IconImage>();
  img->w = S;
  img->h = S;
  img->rgba.assign(size_t(S) * S * 4, 0);
  uint32_t seed = 2166136261u;
  for (char ch : name) { seed ^= uint8_t(ch); seed *= 16777619u; }
  static const uint8_t palette[][3] = {
      {0x2F, 0x9E, 0x6B}, {0x3B, 0x82, 0xC4}, {0x9B, 0x6B, 0xD6}, {0xD4, 0x8A, 0x3B},
      {0xD4, 0x5B, 0x7C}, {0x2F, 0xA4, 0xA0}, {0x5A, 0x7B, 0xD4}, {0x5F, 0xA5, 0x3B},
      {0xC2, 0x5B, 0x5B}, {0xE0, 0x6C, 0x2B},
  };
  const uint8_t* base = palette[seed % 10];
  int shape = int((seed >> 8) % 4);
  for (int y = 0; y < S; ++y) {
    for (int x = 0; x < S; ++x) {
      float u = float(x) / S, v = float(y) / S;
      // Rounded-square mask (radius 22%).
      float dx = std::max(std::fabs(u - 0.5f) - 0.28f, 0.0f);
      float dy = std::max(std::fabs(v - 0.5f) - 0.28f, 0.0f);
      float dist = std::sqrt(dx * dx + dy * dy);
      float cov = std::min(1.0f, std::max(0.0f, (0.22f - dist) * S));
      if (cov <= 0) continue;
      float grad = 0.82f + 0.36f * (1.0f - v);
      uint8_t r = uint8_t(std::min(255.0f, base[0] * grad));
      uint8_t g = uint8_t(std::min(255.0f, base[1] * grad));
      uint8_t b = uint8_t(std::min(255.0f, base[2] * grad));
      bool glyph = false;
      float cx = u - 0.5f, cy = v - 0.5f;
      float rr = std::sqrt(cx * cx + cy * cy);
      switch (shape) {
        case 0: glyph = rr < 0.20f; break;                                  // disc
        case 1: glyph = rr > 0.13f && rr < 0.24f; break;                    // ring
        case 2: glyph = std::fabs(cx) < 0.07f || std::fabs(cy) < 0.07f;     // plus
                glyph = glyph && rr < 0.27f; break;
        default: glyph = v > 0.34f && v < 0.66f && std::fabs(cx) < (0.66f - v) * 0.9f; break;  // play-ish
      }
      size_t o = (size_t(y) * S + x) * 4;
      img->rgba[o] = glyph ? 255 : r;
      img->rgba[o + 1] = glyph ? 255 : g;
      img->rgba[o + 2] = glyph ? 255 : b;
      img->rgba[o + 3] = uint8_t(cov * 255.0f);
    }
  }
  Cache& c = cache();
  std::lock_guard<std::mutex> lk(c.mu);
  c.ready[app_id] = img;
}

}  // namespace app_icons
}  // namespace nl
