#include "app/Managers.h"

#include "platform/Platform.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace nl {
namespace {

std::string trim(const std::string& s) {
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return {};
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}
std::vector<std::string> lines_of(const std::string& s) {
  std::vector<std::string> out;
  std::istringstream in(s);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    out.push_back(line);
  }
  return out;
}
std::vector<std::string> split_ws(const std::string& s) {
  std::vector<std::string> out;
  std::istringstream in(s);
  std::string tok;
  while (in >> tok) out.push_back(tok);
  return out;
}
bool looks_like_version(const std::string& s) {
  if (s.empty() || !std::isdigit((unsigned char)s[0])) return false;
  return Version::parse(s).valid;
}

PackageManager make(const char* id, const char* name, const char* desc, const char* docs,
                    bool search = true, bool outdated = true) {
  PackageManager m;
  m.id = id;
  m.name = name;
  m.description = desc;
  m.docs_url = docs;
  m.supports_search = search;
  m.supports_outdated = outdated;
  return m;
}

}  // namespace

const char* manager_state_name(ManagerState s) {
  switch (s) {
    case ManagerState::Ready: return "Ready";
    case ManagerState::Disabled: return "Disabled";
    case ManagerState::NotFound: return "Not found";
    case ManagerState::Failed: return "Failed";
    case ManagerState::Checking: return "Checking";
  }
  return "?";
}

std::vector<PackageManager> manager_catalog() {
  std::vector<PackageManager> out;
#if defined(_WIN32)
  out.push_back(make("winget", "WinGet", "Windows Package Manager by Microsoft",
                     "https://learn.microsoft.com/windows/package-manager/"));
  out.push_back(make("msstore", "Microsoft Store", "Apps from the Microsoft Store (via WinGet)",
                     "https://apps.microsoft.com/"));
  out.push_back(make("installer", "Installer packages", "Direct official installers (Chrome, Edge, Firefox)",
                     "https://github.com/Makerxm800/NewLeaf"));
  out.push_back(make("scoop", "Scoop", "Command-line installer for Windows",
                     "https://scoop.sh/"));
  out.push_back(make("choco", "Chocolatey", "Package manager for Windows",
                     "https://chocolatey.org/"));
  out.push_back(make("npm", "npm", "Node.js global packages", "https://www.npmjs.com/"));
  out.push_back(make("bun", "Bun", "Bun global packages", "https://bun.sh/"));
  out.push_back(make("pip", "pip", "Python packages (pip)", "https://pypi.org/"));
  out.push_back(make("uv", "uv", "Python tools managed by uv", "https://docs.astral.sh/uv/"));
  out.push_back(make("cargo", "Cargo", "Rust binaries installed with Cargo",
                     "https://crates.io/"));
  out.push_back(make("vcpkg", "vcpkg", "C/C++ libraries from Microsoft vcpkg",
                     "https://vcpkg.io/"));
  out.push_back(make("dotnet", ".NET Tool", "Global .NET tools", "https://www.nuget.org/"));
  out.push_back(make("pwsh7", "PowerShell 7.x", "PowerShell modules (pwsh)",
                     "https://learn.microsoft.com/powershell/"));
  out.push_back(make("pwsh5", "PowerShell 5.x", "Windows PowerShell modules",
                     "https://learn.microsoft.com/powershell/"));
#elif defined(__APPLE__)
  out.push_back(make("brew", "Homebrew", "The missing package manager for macOS",
                     "https://brew.sh/"));
  out.push_back(make("mas", "Mac App Store", "Apps from the Mac App Store (via mas)",
                     "https://apps.apple.com/"));
  out.push_back(make("installer", "Installer packages", "Direct official installers (Chrome, Edge, Firefox)",
                     "https://github.com/Makerxm800/NewLeaf"));
  out.push_back(make("npm", "npm", "Node.js global packages", "https://www.npmjs.com/"));
  out.push_back(make("bun", "Bun", "Bun global packages", "https://bun.sh/"));
  out.push_back(make("pip", "pip", "Python packages (pip)", "https://pypi.org/"));
  out.push_back(make("uv", "uv", "Python tools managed by uv", "https://docs.astral.sh/uv/"));
  out.push_back(make("cargo", "Cargo", "Rust binaries installed with Cargo",
                     "https://crates.io/"));
  out.push_back(make("dotnet", ".NET Tool", "Global .NET tools", "https://www.nuget.org/"));
#else
  out.push_back(make("apt", "APT", "Debian/Ubuntu packages", "https://wiki.debian.org/Apt"));
  out.push_back(make("dnf", "DNF", "Fedora/RHEL packages", "https://docs.fedoraproject.org/"));
  out.push_back(make("pacman", "pacman", "Arch Linux packages", "https://archlinux.org/pacman/"));
  out.push_back(make("flatpak", "Flatpak", "Flatpak apps", "https://flatpak.org/"));
  out.push_back(make("snap", "Snap", "Snap packages", "https://snapcraft.io/"));
  out.push_back(make("brew", "Homebrew", "Homebrew on Linux", "https://brew.sh/"));
  out.push_back(make("installer", "Installer packages", "Direct official installers (Chrome, Edge, Firefox)",
                     "https://github.com/Makerxm800/NewLeaf"));
  out.push_back(make("npm", "npm", "Node.js global packages", "https://www.npmjs.com/"));
  out.push_back(make("bun", "Bun", "Bun global packages", "https://bun.sh/"));
  out.push_back(make("pip", "pip", "Python packages (pip)", "https://pypi.org/"));
  out.push_back(make("uv", "uv", "Python tools managed by uv", "https://docs.astral.sh/uv/"));
  out.push_back(make("cargo", "Cargo", "Rust binaries installed with Cargo",
                     "https://crates.io/"));
  out.push_back(make("dotnet", ".NET Tool", "Global .NET tools", "https://www.nuget.org/"));
#endif
  return out;
}

