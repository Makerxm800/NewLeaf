#include "app/UpdateEngine.h"

#include "core/Log.h"
#include "platform/Platform.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <sstream>

namespace nl {

namespace {

constexpr const char* kSettingsFile = "/settings.json";
constexpr const char* kHistoryFile = "/history.json";
constexpr const char* kIgnoreFile = "/ignore.json";

std::string json_escape(const std::string& s) {
  std::string out;
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out += char(c);
        }
    }
  }
  return out;
}

std::string json_unescape(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\\' && i + 1 < s.size()) {
      char n = s[++i];
      if (n == 'n') out += '\n';
      else if (n == 'r') out += '\r';
      else if (n == 't') out += '\t';
      else if (n == 'u' && i + 4 < s.size()) {
        // Only ASCII \u00XX is produced by json_escape above.
        unsigned code = unsigned(std::strtoul(s.substr(i + 1, 4).c_str(), nullptr, 16));
        if (code < 0x80) out += char(code);
        i += 4;
      } else out += n;
    } else {
      out += s[i];
    }
  }
  return out;
}

// Find `"key"` followed by ':'; returns position just after the colon.
size_t value_pos(const std::string& obj, const char* key) {
  std::string needle = std::string("\"") + key + "\"";
  size_t p = obj.find(needle);
  if (p == std::string::npos) return std::string::npos;
  p = obj.find(':', p + needle.size());
  if (p == std::string::npos) return std::string::npos;
  ++p;
  while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\t' || obj[p] == '\n')) ++p;
  return p;
}

std::string extract_string(const std::string& obj, const char* key) {
  size_t p = value_pos(obj, key);
  if (p == std::string::npos || p >= obj.size() || obj[p] != '"') return {};
  std::string raw;
  for (size_t i = p + 1; i < obj.size(); ++i) {
    if (obj[i] == '\\' && i + 1 < obj.size()) { raw += obj[i]; raw += obj[i + 1]; ++i; continue; }
    if (obj[i] == '"') break;
    raw += obj[i];
  }
  return json_unescape(raw);
}

long long extract_int(const std::string& obj, const char* key, long long fallback = 0) {
  size_t p = value_pos(obj, key);
  if (p == std::string::npos) return fallback;
  char* end = nullptr;
  long long v = std::strtoll(obj.c_str() + p, &end, 10);
  return end == obj.c_str() + p ? fallback : v;
}

bool extract_bool(const std::string& obj, const char* key, bool fallback = false) {
  size_t p = value_pos(obj, key);
  if (p == std::string::npos) return fallback;
  if (obj.compare(p, 4, "true") == 0) return true;
  if (obj.compare(p, 5, "false") == 0) return false;
  return fallback;
}

std::vector<std::string> split_objects(const std::string& s) {
  std::vector<std::string> out;
  int depth = 0;
  std::string cur;
  bool inStr = false;
  for (size_t i = 0; i < s.size(); ++i) {
    char c = s[i];
    if (inStr) {
      cur += c;
      if (c == '\\' && i + 1 < s.size()) { cur += s[++i]; continue; }
      if (c == '"') inStr = false;
      continue;
    }
    if (c == '"') { inStr = true; cur += c; continue; }
    if (c == '{') { if (depth++ > 0) cur += c; else cur.clear(); }
    else if (c == '}') {
      if (depth <= 0) continue;  // corrupt file: stray '}' must not go negative
      if (--depth == 0) { cur += c; out.push_back(cur); }
      else cur += c;
    } else if (depth > 0) {
      cur += c;
    }
  }
  return out;
}

int clamp_int(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

}  // namespace

UpdateEngine::UpdateEngine() = default;
UpdateEngine::~UpdateEngine() { stop(); }

void UpdateEngine::start() {
  if (running_.load()) return;
  running_.store(true);
  worker_ = std::thread([this] { worker_main(); });
}

