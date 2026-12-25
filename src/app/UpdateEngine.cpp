#include "app/UpdateEngine.h"

#include "core/Log.h"
#include "platform/Net.h"
#include "platform/Platform.h"

#include <algorithm>
#include <cctype>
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
  saver_ = std::thread([this] {
    while (running_.load()) {
      {
        std::unique_lock<std::mutex> lk(save_mutex_);
        save_cv_.wait(lk, [this] { return save_pending_.load() || !running_.load(); });
      }
      if (!running_.load()) break;
      // Coalesce bursts (toggle flipping) into one write.
      std::this_thread::sleep_for(std::chrono::milliseconds(120));
      if (save_pending_.exchange(false)) save_state();
    }
  });
}

void UpdateEngine::request_save() {
  if (!persistence_enabled_) return;
  if (!running_.load()) { save_state(); return; }  // tests: synchronous
  save_pending_.store(true);
  save_cv_.notify_one();
}

void UpdateEngine::stop() {
  if (!running_.exchange(false)) return;
  cancel_requested_.store(true);
  {
    std::lock_guard<std::mutex> lk(job_mutex_);
    jobs_.clear();
  }
  job_cv_.notify_all();
  save_cv_.notify_all();
  if (worker_.joinable()) worker_.join();
  if (saver_.joinable()) saver_.join();
  if (save_pending_.exchange(false)) save_state();
}

bool UpdateEngine::enqueue(Job job) {
  {
    std::lock_guard<std::mutex> lk(job_mutex_);
    // Debounce: repeated clicking must not queue scan after scan. An
    // identical queued job, or a scan/check while one is already running,
    // is dropped -- the running job already produces the fresh result.
    for (const auto& q : jobs_)
      if (q.type == job.type && q.app_id == job.app_id) return false;
    bool scan_like = job.type == JobType::Scan || job.type == JobType::CheckAll;
    if (scan_like) {
      for (const auto& q : jobs_)
        if (q.type == JobType::Scan || q.type == JobType::CheckAll) return false;
      int rt = running_type_.load();
      if (rt == int(JobType::Scan) || rt == int(JobType::CheckAll)) return false;
    }
    if ((job.type == JobType::UpdateOne || job.type == JobType::UpdateAll) && busy_.load()) {
      for (const auto& q : jobs_)
        if (q.type == job.type && q.app_id == job.app_id) return false;
    }
    jobs_.push_back(std::move(job));
  }
  job_cv_.notify_one();
  return true;
}

int UpdateEngine::pending_jobs() const {
  std::lock_guard<std::mutex> lk(const_cast<std::mutex&>(job_mutex_));
  return int(jobs_.size());
}

void UpdateEngine::scan(bool full) { enqueue({JobType::Scan, full ? "full" : "quick", false, {}}); }
void UpdateEngine::check_all() { enqueue({JobType::CheckAll, {}, false, {}}); }
void UpdateEngine::update_app(const std::string& app_id) {
  enqueue({JobType::UpdateOne, app_id, false, {}});
}
void UpdateEngine::update_all() { enqueue({JobType::UpdateAll, {}, false, {}}); }
void UpdateEngine::open_external(const std::string& target, bool is_url) {
  enqueue({JobType::OpenExternal, target, is_url, {}});
}
void UpdateEngine::probe_managers() { enqueue({JobType::ProbeManagers, {}, false, {}}); }
void UpdateEngine::check_manager(const std::string& manager_id) {
  enqueue({JobType::CheckManager, manager_id, false, {}});
}
void UpdateEngine::discover_search(const std::string& query) {
  discover_gen_.fetch_add(1);
  // Replace any queued stale search.
  {
    std::lock_guard<std::mutex> lk(job_mutex_);
    jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(),
                               [](const Job& j) { return j.type == JobType::Discover; }),
                jobs_.end());
  }
  enqueue({JobType::Discover, query, false, {}});
}
void UpdateEngine::install_package(const std::string& manager_id,
                                   const std::string& package_id, const std::string& name) {
  enqueue({JobType::InstallPackage, manager_id + "\n" + package_id, false, name});
}
void UpdateEngine::export_bundle() { enqueue({JobType::ExportBundle, {}, false, {}}); }
void UpdateEngine::import_bundle() { enqueue({JobType::ImportBundle, {}, false, {}}); }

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
  revision_.fetch_add(1);
  request_save();
}