namespace {
std::string exe_name_for(const std::string& id) {
  if (id == "msstore" || id == "installer") return {};  // virtual sources
  if (id == "choco") return "choco";
  if (id == "dotnet") return "dotnet";
  if (id == "pwsh7") return "pwsh";
  if (id == "pwsh5") return "powershell";
  if (id == "pip") return "pip3";
  return id;
}
std::vector<std::string> version_args(const std::string& id, const std::string& exe) {
  if (id == "vcpkg") return {exe, "version"};
  if (id == "apt") return {exe, "--version"};
  return {exe, "--version"};
}
}  // namespace

void probe_manager(PackageManager* m) {
  m->last_check = std::time(nullptr);
  if (!m->enabled) {
    m->state = ManagerState::Disabled;
    return;
  }
  if (m->id == "installer") {
    m->state = ManagerState::Ready;
    m->version = "built-in";
    m->path = "NewLeaf";
    return;
  }
  if (m->id == "msstore") {
    std::string winget = platform::find_executable("winget");
    if (winget.empty()) {
      m->state = ManagerState::NotFound;
      m->error = "Needs WinGet";
      return;
    }
    m->path = winget;
    m->state = ManagerState::Ready;
    m->version = "via WinGet";
    return;
  }
  std::string exe = platform::find_executable(exe_name_for(m->id));
  if (exe.empty() && m->id == "pip") exe = platform::find_executable("pip");
  if (exe.empty()) {
    m->state = ManagerState::NotFound;
    m->error.clear();
    m->version.clear();
    m->path.clear();
    return;
  }
  m->path = exe;
  std::string out;
  int code = platform::run_command(version_args(m->id, exe), 8000, &out);
  if (code != 0) {
    m->state = ManagerState::Failed;
    m->error = trim(out).substr(0, 160);
    if (m->error.empty()) m->error = "Version probe failed";
    return;
  }
  // First version-looking token in the output.
  for (const auto& tok : split_ws(out)) {
    std::string t = trim(tok);
    if (!t.empty() && (t[0] == 'v' || t[0] == 'V')) t = t.substr(1);
    if (looks_like_version(t)) {
      m->version = t;
      break;
    }
  }
  if (m->version.empty()) m->version = trim(lines_of(out).empty() ? "" : lines_of(out)[0]).substr(0, 40);
  m->state = ManagerState::Ready;
  m->error.clear();
}