void UpdateEngine::stop() {
  if (!running_.exchange(false)) return;
  cancel_requested_.store(true);
  {
    std::lock_guard<std::mutex> lk(job_mutex_);
    jobs_.clear();
  }
  job_cv_.notify_all();
  if (worker_.joinable()) worker_.join();
}

void UpdateEngine::scan(bool full) {
  {
    std::lock_guard<std::mutex> lk(job_mutex_);
    jobs_.push_back({JobType::Scan, full ? "full" : "quick"});
  }
  job_cv_.notify_one();
}

void UpdateEngine::check_all() {
  {
    std::lock_guard<std::mutex> lk(job_mutex_);
    jobs_.push_back({JobType::CheckAll, {}});
  }
  job_cv_.notify_one();
}

void UpdateEngine::update_app(const std::string& app_id) {
  {
    std::lock_guard<std::mutex> lk(job_mutex_);
    jobs_.push_back({JobType::UpdateOne, app_id});
  }
  job_cv_.notify_one();
}

void UpdateEngine::update_all() {
  {
    std::lock_guard<std::mutex> lk(job_mutex_);
    jobs_.push_back({JobType::UpdateAll, {}});
  }
  job_cv_.notify_one();
}

void UpdateEngine::cancel(const std::string& app_id) {
  (void)app_id;
  cancel_requested_.store(true);
}

void UpdateEngine::cancel_all() { cancel_requested_.store(true); }

InstalledApp* UpdateEngine::app_by_id_locked(const std::string& id) {
  for (auto& a : snap_.apps) if (a.id == id) return &a;
  return nullptr;
}

void UpdateEngine::set_ignored(const std::string& app_id, bool ignored) {
  {
    std::lock_guard<std::mutex> lk(state_mutex_);
    if (ignored) ignored_ids_.insert(app_id);
    else ignored_ids_.erase(app_id);
    if (InstalledApp* a = app_by_id_locked(app_id)) {
      a->is_ignored = ignored;
      if (ignored && (a->state == UpdateState::UpdateAvailable || a->state == UpdateState::Failed))
        a->state = UpdateState::Ignored;
      if (!ignored && a->state == UpdateState::Ignored) {
        Version latest = Version::parse(a->latest_version);
        Version installed = Version::parse(a->installed_version);
        a->state = (latest.valid && installed.valid && latest > installed)
                       ? UpdateState::UpdateAvailable
                       : UpdateState::Unknown;
      }
    }
  }
  save_state();
}

void UpdateEngine::clear_history() {
  {
    std::lock_guard<std::mutex> lk(state_mutex_);
    snap_.history.clear();
  }
  save_state();
}

AppSnapshot UpdateEngine::snapshot() const {
  std::lock_guard<std::mutex> lk(state_mutex_);
  return snap_;
}

void UpdateEngine::set_snapshot_for_test(AppSnapshot snap) {
  std::lock_guard<std::mutex> lk(state_mutex_);
  snap_ = std::move(snap);
}

Settings UpdateEngine::settings() const {
  std::lock_guard<std::mutex> lk(state_mutex_);
  return settings_;
}

void UpdateEngine::commit_settings(const Settings& settings) {
  {
    std::lock_guard<std::mutex> lk(state_mutex_);
    settings_ = settings;
  }
  save_state();
}

bool UpdateEngine::auto_check_due(time_t now) const {
  std::lock_guard<std::mutex> lk(state_mutex_);
  if (!settings_.auto_check || snap_.scanning) return false;
  if (snap_.last_scan == 0) return true;
  long long interval = (long long)settings_.check_interval_hours * 3600LL;
  return now - snap_.last_scan >= interval;
}

int UpdateEngine::update_count() const {
  std::lock_guard<std::mutex> lk(state_mutex_);
  int n = 0;
  for (const auto& a : snap_.apps) if (a.actionable()) ++n;
  return n;
}