void UpdateEngine::clear_history() {
  {
    std::lock_guard<std::mutex> lk(state_mutex_);
    snap_.history.clear();
  }
  request_save();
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
  request_save();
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
  std::vector<PackageManager> managers;
  bool has_managers = false;
  std::vector<ManagerPackage> discover;
  std::string discover_query;
  bool has_discover = false;
  {
    std::lock_guard<std::mutex> lk(event_mutex_);
    local.swap(events_);
    pending = std::move(pending_snapshot_);
    if (has_pending_managers_) {
      managers = std::move(pending_managers_);
      has_managers = true;
      has_pending_managers_ = false;
    }
    if (has_pending_discover_) {
      discover = std::move(pending_discover_);
      discover_query = pending_discover_query_;
      has_discover = true;
      has_pending_discover_ = false;
    }
  }
  std::vector<std::pair<std::string, std::string>> notes;
  {
    std::lock_guard<std::mutex> lk(state_mutex_);
    if (has_managers) snap_.managers = managers;
    if (has_discover) {
      snap_.discover = discover;
      snap_.discover_query = discover_query;
      snap_.discover_busy = false;
    }
    if (pending) {
      // Preserve anything the user changed while the scan was running.
      pending->history = snap_.history;
      if (pending->managers.empty()) pending->managers = snap_.managers;
      pending->discover = snap_.discover;
      pending->discover_query = snap_.discover_query;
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
        case Event::Operation:
          snap_.operation_text = e.text;
          snap_.operation_active = e.progress > 0.0f;
          break;
        case Event::Managers:
        case Event::Discover:
          break;
      }
    }
  }
  if (pending || !local.empty() || has_managers || has_discover) revision_.fetch_add(1);
  for (const auto& n : notes) if (on_notify) on_notify(n.first, n.second);
}

void UpdateEngine::refresh_app(InstalledApp& app, bool include_prerelease) const {
  app.last_checked = std::time(nullptr);
  app.error.clear();
  platform::UpdateInfo info = platform::lookup_update(app, include_prerelease);
  app.channel = info.channel;
  if (!info.download_url.empty()) app.update_url = info.download_url;
  if (!info.installer_url.empty()) app.installer_url = info.installer_url;
  if (!info.known_feed) {
    app.feed_note = "No official update feed for this app yet";
    if (!app.is_ignored) app.state = UpdateState::Unknown;
    return;
  }
  if (info.latest_version.empty()) {
    app.feed_note = "Could not reach the official " + info.channel + " feed";
    if (!app.is_ignored) app.state = UpdateState::Unknown;
    return;
  }
  app.feed_note.clear();
  app.latest_version = info.latest_version;
  Version latest = Version::parse(info.latest_version);
  Version installed = Version::parse(app.installed_version);
  if (!latest.valid || !installed.valid) {
    app.feed_note = "Installed version could not be read";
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
    running_type_.store(int(job.type));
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
    running_type_.store(-1);
  }
}