bool valid_package_id(const std::string& id) {
  if (id.empty() || id.size() > 200) return false;
  if (id[0] == '-' || id[0] == '.') return false;
  for (char ch : id) {
    bool ok = std::isalnum((unsigned char)ch) || ch == '.' || ch == '-' || ch == '_' ||
              ch == '+' || ch == '@' || ch == '/' || ch == ':';
    if (!ok) return false;
  }
  return id.find("..") == std::string::npos;
}

// ---------------------------------------------------------------------------
// Parsers
// ---------------------------------------------------------------------------
namespace {
// WinGet tables are column-aligned; split on 2+ spaces.
std::vector<std::string> split_columns(const std::string& line) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && line[i] == ' ') ++i;
    if (i >= line.size()) break;
    size_t j = i;
    int spaces = 0;
    while (j < line.size()) {
      if (line[j] == ' ') {
        ++spaces;
        if (spaces >= 2) break;
      } else spaces = 0;
      ++j;
    }
    out.push_back(trim(line.substr(i, j - i)));
    i = j;
  }
  return out;
}
std::vector<ManagerPackage> parse_winget_table(const std::string& out, bool upgrade) {
  std::vector<ManagerPackage> pkgs;
  bool in_table = false;
  for (const auto& line : lines_of(out)) {
    if (line.find("---") != std::string::npos) { in_table = true; continue; }
    if (!in_table) continue;
    if (trim(line).empty()) continue;
    auto cols = split_columns(line);
    if (cols.size() < 3) continue;
    ManagerPackage p;
    p.manager_id = "winget";
    p.name = cols[0];
    p.id = cols[1];
    if (upgrade) {
      if (cols.size() < 4) continue;
      p.installed_version = cols[2];
      p.latest_version = cols[3];
    } else {
      p.latest_version = cols[2];
    }
    if (!valid_package_id(p.id)) continue;
    pkgs.push_back(p);
  }
  return pkgs;
}
std::string json_string_value(const std::string& json, const std::string& key, size_t from) {
  std::string needle = "\"" + key + "\"";
  size_t p = json.find(needle, from);
  if (p == std::string::npos) return {};
  p = json.find(':', p + needle.size());
  if (p == std::string::npos) return {};
  ++p;
  while (p < json.size() && std::isspace((unsigned char)json[p])) ++p;
  if (p >= json.size() || json[p] != '"') return {};
  size_t begin = ++p;
  while (p < json.size() && json[p] != '"') {
    if (json[p] == '\\' && p + 1 < json.size()) ++p;
    ++p;
  }
  return json.substr(begin, p - begin);
}
}  // namespace

std::vector<ManagerPackage> parse_winget_upgrade(const std::string& out) {
  return parse_winget_table(out, true);
}
std::vector<ManagerPackage> parse_winget_search(const std::string& out) {
  return parse_winget_table(out, false);
}

std::vector<ManagerPackage> parse_scoop_status(const std::string& out) {
  std::vector<ManagerPackage> pkgs;
  for (const auto& line : lines_of(out)) {
    // "name: 1.0 -> 2.0" or table rows "name  1.0  2.0"
    std::string s = trim(line);
    size_t arrow = s.find("->");
    if (arrow != std::string::npos) {
      auto left = split_ws(s.substr(0, arrow));
      auto right = split_ws(s.substr(arrow + 2));
      if (left.size() >= 2 && !right.empty()) {
        ManagerPackage p;
        p.manager_id = "scoop";
        p.name = p.id = trim(left[0]);
        if (!p.id.empty() && p.id.back() == ':') p.id.pop_back(), p.name = p.id;
        p.installed_version = left.back();
        p.latest_version = right[0];
        if (valid_package_id(p.id)) pkgs.push_back(p);
      }
      continue;
    }
    auto cols = split_columns(line);
    if (cols.size() >= 3 && looks_like_version(cols[1]) && looks_like_version(cols[2]) &&
        cols[0] != "Name") {
      ManagerPackage p;
      p.manager_id = "scoop";
      p.name = p.id = cols[0];
      p.installed_version = cols[1];
      p.latest_version = cols[2];
      if (valid_package_id(p.id)) pkgs.push_back(p);
    }
  }
  return pkgs;
}