uint64_t UpdateEngine::pending_download_bytes() const {
  std::lock_guard<std::mutex> lk(state_mutex_);
  uint64_t total = 0;
  for (const auto& a : snap_.apps) if (a.actionable()) total += a.download_size;
  return total;
}

void UpdateEngine::post(const Event& e) {
  std::lock_guard<std::mutex> lk(event_mutex_);
  events_.push_back(e);
}

void UpdateEngine::pump() {
  std::deque<Event> local;
  std::unique_ptr<AppSnapshot> pending;
  {
    std::lock_guard<std::mutex> lk(event_mutex_);
    local.swap(events_);
    pending = std::move(pending_snapshot_);
  }
  std::vector<std::pair<std::string, std::string>> notes;
  {
    std::lock_guard<std::mutex> lk(state_mutex_);
    if (pending) {
      // Preserve anything the user changed while the scan was running.
      pending->history = snap_.history;
      for (auto& a : pending->apps) {
        a.is_ignored = ignored_ids_.count(a.id) > 0;
        if (a.is_ignored && a.state == UpdateState::UpdateAvailable) a.state = UpdateState::Ignored;
      }
      snap_ = std::move(*pending);
    }
    for (const auto& e : local) {
      switch (e.kind) {
        case Event::ScanProgress:
          snap_.scanning = true;
          snap_.scan_progress = e.progress;
          snap_.scan_status = e.text;
          break;
        case Event::ScanDone:
          snap_.scanning = false;
          snap_.updating_all = false;
          snap_.scan_progress = 1.0f;
          snap_.scan_status = e.text;
          break;
        case Event::AppState: {
          InstalledApp* a = app_by_id_locked(e.app_id);
          if (!a) break;
          std::string from = a->installed_version;
          a->state = e.state;
          a->progress = e.progress;
          a->error = e.state == UpdateState::Failed ? e.text : std::string();
          if (e.add_history) {
            HistoryEntry h;
            h.when = std::time(nullptr);
            h.app_id = a->id;
            h.app_name = a->name;
            h.from_version = from;
            h.to_version = a->latest_version;
            h.success = e.history_success;
            h.note = e.text;
            snap_.history.insert(snap_.history.begin(), h);
            a->last_updated = h.when;
          }
          break;
        }
        case Event::Notify:
          notes.push_back({"NewLeaf", e.text});
          break;
      }
    }
  }
  for (const auto& n : notes) if (on_notify) on_notify(n.first, n.second);
}

void UpdateEngine::refresh_app(InstalledApp& app) const {
  app.last_checked = std::time(nullptr);
  app.error.clear();
  platform::UpdateInfo info = platform::lookup_update(app);
  if (info.latest_version.empty()) {
    // No known feed: unknown is the honest state, never "up to date".
    if (!app.is_ignored) app.state = UpdateState::Unknown;
    return;
  }
  app.latest_version = info.latest_version;
  if (!info.download_url.empty()) app.update_url = info.download_url;
  Version latest = Version::parse(info.latest_version);
  Version installed = Version::parse(app.installed_version);
  if (!latest.valid || !installed.valid) {
    if (!app.is_ignored) app.state = UpdateState::Unknown;
  } else if (latest > installed) {
    app.state = app.is_ignored ? UpdateState::Ignored : UpdateState::UpdateAvailable;
  } else {
    app.state = app.is_ignored ? UpdateState::Ignored : UpdateState::UpToDate;
  }
}

void UpdateEngine::worker_main() {
  while (running_.load()) {
    Job job;
    {
      std::unique_lock<std::mutex> lk(job_mutex_);
      job_cv_.wait(lk, [this] { return !jobs_.empty() || !running_.load(); });
      if (!running_.load()) break;
      job = jobs_.front();
      jobs_.pop_front();
    }
    try {
      handle_job(job);
    } catch (const std::exception& e) {
      // A bad registry entry / network reply / corrupt state must not kill
      // the worker (or the app): report and keep serving later jobs.
      NL_LOGW("Update job failed: %s", e.what());
      Event ev;
      ev.kind = Event::ScanDone;
      ev.text = "Check failed — NewLeaf is still running";
      post(ev);
    } catch (...) {
      NL_LOGW("Update job failed with an unknown error");
      Event ev;
      ev.kind = Event::ScanDone;
      ev.text = "Check failed — NewLeaf is still running";
      post(ev);
    }
    busy_.store(false);
  }
}