namespace {
// Probe all managers, query enabled+ready ones for outdated packages, and
// merge into `apps` (deduped by name against system-scan results).
std::vector<PackageManager> scan_managers(const Settings& settings,
                                          std::vector<InstalledApp>* apps,
                                          const std::set<std::string>& ignored,
                                          const std::function<void(float, const std::string&)>& progress,
                                          const std::atomic<bool>& cancelled) {
  auto managers = manager_catalog();
  std::set<std::string> known_names;
  for (const auto& a : *apps) {
    std::string n = a.name;
    for (auto& ch : n) ch = char(std::tolower((unsigned char)ch));
    known_names.insert(n);
  }
  int total = int(managers.size());
  int i = 0;
  for (auto& m : managers) {
    if (cancelled.load()) break;
    m.enabled = settings.manager_enabled(m.id);
    progress(0.86f + 0.12f * float(i) / float(std::max(1, total)),
             "Checking " + m.name + "…");
    ++i;
    probe_manager(&m);
    if (!m.enabled || m.state != ManagerState::Ready || m.id == "installer") continue;
    std::vector<ManagerPackage> pkgs;
    std::string error;
    if (!manager_outdated(m, &pkgs, &error)) {
      m.state = ManagerState::Failed;
      m.error = error;
      continue;
    }
    m.package_count = int(pkgs.size());
    for (const auto& pkg : pkgs) {
      std::string n = pkg.name;
      for (auto& ch : n) ch = char(std::tolower((unsigned char)ch));
      if (known_names.count(n)) continue;  // system scan already covers it
      known_names.insert(n);
      InstalledApp a;
      a.id = "mgr:" + m.id + ":" + pkg.id;
      a.name = pkg.name;
      a.publisher = m.name;
      a.source = m.id;
      a.channel = m.name;
      a.installed_version = pkg.installed_version.empty() ? "unknown" : pkg.installed_version;
      a.latest_version = pkg.latest_version;
      a.icon_glyph = pkg.name.substr(0, std::min<size_t>(2, pkg.name.size()));
      for (auto& ch : a.icon_glyph) ch = char(std::toupper((unsigned char)ch));
      a.category = AppCategory::Other;
      a.is_ignored = ignored.count(a.id) > 0;
      Version latest = Version::parse(pkg.latest_version);
      Version installed = Version::parse(pkg.installed_version);
      if (!pkg.latest_version.empty() && latest.valid && installed.valid && latest > installed)
        a.state = a.is_ignored ? UpdateState::Ignored : UpdateState::UpdateAvailable;
      else if (!pkg.latest_version.empty() && !installed.valid)
        a.state = a.is_ignored ? UpdateState::Ignored : UpdateState::UpdateAvailable;
      else
        a.state = UpdateState::Unknown;
      if (a.state == UpdateState::Unknown)
        a.feed_note = "Listed by " + m.name + "; version comparison unavailable";
      a.last_checked = std::time(nullptr);
      apps->push_back(a);
    }
  }
  return managers;
}
}  // namespace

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
        refresh_app(a, settings.include_prerelease);
        progress(total ? 0.1f + 0.72f * float(++i) / float(total) : 0.82f,
                 "Checking " + a.name + "…");
      }
      fresh.managers = scan_managers(settings, &fresh.apps, ignored, progress,
                                     cancel_requested_);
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
      if (!cancel_requested_.load() && updates > 0 && settings.auto_update_all)
        enqueue({JobType::UpdateAll, {}, false, {}});
      if (!cancel_requested_.load() && updates > 0)
        notify(std::to_string(updates) + (updates == 1 ? " update available" : " updates available"));
      save_state();
      break;
    }

    case JobType::CheckAll: {
      AppSnapshot working = snapshot();
      if (working.apps.empty()) {
        // Nothing scanned yet: a check is a scan.
        handle_job({JobType::Scan, "quick", false, {}});
        break;
      }
      working.scanning = true;
      int total = int(working.apps.size());
      int i = 0;
      for (auto& a : working.apps) {
        if (cancel_requested_.load()) break;
        refresh_app(a, settings.include_prerelease);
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
      if (!cancel_requested_.load() && updates > 0 && settings.auto_update_all)
        enqueue({JobType::UpdateAll, {}, false, {}});
      if (!cancel_requested_.load())
        notify(updates == 0 ? "No known updates available"
                            : std::to_string(updates) + " updates available");
      save_state();
      break;
    }

    case JobType::OpenExternal: {
      bool ok = job.flag ? platform::open_url(job.app_id) : platform::open_path(job.app_id);
      if (!ok) notify("Could not open that location");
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
        } else if (!target.source.empty()) {
          // Package-manager update: run the manager's upgrade command.
          std::string pkg_id = target.id.substr(4 + target.source.size() + 1);
          PackageManager mgr;
          mgr.id = target.source;
          mgr.name = target.publisher;
          mgr.path = platform::find_executable(
              target.source == "choco" ? "choco" : target.source);
          if (target.source == "msstore") mgr.path = platform::find_executable("winget");
          Event op;
          op.kind = Event::Operation;
          op.progress = 1.0f;
          op.text = "Updating " + target.name + " with " + mgr.name + "…";
          post(op);
          std::string error;
          bool ok = !mgr.path.empty() && manager_install(mgr, pkg_id, true, &error);
          Event op_done;
          op_done.kind = Event::Operation;
          op_done.progress = 0.0f;
          post(op_done);
          if (ok) {
            e.state = UpdateState::Done;
            e.text = "Updated with " + mgr.name + ".";
            e.history_success = true;
            ++opened;
          } else {
            e.state = UpdateState::Failed;
            e.text = error.empty() ? "Manager update failed" : error;
            e.history_success = false;
            ++failed;
          }
        } else if (settings.auto_update_all && !target.installer_url.empty()) {
          // Install automatically: download the official installer from the
          // vendor and launch it. Progress + outcome are reported honestly;
          // a failed download is a failure, never a fake success.
          Event dl;
          dl.kind = Event::AppState;
          dl.app_id = target.id;
          dl.state = UpdateState::Downloading;
          dl.progress = 0.05f;
          post(dl);
          std::string dir = platform::data_dir() + "/downloads";
          platform::ensure_dir(dir);
          std::string ext = ".bin";
#if defined(_WIN32)
          ext = ".exe";
#elif defined(__APPLE__)
          ext = ".dmg";
#else
          ext = ".deb";
#endif
          if (target.installer_url.find(".msi") != std::string::npos) ext = ".msi";
          if (target.installer_url.find(".pkg") != std::string::npos) ext = ".pkg";
          std::string safe = target.name;
          for (auto& ch : safe)
            if (!std::isalnum((unsigned char)ch)) ch = '-';
          std::string dest = dir + "/" + safe + "-" + target.latest_version + ext;
          bool downloaded = net::download(target.installer_url, dest, 180000);
          if (!downloaded) {
            e.state = UpdateState::Failed;
            e.text = "Could not download the official " + target.channel + " installer.";
            e.history_success = false;
            ++failed;
          } else {
            Event ins;
            ins.kind = Event::AppState;
            ins.app_id = target.id;
            ins.state = UpdateState::Installing;
            ins.progress = 0.9f;
            post(ins);
            if (platform::launch_installer(dest)) {
              e.state = UpdateState::OpenedExternal;
              e.text = "Downloaded and launched the official " + target.channel +
                       " installer.";
              e.history_success = true;
              ++opened;
            } else {
              e.state = UpdateState::Failed;
              e.text = "Installer downloaded but could not be launched: " + dest;
              e.history_success = false;
              ++failed;
            }
          }
        } else if (target.update_url.empty()) {
          e.state = UpdateState::Failed;
          e.text = "No official download link is known for this app yet.";
          e.history_success = false;
          ++failed;
        } else if (platform::open_url(target.update_url)) {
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
        notify(settings.auto_update_all
                   ? (opened == 1 ? "Official installer launched"
                                  : std::to_string(opened) + " official installers launched")
                   : (opened == 1 ? "Official download page opened"
                                  : std::to_string(opened) + " official download pages opened"));
      save_state();
      break;
    }
    case JobType::ProbeManagers: {
      auto managers = manager_catalog();
      for (auto& m : managers) {
        if (cancel_requested_.load()) break;
        m.enabled = settings.manager_enabled(m.id);
        probe_manager(&m);
      }
      {
        std::lock_guard<std::mutex> lk(event_mutex_);
        pending_managers_ = managers;
        has_pending_managers_ = true;
      }
      Event e;
      e.kind = Event::Managers;
      post(e);
      break;
    }

    case JobType::CheckManager: {
      // Per-source check: probe + outdated for one manager, then full scan
      // merge is overkill; refresh managers list and toast the count.
      auto managers = manager_catalog();
      for (auto& m : managers) {
        m.enabled = settings.manager_enabled(m.id);
        if (m.id == job.app_id) {
          probe_manager(&m);
          if (m.state == ManagerState::Ready && m.id != "installer") {
            std::vector<ManagerPackage> pkgs;
            std::string error;
            if (manager_outdated(m, &pkgs, &error))
              m.package_count = int(pkgs.size());
            else {
              m.state = ManagerState::Failed;
              m.error = error;
            }
          }
        } else {
          // Keep existing state where we have it.
          AppSnapshot cur = snapshot();
          for (const auto& old : cur.managers)
            if (old.id == m.id) { m = old; m.enabled = settings.manager_enabled(m.id); }
        }
      }
      {
        std::lock_guard<std::mutex> lk(event_mutex_);
        pending_managers_ = managers;
        has_pending_managers_ = true;
      }
      Event e;
      e.kind = Event::Managers;
      post(e);
      break;
    }

    case JobType::Discover: {
      uint64_t gen = discover_gen_.load();
      std::vector<ManagerPackage> results;
      auto managers = manager_catalog();
      for (auto& m : managers) {
        if (cancel_requested_.load() || discover_gen_.load() != gen) break;
        m.enabled = settings.manager_enabled(m.id);
        if (!m.enabled || m.id == "installer") continue;
        probe_manager(&m);
        if (m.state != ManagerState::Ready) continue;
        std::vector<ManagerPackage> pkgs;
        std::string error;
        if (manager_search(m, job.app_id, &pkgs, &error)) {
          for (auto& pkg : pkgs) {
            pkg.manager_id = m.id;
            results.push_back(pkg);
          }
        }
        if (results.size() >= 120) break;
      }
      if (discover_gen_.load() == gen) {
        std::lock_guard<std::mutex> lk(event_mutex_);
        pending_discover_ = results;
        pending_discover_query_ = job.app_id;
        has_pending_discover_ = true;
      }
      Event e;
      e.kind = Event::Discover;
      post(e);
      break;
    }

    case JobType::InstallPackage: {
      size_t nl = job.app_id.find('\n');
      std::string manager_id = job.app_id.substr(0, nl);
      std::string package_id = nl == std::string::npos ? "" : job.app_id.substr(nl + 1);
      PackageManager mgr;
      mgr.id = manager_id;
      mgr.name = manager_id;
      for (const auto& c : manager_catalog())
        if (c.id == manager_id) mgr.name = c.name;
      mgr.path = platform::find_executable(manager_id == "msstore" ? "winget" : manager_id);
      Event op;
      op.kind = Event::Operation;
      op.progress = 1.0f;
      op.text = "Installing " + job.extra + " with " + mgr.name + "…";
      post(op);
      std::string error;
      bool ok = !mgr.path.empty() && manager_install(mgr, package_id, false, &error);
      Event op_done;
      op_done.kind = Event::Operation;
      op_done.progress = 0.0f;
      post(op_done);
      {
        std::lock_guard<std::mutex> lk(state_mutex_);
        HistoryEntry h;
        h.when = std::time(nullptr);
        h.app_id = "mgr:" + manager_id + ":" + package_id;
        h.app_name = job.extra;
        h.success = ok;
        h.note = ok ? "Installed with " + mgr.name : error;
        snap_.history.insert(snap_.history.begin(), h);
      }
      revision_.fetch_add(1);
      notify(ok ? "Installed " + job.extra
                : "Install failed: " + job.extra + " — " + error);
      save_state();
      break;
    }

    case JobType::ExportBundle: {
      AppSnapshot cur = snapshot();
      std::vector<ManagerPackage> pkgs;
      for (const auto& a : cur.apps) {
        if (a.source.empty()) continue;
        ManagerPackage p;
        p.manager_id = a.source;
        p.id = a.id.substr(4 + a.source.size() + 1);
        p.name = a.name;
        p.installed_version = a.installed_version;
        pkgs.push_back(p);
      }
      // Also include manager-known packages from a fresh outdated pass is
      // overkill; bundle = currently known manager packages.
      std::string path = platform::config_dir() + "/newleaf-bundle.json";
      bool ok = platform::write_file(path, bundle_export(pkgs));
      notify(ok ? "Bundle exported (" + std::to_string(pkgs.size()) +
                      " packages) to " + path
                : "Bundle export failed");
      break;
    }

    case JobType::ImportBundle: {
      std::string path = platform::config_dir() + "/newleaf-bundle.json";
      std::string json;
      std::vector<ManagerPackage> pkgs;
      std::string error;
      if (!platform::read_file(path, &json) || !bundle_import(json, &pkgs, &error)) {
        notify("Bundle import failed: " +
               (error.empty() ? std::string("no bundle file at ") + path : error));
        break;
      }
      int installed = 0, failed = 0;
      for (const auto& pkg : pkgs) {
        if (cancel_requested_.load()) break;
        if (!settings.manager_enabled(pkg.manager_id)) continue;
        PackageManager mgr;
        mgr.id = pkg.manager_id;
        mgr.name = pkg.manager_id;
        mgr.path = platform::find_executable(pkg.manager_id == "msstore" ? "winget"
                                                                         : pkg.manager_id);
        Event op;
        op.kind = Event::Operation;
        op.progress = 1.0f;
        op.text = "Installing " + pkg.name + " from bundle…";
        post(op);
        std::string err;
        if (!mgr.path.empty() && manager_install(mgr, pkg.id, false, &err))
          ++installed;
        else
          ++failed;
      }
      Event op_done;
      op_done.kind = Event::Operation;
      op_done.progress = 0.0f;
      post(op_done);
      notify("Bundle import finished: " + std::to_string(installed) + " installed, " +
             std::to_string(failed) + " failed");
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
    loaded.sort_mode = clamp_int(int(extract_int(s, "sort_mode", 0)), 0, 4);
    loaded.disabled_managers = extract_string(s, "disabled_managers");
    loaded.notify_summary = extract_bool(s, "notify_summary", loaded.notify_summary);
    loaded.notify_updates = extract_bool(s, "notify_updates", loaded.notify_updates);
    loaded.notify_silent_running =
        extract_bool(s, "notify_silent_running", loaded.notify_silent_running);
    loaded.notify_failure = extract_bool(s, "notify_failure", loaded.notify_failure);
    loaded.notify_success = extract_bool(s, "notify_success", loaded.notify_success);
    loaded.notify_sticky = extract_bool(s, "notify_sticky", loaded.notify_sticky);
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
    << "  \"sort_mode\": " << settings.sort_mode << ",\n"
    << "  \"disabled_managers\": \"" << json_escape(settings.disabled_managers) << "\",\n"
    << "  \"notify_summary\": " << (settings.notify_summary ? "true" : "false") << ",\n"
    << "  \"notify_updates\": " << (settings.notify_updates ? "true" : "false") << ",\n"
    << "  \"notify_silent_running\": " << (settings.notify_silent_running ? "true" : "false")
    << ",\n"
    << "  \"notify_failure\": " << (settings.notify_failure ? "true" : "false") << ",\n"
    << "  \"notify_success\": " << (settings.notify_success ? "true" : "false") << ",\n"
    << "  \"notify_sticky\": " << (settings.notify_sticky ? "true" : "false") << ",\n"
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