std::vector<ManagerPackage> parse_choco_outdated(const std::string& out) {
  std::vector<ManagerPackage> pkgs;
  for (const auto& line : lines_of(out)) {
    // name|installed|latest|pinned
    std::vector<std::string> parts;
    size_t start = 0;
    while (true) {
      size_t bar = line.find('|', start);
      parts.push_back(trim(line.substr(start, bar == std::string::npos ? bar : bar - start)));
      if (bar == std::string::npos) break;
      start = bar + 1;
    }
    if (parts.size() >= 3 && looks_like_version(parts[1]) && looks_like_version(parts[2])) {
      ManagerPackage p;
      p.manager_id = "choco";
      p.name = p.id = parts[0];
      p.installed_version = parts[1];
      p.latest_version = parts[2];
      if (valid_package_id(p.id)) pkgs.push_back(p);
    }
  }
  return pkgs;
}

std::vector<ManagerPackage> parse_npm_outdated(const std::string& json) {
  // {"pkg":{"current":"1.0","wanted":"1.1","latest":"2.0"}, ...}
  std::vector<ManagerPackage> pkgs;
  size_t pos = 0;
  while (true) {
    size_t brace = json.find('{', pos);
    if (brace == std::string::npos) break;
    // package key is the string before this brace at depth 1; simpler: scan
    // for "current" then walk back to the owning key.
    size_t cur = json.find("\"current\"", pos);
    if (cur == std::string::npos) break;
    size_t obj_start = json.rfind('{', cur);
    size_t key_end = obj_start == std::string::npos ? 0 : json.rfind('"', obj_start - 1);
    size_t key_begin = key_end == 0 ? 0 : json.rfind('"', key_end - 1);
    std::string name;
    if (key_begin != std::string::npos && key_end > key_begin)
      name = json.substr(key_begin + 1, key_end - key_begin - 1);
    ManagerPackage p;
    p.manager_id = "npm";
    p.name = p.id = name;
    p.installed_version = json_string_value(json, "current", cur - 9);
    p.latest_version = json_string_value(json, "latest", cur);
    if (p.latest_version.empty()) p.latest_version = json_string_value(json, "wanted", cur);
    if (!name.empty() && valid_package_id(name)) pkgs.push_back(p);
    pos = cur + 9;
  }
  return pkgs;
}

std::vector<ManagerPackage> parse_pip_outdated(const std::string& json) {
  // [{"name":"x","version":"1.0","latest_version":"2.0"}, ...]
  std::vector<ManagerPackage> pkgs;
  size_t pos = 0;
  while (true) {
    size_t name_pos = json.find("\"name\"", pos);
    if (name_pos == std::string::npos) break;
    ManagerPackage p;
    p.manager_id = "pip";
    p.name = p.id = json_string_value(json, "name", name_pos);
    p.installed_version = json_string_value(json, "version", name_pos);
    p.latest_version = json_string_value(json, "latest_version", name_pos);
    if (!p.name.empty() && valid_package_id(p.id)) pkgs.push_back(p);
    pos = name_pos + 6;
  }
  return pkgs;
}