void UpdateEngine::handle_job(const Job& job) {
  cancel_requested_.store(false);
  busy_.store(true);
  const Settings settings = this->settings();

  auto progress = [this](float p, const std::string& text) {
    Event e;
    e.kind = Event::ScanProgress;
    e.progress = p;
    e.text = text;
    post(e);
  };
  auto done = [this](const std::string& text) {
    Event e;
    e.kind = Event::ScanDone;
    e.text = text;
    post(e);
  };
  auto notify = [this, &settings](const std::string& text) {
    if (!settings.notifications) return;
    Event e;
    e.kind = Event::Notify;
    e.text = text;
    post(e);
  };

  switch (job.type) {
    case JobType::Scan: {
      progress(0.05f, "Reading installed software…");
      AppSnapshot old = snapshot();
      AppSnapshot fresh;
      fresh.scanning = true;
      fresh.apps = platform::enumerate_installed_apps();
      std::set<std::string> ignored;
      {
        std::lock_guard<std::mutex> lk(state_mutex_);
        ignored = ignored_ids_;
      }
      int total = int(fresh.apps.size());
      int i = 0;
      for (auto& a : fresh.apps) {
        if (cancel_requested_.load()) break;
        a.is_ignored = ignored.count(a.id) > 0;
        for (const auto& prev : old.apps) {
          if (prev.id != a.id) continue;
          a.is_pinned = prev.is_pinned;
          a.last_updated = prev.last_updated;
          break;
        }
        refresh_app(a);
        progress(total ? 0.1f + 0.85f * float(++i) / float(total) : 0.95f,
                 "Checking " + a.name + "…");
      }
      fresh.scanning = false;
      fresh.last_scan = std::time(nullptr);
      fresh.scan_progress = 1.0f;
      fresh.scan_status = cancel_requested_.load() ? "Scan cancelled" : "Scan complete";
      int updates = 0;
      for (const auto& a : fresh.apps) if (a.actionable()) ++updates;
      {
        std::lock_guard<std::mutex> lk(event_mutex_);
        pending_snapshot_ = std::make_unique<AppSnapshot>(std::move(fresh));
      }
      done(cancel_requested_.load() ? "Scan cancelled" : "Scan complete");
      if (!cancel_requested_.load() && updates > 0)
        notify(std::to_string(updates) + (updates == 1 ? " update available" : " updates available"));
      save_state();
      break;
    }

    case JobType::CheckAll: {
      AppSnapshot working = snapshot();
      if (working.apps.empty()) {
        // Nothing scanned yet: a check is a scan.
        handle_job({JobType::Scan, "quick"});
        break;
      }
      working.scanning = true;
      int total = int(working.apps.size());
      int i = 0;
      for (auto& a : working.apps) {
        if (cancel_requested_.load()) break;
        refresh_app(a);
        progress(total ? float(++i) / float(total) : 1.0f, "Checking " + a.name + "…");
      }
      working.scanning = false;
      working.last_scan = std::time(nullptr);
      working.scan_status = cancel_requested_.load() ? "Check cancelled" : "Check complete";
      int updates = 0;
      for (const auto& a : working.apps) if (a.actionable()) ++updates;
      {
        std::lock_guard<std::mutex> lk(event_mutex_);
        pending_snapshot_ = std::make_unique<AppSnapshot>(std::move(working));
      }
      done(cancel_requested_.load() ? "Check cancelled" : "Check complete");
      if (!cancel_requested_.load())
        notify(updates == 0 ? "No known updates available"
                            : std::to_string(updates) + " updates available");
      save_state();
      break;
    }

    case JobType::UpdateOne:
    case JobType::UpdateAll: {
      std::vector<InstalledApp> targets;
      {
        AppSnapshot cur = snapshot();
        for (const auto& a : cur.apps) {
          if (job.type == JobType::UpdateOne ? a.id == job.app_id : a.actionable())
            targets.push_back(a);
        }
        if (job.type == JobType::UpdateAll) {
          std::lock_guard<std::mutex> lk(state_mutex_);
          snap_.updating_all = true;
        }
      }
      int opened = 0, failed = 0;
      for (const auto& target : targets) {
        if (cancel_requested_.load()) break;
        Event e;
        e.kind = Event::AppState;
        e.app_id = target.id;
        e.add_history = true;
        if (target.is_ignored) {
          e.state = UpdateState::Ignored;
          e.add_history = false;
        } else if (!target.actionable()) {
          e.state = target.state;
          e.add_history = false;
        } else if (target.update_url.empty()) {
          e.state = UpdateState::Failed;
          e.text = "No official download link is known for this app yet.";
          e.history_success = false;
          ++failed;
        } else if (platform::open_url(target.update_url)) {
          // Opening the vendor page is all NewLeaf does here. The user runs
          // the vendor installer; a later scan verifies the new version.
          e.state = UpdateState::OpenedExternal;
          e.text = "Opened the official download page.";
          e.history_success = true;
          ++opened;
        } else {
          e.state = UpdateState::Failed;
          e.text = "Could not open the official download page.";
          e.history_success = false;
          ++failed;
        }
        post(e);
      }
      done(failed ? "Some updates could not be opened" : "Done");
      if (opened > 0)
        notify(opened == 1 ? "Official download page opened"
                           : std::to_string(opened) + " official download pages opened");
      save_state();
      break;
    }
  }
  busy_.store(false);
}