std::vector<ManagerPackage> parse_brew_outdated(const std::string& out) {
  std::vector<ManagerPackage> pkgs;
  for (const auto& line : lines_of(out)) {
    // "name (1.0) < 2.0" or "name 1.0 < 2.0"
    auto toks = split_ws(line);
    if (toks.size() >= 4) {
      ManagerPackage p;
      p.manager_id = "brew";
      p.name = p.id = toks[0];
      std::string inst = toks[1];
      if (!inst.empty() && inst.front() == '(') inst = inst.substr(1);
      if (!inst.empty() && inst.back() == ')') inst.pop_back();
      p.installed_version = inst;
      p.latest_version = toks.back();
      if (valid_package_id(p.id) && looks_like_version(p.latest_version)) pkgs.push_back(p);
    }
  }
  return pkgs;
}

std::vector<ManagerPackage> parse_flatpak_updates(const std::string& out) {
  std::vector<ManagerPackage> pkgs;
  for (const auto& line : lines_of(out)) {
    auto cols = split_ws(line);
    if (cols.size() < 2) continue;
    // columns: Name Application ID Version Branch ... (tab separated in real use)
    std::vector<std::string> tabs;
    size_t start = 0;
    while (true) {
      size_t tab = line.find('\t', start);
      tabs.push_back(trim(line.substr(start, tab == std::string::npos ? tab : tab - start)));
      if (tab == std::string::npos) break;
      start = tab + 1;
    }
    ManagerPackage p;
    p.manager_id = "flatpak";
    if (tabs.size() >= 3) {
      p.name = tabs[0];
      p.id = tabs[1];
      p.latest_version = tabs[2];
    } else {
      p.name = p.id = cols[0];
      p.latest_version = cols[1];
    }
    if (valid_package_id(p.id)) pkgs.push_back(p);
  }
  return pkgs;
}

std::vector<ManagerPackage> parse_dotnet_tools(const std::string& out) {
  std::vector<ManagerPackage> pkgs;
  for (const auto& line : lines_of(out)) {
    auto cols = split_ws(line);
    if (cols.size() >= 2 && looks_like_version(cols[1]) && cols[0] != "Package") {
      ManagerPackage p;
      p.manager_id = "dotnet";
      p.name = p.id = cols[0];
      p.installed_version = cols[1];
      if (valid_package_id(p.id)) pkgs.push_back(p);
    }
  }
  return pkgs;
}

std::vector<ManagerPackage> parse_cargo_list(const std::string& out) {
  std::vector<ManagerPackage> pkgs;
  for (const auto& line : lines_of(out)) {
    // "name v1.2.3:"
    auto toks = split_ws(line);
    if (toks.size() >= 2 && toks[1].size() > 1 && toks[1][0] == 'v') {
      ManagerPackage p;
      p.manager_id = "cargo";
      p.name = p.id = toks[0];
      std::string v = toks[1].substr(1);
      if (!v.empty() && v.back() == ':') v.pop_back();
      p.installed_version = v;
      if (valid_package_id(p.id)) pkgs.push_back(p);
    }
  }
  return pkgs;
}

std::vector<ManagerPackage> parse_generic_search(const std::string& out,
                                                 const std::string& manager_id) {
  std::vector<ManagerPackage> pkgs;
  for (const auto& line : lines_of(out)) {
    std::string s = trim(line);
    if (s.empty() || s[0] == '=' || s[0] == '-') continue;
    auto toks = split_ws(s);
    if (toks.empty()) continue;
    ManagerPackage p;
    p.manager_id = manager_id;
    p.name = p.id = toks[0];
    if (toks.size() > 1 && looks_like_version(toks[1])) p.latest_version = toks[1];
    if (valid_package_id(p.id)) pkgs.push_back(p);
    if (pkgs.size() >= 60) break;
  }
  return pkgs;
}