void UpdateEngine::load_state() {
  if (loaded_) return;
  loaded_ = true;
  if (!persistence_enabled_) return;
  try { load_state_inner(); } catch (...) {
    NL_LOGW("Saved state could not be loaded; using defaults");
  }
}

void UpdateEngine::load_state_inner() {
  std::string dir = platform::config_dir();

  Settings loaded;
  time_t last_scan = 0;
  std::string s;
  if (platform::read_file(dir + kSettingsFile, &s)) {
    loaded.theme_mode = clamp_int(int(extract_int(s, "theme_mode", loaded.theme_mode)), 0, 2);
    loaded.accent_index = clamp_int(int(extract_int(s, "accent_index", loaded.accent_index)), 0, 4);
    loaded.auto_check = extract_bool(s, "auto_check", loaded.auto_check);
    loaded.notifications = extract_bool(s, "notifications", loaded.notifications);
    loaded.auto_update_all = extract_bool(s, "auto_update_all", loaded.auto_update_all);
    loaded.include_prerelease = extract_bool(s, "include_prerelease", loaded.include_prerelease);
    loaded.minimize_to_tray = extract_bool(s, "minimize_to_tray", loaded.minimize_to_tray);
    loaded.launch_at_login = extract_bool(s, "launch_at_login", loaded.launch_at_login);
    loaded.animations = extract_bool(s, "animations", loaded.animations);
    int interval = int(extract_int(s, "check_interval_hours", loaded.check_interval_hours));
    loaded.check_interval_hours =
        (interval == 6 || interval == 12 || interval == 24 || interval == 168) ? interval : 24;
    last_scan = time_t(extract_int(s, "last_scan", 0));
  }

  std::set<std::string> ignored;
  std::string ignoreJson;
  if (platform::read_file(dir + kIgnoreFile, &ignoreJson)) {
    for (auto& obj : split_objects(ignoreJson)) {
      std::string id = extract_string(obj, "id");
      if (!id.empty() && ignored.size() < 10000) ignored.insert(id);
    }
  }

  std::vector<HistoryEntry> history;
  std::string hist;
  if (platform::read_file(dir + kHistoryFile, &hist)) {
    for (auto& obj : split_objects(hist)) {
      HistoryEntry h;
      h.when = time_t(extract_int(obj, "when", 0));
      h.app_id = extract_string(obj, "app_id");
      h.app_name = extract_string(obj, "app_name");
      h.from_version = extract_string(obj, "from");
      h.to_version = extract_string(obj, "to");
      h.success = extract_bool(obj, "success", true);
      h.note = extract_string(obj, "note");
      if (!h.app_name.empty() && history.size() < 500) history.push_back(h);
    }
  }

  std::lock_guard<std::mutex> lk(state_mutex_);
  settings_ = loaded;
  ignored_ids_ = std::move(ignored);
  snap_.history = std::move(history);
  snap_.last_scan = last_scan;
}