// ---------------------------------------------------------------------------
// Operations
// ---------------------------------------------------------------------------
namespace {
bool run_parse(const std::vector<std::string>& args, int timeout_ms,
               std::vector<ManagerPackage> (*parser)(const std::string&),
               std::vector<ManagerPackage>* out, std::string* error,
               bool allow_nonzero = false) {
  std::string text;
  int code = platform::run_command(args, timeout_ms, &text);
  if (code < 0) {
    if (error) *error = "Command timed out or could not start";
    return false;
  }
  auto pkgs = parser(text);
  if (code != 0 && pkgs.empty() && !allow_nonzero) {
    if (error) *error = trim(text).substr(0, 200);
    if (error && error->empty()) *error = "Command failed (" + std::to_string(code) + ")";
    return false;
  }
  *out = std::move(pkgs);
  return true;
}
}  // namespace

bool manager_outdated(const PackageManager& m, std::vector<ManagerPackage>* out,
                      std::string* error) {
  const std::string& exe = m.path;
  if (m.id == "winget")
    return run_parse({exe, "upgrade", "--include-unknown", "--accept-source-agreements"},
                     90000, parse_winget_upgrade, out, error, true);
  if (m.id == "msstore")
    return run_parse({exe, "upgrade", "--source", "msstore", "--accept-source-agreements"},
                     90000, parse_winget_upgrade, out, error, true);
  if (m.id == "scoop")
    return run_parse({exe, "status"}, 60000, parse_scoop_status, out, error, true);
  if (m.id == "choco")
    return run_parse({exe, "outdated", "--limit-output"}, 90000, parse_choco_outdated, out,
                     error, true);
  if (m.id == "npm")
    return run_parse({exe, "outdated", "-g", "--json"}, 60000, parse_npm_outdated, out, error,
                     true);
  if (m.id == "pip")
    return run_parse({exe, "list", "--outdated", "--format=json"}, 90000, parse_pip_outdated,
                     out, error);
  if (m.id == "uv") {
    std::string text;
    int code = platform::run_command({exe, "tool", "list", "--outdated"}, 60000, &text);
    if (code < 0) {
      if (error) *error = "uv tool list timed out";
      return false;
    }
    *out = parse_generic_search(text, "uv");
    return true;
  }
  if (m.id == "brew")
    return run_parse({exe, "outdated", "--verbose"}, 90000, parse_brew_outdated, out, error,
                     true);
  if (m.id == "flatpak")
    return run_parse({exe, "remote-ls", "--updates", "--columns=name,application,version"},
                     60000, parse_flatpak_updates, out, error, true);
  if (m.id == "dotnet")
    return run_parse({exe, "tool", "list", "-g"}, 60000, parse_dotnet_tools, out, error, true);
  if (m.id == "cargo")
    return run_parse({exe, "install", "--list"}, 60000, parse_cargo_list, out, error, true);
  if (m.id == "apt") {
    std::string text;
    int code = platform::run_command({exe, "list", "--upgradable"}, 90000, &text);
    if (code < 0) {
      if (error) *error = "apt list timed out";
      return false;
    }
    out->clear();
    for (const auto& line : lines_of(text)) {
      size_t slash = line.find('/');
      if (slash == std::string::npos) continue;
      auto toks = split_ws(line);
      ManagerPackage p;
      p.manager_id = "apt";
      p.name = p.id = line.substr(0, slash);
      if (toks.size() > 1) p.latest_version = toks[1];
      size_t from = line.find("[upgradable from: ");
      if (from != std::string::npos) {
        std::string rest = line.substr(from + 18);
        p.installed_version = split_ws(rest).empty() ? "" : split_ws(rest)[0];
        if (!p.installed_version.empty() && p.installed_version.back() == ']')
          p.installed_version.pop_back();
      }
      if (valid_package_id(p.id)) out->push_back(p);
    }
    return true;
  }
  if (m.id == "dnf" || m.id == "pacman" || m.id == "snap" || m.id == "mas" ||
      m.id == "bun" || m.id == "vcpkg" || m.id == "pwsh7" || m.id == "pwsh5") {
    // Honest: detected and searchable where possible, outdated listing is
    // not safely parseable for every variant yet.
    out->clear();
    return true;
  }
  out->clear();
  return true;
}

bool manager_search(const PackageManager& m, const std::string& query,
                    std::vector<ManagerPackage>* out, std::string* error) {
  if (query.empty()) {
    out->clear();
    return true;
  }
  const std::string& exe = m.path;
  if (m.id == "winget" || m.id == "msstore") {
    std::vector<std::string> args = {exe, "search", query, "--accept-source-agreements"};
    if (m.id == "msstore") {
      args.push_back("--source");
      args.push_back("msstore");
    }
    return run_parse(args, 60000, parse_winget_search, out, error, true);
  }
  if (m.id == "scoop") {
    std::string text;
    int code = platform::run_command({exe, "search", query}, 60000, &text);
    if (code < 0) { if (error) *error = "Search timed out"; return false; }
    *out = parse_generic_search(text, "scoop");
    return true;
  }
  if (m.id == "choco") {
    std::string text;
    int code = platform::run_command({exe, "search", query, "--limit-output"}, 60000, &text);
    if (code < 0) { if (error) *error = "Search timed out"; return false; }
    *out = parse_choco_outdated(text);
    for (auto& p : *out) p.manager_id = "choco";
    return true;
  }
  if (m.id == "brew") {
    std::string text;
    int code = platform::run_command({exe, "search", query}, 60000, &text);
    if (code < 0) { if (error) *error = "Search timed out"; return false; }
    *out = parse_generic_search(text, "brew");
    return true;
  }
  if (m.id == "npm") {
    std::string text;
    int code = platform::run_command({exe, "search", query, "--json"}, 60000, &text);
    if (code < 0) { if (error) *error = "Search timed out"; return false; }
    out->clear();
    size_t pos = 0;
    while (true) {
      size_t np = text.find("\"name\"", pos);
      if (np == std::string::npos) break;
      ManagerPackage p;
      p.manager_id = "npm";
      p.name = p.id = json_string_value(text, "name", np);
      p.latest_version = json_string_value(text, "version", np);
      p.description = json_string_value(text, "description", np);
      if (valid_package_id(p.id)) out->push_back(p);
      pos = np + 6;
      if (out->size() >= 40) break;
    }
    return true;
  }
  if (m.id == "flatpak") {
    std::string text;
    int code = platform::run_command(
        {exe, "search", query, "--columns=name,application,version,description"}, 60000, &text);
    if (code < 0) { if (error) *error = "Search timed out"; return false; }
    *out = parse_flatpak_updates(text);
    return true;
  }
  if (m.id == "apt" || m.id == "dnf" || m.id == "pacman" || m.id == "snap" ||
      m.id == "cargo" || m.id == "pip" || m.id == "uv") {
    std::vector<std::string> args;
    if (m.id == "apt") args = {exe, "search", query};
    else if (m.id == "dnf") args = {exe, "search", query};
    else if (m.id == "pacman") args = {exe, "-Ss", query};
    else if (m.id == "snap") args = {exe, "find", query};
    else if (m.id == "cargo") args = {exe, "search", query, "--limit", "20"};
    else if (m.id == "pip") args = {exe, "index", "versions", query};
    else args = {exe, "tool", "list"};
    std::string text;
    int code = platform::run_command(args, 60000, &text);
    if (code < 0) { if (error) *error = "Search timed out"; return false; }
    *out = parse_generic_search(text, m.id);
    return true;
  }
  if (error) *error = m.name + " does not support search in NewLeaf yet";
  return false;
}