void UpdateEngine::save_state() {
  if (!persistence_enabled_) return;
  try { save_state_inner(); } catch (...) {
    NL_LOGW("State could not be saved");
  }
}

void UpdateEngine::save_state_inner() {
  Settings settings;
  AppSnapshot snap;
  std::set<std::string> ignored;
  {
    std::lock_guard<std::mutex> lk(state_mutex_);
    settings = settings_;
    snap = snap_;
    ignored = ignored_ids_;
    for (const auto& a : snap.apps) if (a.is_ignored) ignored.insert(a.id);
  }
  std::string dir = platform::config_dir();
  std::ostringstream s;
  s << "{\n"
    << "  \"theme_mode\": " << settings.theme_mode << ",\n"
    << "  \"accent_index\": " << settings.accent_index << ",\n"
    << "  \"auto_check\": " << (settings.auto_check ? "true" : "false") << ",\n"
    << "  \"check_interval_hours\": " << settings.check_interval_hours << ",\n"
    << "  \"notifications\": " << (settings.notifications ? "true" : "false") << ",\n"
    << "  \"auto_update_all\": " << (settings.auto_update_all ? "true" : "false") << ",\n"
    << "  \"include_prerelease\": " << (settings.include_prerelease ? "true" : "false") << ",\n"
    << "  \"minimize_to_tray\": " << (settings.minimize_to_tray ? "true" : "false") << ",\n"
    << "  \"launch_at_login\": " << (settings.launch_at_login ? "true" : "false") << ",\n"
    << "  \"animations\": " << (settings.animations ? "true" : "false") << ",\n"
    << "  \"last_scan\": " << (long long)snap.last_scan << "\n"
    << "}\n";
  platform::write_file(dir + kSettingsFile, s.str());

  std::ostringstream h;
  h << "[\n";
  for (size_t i = 0; i < snap.history.size(); ++i) {
    const auto& e = snap.history[i];
    h << "  {\"when\": " << (long long)e.when << ", \"app_id\": \"" << json_escape(e.app_id) << "\", "
      << "\"app_name\": \"" << json_escape(e.app_name) << "\", \"from\": \"" << json_escape(e.from_version)
      << "\", \"to\": \"" << json_escape(e.to_version) << "\", \"success\": "
      << (e.success ? "true" : "false") << ", \"note\": \"" << json_escape(e.note) << "\"}"
      << (i + 1 < snap.history.size() ? "," : "") << "\n";
  }
  h << "]\n";
  platform::write_file(dir + kHistoryFile, h.str());

  // The ignore list is the union of everything ever ignored and not yet
  // restored — saving must not forget apps absent from the current scan.
  std::ostringstream ig;
  ig << "[\n";
  bool first = true;
  for (const auto& id : ignored) {
    if (!first) ig << ",\n";
    ig << "  {\"id\": \"" << json_escape(id) << "\"}";
    first = false;
  }
  ig << "\n]\n";
  platform::write_file(dir + kIgnoreFile, ig.str());
}

}  // namespace nl