bool manager_install(const PackageManager& m, const std::string& package_id, bool upgrade,
                     std::string* error) {
  if (!valid_package_id(package_id)) {
    if (error) *error = "Invalid package id";
    return false;
  }
  const std::string& exe = m.path;
  std::vector<std::string> args;
  if (m.id == "winget" || m.id == "msstore") {
    args = {exe, upgrade ? "upgrade" : "install", "--id", package_id, "--exact",
            "--accept-package-agreements", "--accept-source-agreements", "--silent"};
    if (m.id == "msstore") {
      args.push_back("--source");
      args.push_back("msstore");
    }
  } else if (m.id == "scoop") args = {exe, upgrade ? "update" : "install", package_id};
  else if (m.id == "choco") args = {exe, upgrade ? "upgrade" : "install", package_id, "-y"};
  else if (m.id == "npm") args = {exe, "install", "-g", package_id + "@latest"};
  else if (m.id == "bun") args = {exe, "add", "-g", package_id};
  else if (m.id == "pip") args = {exe, "install", "--upgrade", package_id};
  else if (m.id == "uv") args = {exe, "tool", upgrade ? "upgrade" : "install", package_id};
  else if (m.id == "brew") args = {exe, upgrade ? "upgrade" : "install", package_id};
  else if (m.id == "flatpak") args = {exe, upgrade ? "update" : "install", "-y", package_id};
  else if (m.id == "dotnet")
    args = {exe, "tool", upgrade ? "update" : "install", "-g", package_id};
  else if (m.id == "cargo") args = {exe, "install", package_id, "--force"};
  else if (m.id == "apt") args = {exe, "install", "-y", package_id};
  else if (m.id == "dnf") args = {exe, upgrade ? "upgrade" : "install", "-y", package_id};
  else if (m.id == "pacman") args = {exe, "-S", "--noconfirm", package_id};
  else if (m.id == "snap") args = {exe, upgrade ? "refresh" : "install", package_id};
  else if (m.id == "mas") args = {exe, upgrade ? "upgrade" : "install", package_id};
  else {
    if (error) *error = m.name + " installs are not supported in NewLeaf yet";
    return false;
  }
  std::string out;
  int code = platform::run_command(args, 600000, &out);
  if (code != 0) {
    if (error) {
      *error = trim(out).substr(0, 240);
      if (error->empty())
        *error = code < 0 ? "Operation timed out" : "Exited with code " + std::to_string(code);
    }
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Bundles
// ---------------------------------------------------------------------------
namespace {
std::string json_escape(const std::string& s) {
  std::string out;
  for (unsigned char ch : s) {
    if (ch == '"' || ch == '\\') { out += '\\'; out += char(ch); }
    else if (ch < 0x20) out += ' ';
    else out += char(ch);
  }
  return out;
}
}  // namespace

std::string bundle_export(const std::vector<ManagerPackage>& packages) {
  std::ostringstream s;
  s << "{\n  \"newleaf_bundle\": 1,\n  \"packages\": [\n";
  for (size_t i = 0; i < packages.size(); ++i) {
    const auto& p = packages[i];
    s << "    {\"manager\": \"" << json_escape(p.manager_id) << "\", \"id\": \""
      << json_escape(p.id) << "\", \"name\": \"" << json_escape(p.name)
      << "\", \"version\": \"" << json_escape(p.installed_version) << "\"}"
      << (i + 1 < packages.size() ? "," : "") << "\n";
  }
  s << "  ]\n}\n";
  return s.str();
}

bool bundle_import(const std::string& json, std::vector<ManagerPackage>* out,
                   std::string* error) {
  out->clear();
  if (json.find("newleaf_bundle") == std::string::npos) {
    if (error) *error = "Not a NewLeaf bundle file";
    return false;
  }
  size_t pos = 0;
  while (true) {
    size_t mp = json.find("\"manager\"", pos);
    if (mp == std::string::npos) break;
    ManagerPackage p;
    p.manager_id = json_string_value(json, "manager", mp);
    p.id = json_string_value(json, "id", mp);
    p.name = json_string_value(json, "name", mp);
    p.installed_version = json_string_value(json, "version", mp);
    if (p.name.empty()) p.name = p.id;
    if (!p.manager_id.empty() && valid_package_id(p.id)) out->push_back(p);
    pos = mp + 9;
    if (out->size() >= 1000) break;
  }
  if (out->empty()) {
    if (error) *error = "Bundle contains no packages";
    return false;
  }
  return true;
}

}  // namespace nl
