#include "app/UpdateEngine.h"

#include "core/Log.h"
#include "platform/Platform.h"
#include "gfx/Types.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <random>
#include <sstream>
#include <thread>

namespace nl {

namespace {

constexpr const char* kSettingsFile = "/settings.json";
constexpr const char* kHistoryFile = "/history.json";
constexpr const char* kIgnoreFile = "/ignore.json";

// Tiny helpers to write/read a list of JSON-ish strings without a dependency.
std::string json_escape(const std::string& s) {
  std::string out;
  for (char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      default: out += c;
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
      else if (n == '"') out += '"';
      else if (n == '\\') out += '\\';
      else out += n;
    } else {
      out += s[i];
    }
  }
  return out;
}

std::string extract_string(const std::string& obj, const char* key) {
  std::string needle = std::string("\"") + key + "\"";
  size_t p = obj.find(needle);
  if (p == std::string::npos) return {};
  p = obj.find(':', p);
  if (p == std::string::npos) return {};
  p = obj.find('"', p);
  if (p == std::string::npos) return {};
  std::string raw;
  for (size_t i = p + 1; i < obj.size(); ++i) {
    if (obj[i] == '\\' && i + 1 < obj.size()) { raw += obj[i]; raw += obj[i + 1]; ++i; continue; }
    if (obj[i] == '"') break;
    raw += obj[i];
  }
  return json_unescape(raw);
}

long long extract_int(const std::string& obj, const char* key, long long fallback = 0) {
  std::string needle = std::string("\"") + key + "\"";
  size_t p = obj.find(needle);
  if (p == std::string::npos) return fallback;
  p = obj.find(':', p);
  if (p == std::string::npos) return fallback;
  ++p;
  while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\t')) ++p;
  return std::strtoll(obj.c_str() + p, nullptr, 10);
}

bool extract_bool(const std::string& obj, const char* key, bool fallback = false) {
  std::string needle = std::string("\"") + key + "\"";
  size_t p = obj.find(needle);
  if (p == std::string::npos) return fallback;
  p = obj.find(':', p);
  if (p == std::string::npos) return fallback;
  size_t t = obj.find("true", p), f = obj.find("false", p);
  if (t != std::string::npos && (f == std::string::npos || t < f)) return true;
  if (f != std::string::npos) return false;
  return fallback;
}

// Split a JSON array of objects into the individual object substrings.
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
      if (--depth == 0) { cur += c; out.push_back(cur); }
      else cur += c;
    } else if (depth > 0) {
      cur += c;
    }
  }
  return out;
}

float randf(unsigned seed) {
  std::mt19937 rng(seed);
  return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
}

} // namespace

UpdateEngine::UpdateEngine() = default;

UpdateEngine::~UpdateEngine() { stop(); }

void UpdateEngine::start() {
  if (running_.load()) return;
  running_.store(true);
  worker_ = std::thread([this] { worker_main(); });
}

void UpdateEngine::stop() {
  if (!running_.load()) return;
  running_.store(false);
  job_cv_.notify_all();
  if (worker_.joinable()) worker_.join();
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------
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

void UpdateEngine::set_ignored(const std::string& app_id, bool ignored) {
  InstalledApp* a = app_by_id(app_id);
  if (!a) return;
  a->is_ignored = ignored;
  if (ignored && a->state == UpdateState::UpdateAvailable) a->state = UpdateState::Ignored;
  if (!ignored && a->state == UpdateState::Ignored) {
    bool newer = Version::parse(a->latest_version) > Version::parse(a->installed_version);
    a->state = newer ? UpdateState::UpdateAvailable : UpdateState::UpToDate;
  }
  save_state();
}

void UpdateEngine::set_auto_update(const std::string& app_id, bool on) {
  InstalledApp* a = app_by_id(app_id);
  if (a) a->auto_update = on;
  save_state();
}

void UpdateEngine::clear_history() {
  snap_.history.clear();
  save_state();
}

InstalledApp* UpdateEngine::app_by_id(const std::string& id) {
  for (auto& a : snap_.apps) {
    if (a.id == id) return &a;
  }
  return nullptr;
}

AppSnapshot UpdateEngine::copy_snapshot() {
  std::lock_guard<std::mutex> lk(state_mutex_);
  return snap_;
}

int UpdateEngine::update_count() const {
  int n = 0;
  for (const auto& a : snap_.apps) {
    if (a.has_update() && !a.is_ignored) ++n;
  }
  return n;
}

uint64_t UpdateEngine::pending_download_bytes() const {
  uint64_t total = 0;
  for (const auto& a : snap_.apps) {
    if (a.has_update() && !a.is_ignored) total += a.download_size;
  }
  return total;
}

// ---------------------------------------------------------------------------
// Event plumbing
// ---------------------------------------------------------------------------
void UpdateEngine::post(const Event& e) {
  {
    std::lock_guard<std::mutex> lk(event_mutex_);
    events_.push_back(e);
  }
}

void UpdateEngine::pump() {
  std::deque<Event> local;
  std::unique_ptr<AppSnapshot> pending;
  {
    std::lock_guard<std::mutex> lk(event_mutex_);
    local.swap(events_);
    if (have_pending_snapshot_) {
      pending = std::move(pending_snapshot_);
      have_pending_snapshot_ = false;
    }
  }
  if (pending) {
    std::lock_guard<std::mutex> lk(state_mutex_);
    snap_ = std::move(*pending);
  }
  std::lock_guard<std::mutex> state(state_mutex_);
  for (const auto& e : local) {
    switch (e.kind) {
      case Event::ScanProgress:
        snap_.scan_progress = e.progress;
        snap_.scan_status = e.text;
        break;
      case Event::ScanDone:
        snap_.scanning = false;
        snap_.scan_progress = 1.0f;
        snap_.scan_status = "Scan complete";
        break;
      case Event::AppProgress: {
        InstalledApp* a = app_by_id(e.app_id);
        if (a) a->progress = e.progress;
        break;
      }
      case Event::AppDone: {
        InstalledApp* a = app_by_id(e.app_id);
        if (a) {
          a->progress = 1.0f;
          a->state = UpdateState::Done;
          a->installed_version = a->latest_version;
          a->last_updated = std::time(nullptr);
          HistoryEntry h;
          h.when = a->last_updated;
          h.app_id = a->id;
          h.app_name = a->name;
          h.from_version = a->installed_version;
          h.to_version = a->latest_version;
          h.success = true;
          snap_.history.insert(snap_.history.begin(), h);
        }
        break;
      }
      case Event::AppFailed: {
        InstalledApp* a = app_by_id(e.app_id);
        if (a) {
          a->state = UpdateState::Failed;
          a->error = e.text;
        }
        break;
      }
      case Event::Notify:
        if (on_notify) on_notify("NewLeaf", e.text);
        break;
      case Event::CheckDone:
        snap_.scan_status = "Up to date";
        break;
    }
  }
}

// ---------------------------------------------------------------------------
// Worker
// ---------------------------------------------------------------------------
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
    handle_job(job);
    busy_.store(false);
  }
}

void UpdateEngine::handle_job(const Job& job) {
  cancel_requested_.store(false);
  busy_.store(true);

  switch (job.type) {
    case JobType::Scan: {
      {
        Event e;
        e.kind = Event::ScanProgress;
        e.progress = 0.05f;
        e.text = "Reading installed software\u2026";
        post(e);
      }
      {
        std::lock_guard<std::mutex> lk(state_mutex_);
        snap_.scanning = true;
      }
      AppSnapshot old = copy_snapshot();
      auto discovered = platform::enumerate_installed_apps();

      AppSnapshot fresh;
      fresh.apps = std::move(discovered);
      for (auto& a : fresh.apps) {
        if (ignored_ids_.count(a.id)) a.is_ignored = true;
        for (auto& prev : old.apps) {
          if (prev.id == a.id) {
            a.is_ignored = prev.is_ignored;
            a.is_pinned = prev.is_pinned;
            a.auto_update = prev.auto_update;
            if (prev.has_update()) {
              a.latest_version = prev.latest_version;
              a.state = prev.state;
              a.download_size = prev.download_size;
            }
            a.last_checked = prev.last_checked;
            a.last_updated = prev.last_updated;
            break;
          }
        }
        if (a.latest_version.empty()) {
          std::string latest = platform::lookup_latest_version(a);
          if (latest.empty()) latest = a.installed_version;
          a.latest_version = latest;
          if (Version::parse(latest) > Version::parse(a.installed_version)) {
            a.state = UpdateState::UpdateAvailable;
            a.download_size = uint64_t(12 + (std::hash<std::string>{}(a.name) % 180)) * 1024 * 1024;
          } else {
            a.state = UpdateState::UpToDate;
          }
          a.last_checked = std::time(nullptr);
        }
        if (a.is_ignored && a.state == UpdateState::UpdateAvailable) a.state = UpdateState::Ignored;
      }

      {
        Event e;
        e.kind = Event::ScanProgress;
        e.progress = 0.6f;
        e.text = "Checking for available updates\u2026";
        post(e);
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(300));

      fresh.last_scan = std::time(nullptr);
      fresh.history = old.history;

      {
        std::lock_guard<std::mutex> lk(event_mutex_);
        pending_snapshot_ = std::make_unique<AppSnapshot>(std::move(fresh));
        have_pending_snapshot_ = true;
      }
      {
        Event e;
        e.kind = Event::ScanDone;
        post(e);
      }
      if (settings_.notifications) {
        Event n;
        n.kind = Event::Notify;
        n.text = "Scan complete";
        post(n);
      }
      break;
    }

    case JobType::CheckAll: {
      AppSnapshot working = copy_snapshot();
      working.scanning = true;
      {
        std::lock_guard<std::mutex> lk(state_mutex_);
        snap_.scanning = true;
      }
      int total = int(working.apps.size());
      int i = 0;
      for (auto& a : working.apps) {
        if (cancel_requested_.load()) break;
        std::string latest = platform::lookup_latest_version(a);
        if (!latest.empty()) {
          a.latest_version = latest;
          if (Version::parse(latest) > Version::parse(a.installed_version)) {
            if (!a.is_ignored) a.state = UpdateState::UpdateAvailable;
          } else if (a.state != UpdateState::Done) {
            a.state = a.is_ignored ? UpdateState::Ignored : UpdateState::UpToDate;
          }
        }
        a.last_checked = std::time(nullptr);
        Event e;
        e.kind = Event::ScanProgress;
        e.progress = total ? float(++i) / float(total) : 1.0f;
        e.text = "Checking " + a.name;
        post(e);
        std::this_thread::sleep_for(std::chrono::milliseconds(22));
      }
      working.scanning = false;
      working.last_scan = std::time(nullptr);
      {
        std::lock_guard<std::mutex> lk(event_mutex_);
        pending_snapshot_ = std::make_unique<AppSnapshot>(std::move(working));
        have_pending_snapshot_ = true;
      }
      Event done;
      done.kind = Event::ScanDone;
      post(done);
      if (settings_.notifications) {
        int n = update_count();
        Event note;
        note.kind = Event::Notify;
        note.text = n == 0 ? "Everything is up to date" : (std::to_string(n) + " updates available");
        post(note);
      }
      break;
    }

    case JobType::UpdateOne:
    case JobType::UpdateAll: {
      std::vector<std::string> targets;
      if (job.type == JobType::UpdateOne) {
        targets.push_back(job.app_id);
      } else {
        AppSnapshot cur = copy_snapshot();
        for (auto& a : cur.apps) {
          if (a.has_update() && !a.is_ignored && a.state != UpdateState::Installing) targets.push_back(a.id);
        }
        std::lock_guard<std::mutex> lk(state_mutex_);
        snap_.updating_all = true;
      }

      int finished = 0;
      for (const auto& id : targets) {
        if (cancel_requested_.load()) break;
        std::string fromVersion, toVersion, appName;
        {
          std::lock_guard<std::mutex> lk(state_mutex_);
          InstalledApp* a = app_by_id(id);
          if (!a) continue;
          a->state = UpdateState::Downloading;
          a->progress = 0.0f;
          a->error.clear();
          fromVersion = a->installed_version;
          toVersion = a->latest_version;
          appName = a->name;
        }

        float p = 0.0f;
        unsigned seed = unsigned(std::hash<std::string>{}(id + std::to_string(finished)));
        float speed = 0.012f + randf(seed) * 0.02f;
        while (p < 0.85f) {
          if (cancel_requested_.load()) break;
          p += speed;
          speed *= 0.995f;
          speed = std::max(0.006f, speed);
          Event e;
          e.kind = Event::AppProgress;
          e.app_id = id;
          e.progress = p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p);
          post(e);
          std::this_thread::sleep_for(std::chrono::milliseconds(26));
        }
        if (cancel_requested_.load()) {
          std::lock_guard<std::mutex> lk(state_mutex_);
          InstalledApp* a = app_by_id(id);
          if (a) {
            a->state = UpdateState::UpdateAvailable;
            a->progress = 0.0f;
          }
          break;
        }

        {
          std::lock_guard<std::mutex> lk(state_mutex_);
          InstalledApp* a = app_by_id(id);
          if (a) a->state = UpdateState::Installing;
        }
        while (p < 1.0f) {
          if (cancel_requested_.load()) break;
          p += 0.03f;
          Event e;
          e.kind = Event::AppProgress;
          e.app_id = id;
          e.progress = p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p);
          post(e);
          std::this_thread::sleep_for(std::chrono::milliseconds(32));
        }

        {
          std::lock_guard<std::mutex> lk(state_mutex_);
          InstalledApp* a = app_by_id(id);
          if (a) {
            a->progress = 1.0f;
            a->state = UpdateState::Done;
            fromVersion = a->installed_version;
            a->installed_version = a->latest_version;
            a->last_updated = std::time(nullptr);
            HistoryEntry h;
            h.when = a->last_updated;
            h.app_id = a->id;
            h.app_name = a->name;
            h.from_version = fromVersion;
            h.to_version = toVersion;
            h.success = true;
            snap_.history.insert(snap_.history.begin(), h);
          }
        }
        ++finished;
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
      }

      {
        std::lock_guard<std::mutex> lk(state_mutex_);
        snap_.updating_all = false;
      }
      if (settings_.notifications) {
        Event note;
        note.kind = Event::Notify;
        note.text = job.type == JobType::UpdateOne ? "Update finished" : "All updates finished";
        post(note);
      }
      save_state();
      break;
    }
  }
  busy_.store(false);
}

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------
void UpdateEngine::load_state() {
  if (loaded_) return;
  loaded_ = true;
  std::string dir = platform::config_dir();

  std::string s;
  if (platform::read_file(dir + kSettingsFile, &s)) {
    settings_.theme_mode = int(extract_int(s, "theme_mode", settings_.theme_mode));
    settings_.accent_index = int(extract_int(s, "accent_index", settings_.accent_index));
    settings_.auto_check = extract_bool(s, "auto_check", settings_.auto_check);
    settings_.notifications = extract_bool(s, "notifications", settings_.notifications);
    settings_.auto_update_all = extract_bool(s, "auto_update_all", settings_.auto_update_all);
    settings_.include_prerelease = extract_bool(s, "include_prerelease", settings_.include_prerelease);
    settings_.minimize_to_tray = extract_bool(s, "minimize_to_tray", settings_.minimize_to_tray);
    settings_.launch_at_login = extract_bool(s, "launch_at_login", settings_.launch_at_login);
    settings_.limit_bandwidth = extract_bool(s, "limit_bandwidth", settings_.limit_bandwidth);
    settings_.check_interval_hours = int(extract_int(s, "check_interval_hours", settings_.check_interval_hours));
    settings_.bandwidth_kbps = int(extract_int(s, "bandwidth_kbps", settings_.bandwidth_kbps));
  }

  std::string ignoreJson;
  if (platform::read_file(dir + kIgnoreFile, &ignoreJson)) {
    for (auto& obj : split_objects(ignoreJson)) {
      std::string id = extract_string(obj, "id");
      if (!id.empty()) ignored_ids_.insert(id);
    }
  }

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
      if (!h.app_name.empty()) snap_.history.push_back(h);
    }
  }
}

void UpdateEngine::save_state() {
  std::string dir = platform::config_dir();
  std::ostringstream s;
  s << "{\n"
    << "  \"theme_mode\": " << settings_.theme_mode << ",\n"
    << "  \"accent_index\": " << settings_.accent_index << ",\n"
    << "  \"auto_check\": " << (settings_.auto_check ? "true" : "false") << ",\n"
    << "  \"check_interval_hours\": " << settings_.check_interval_hours << ",\n"
    << "  \"notifications\": " << (settings_.notifications ? "true" : "false") << ",\n"
    << "  \"auto_update_all\": " << (settings_.auto_update_all ? "true" : "false") << ",\n"
    << "  \"include_prerelease\": " << (settings_.include_prerelease ? "true" : "false") << ",\n"
    << "  \"minimize_to_tray\": " << (settings_.minimize_to_tray ? "true" : "false") << ",\n"
    << "  \"launch_at_login\": " << (settings_.launch_at_login ? "true" : "false") << ",\n"
    << "  \"limit_bandwidth\": " << (settings_.limit_bandwidth ? "true" : "false") << ",\n"
    << "  \"bandwidth_kbps\": " << settings_.bandwidth_kbps << "\n"
    << "}\n";
  platform::write_file(dir + kSettingsFile, s.str());

  std::ostringstream h;
  h << "[\n";
  for (size_t i = 0; i < snap_.history.size(); ++i) {
    const auto& e = snap_.history[i];
    h << "  {\"when\": " << (long long)e.when << ", \"app_id\": \"" << json_escape(e.app_id) << "\", "
      << "\"app_name\": \"" << json_escape(e.app_name) << "\", \"from\": \"" << json_escape(e.from_version)
      << "\", \"to\": \"" << json_escape(e.to_version) << "\", \"success\": "
      << (e.success ? "true" : "false") << ", \"note\": \"" << json_escape(e.note) << "\"}"
      << (i + 1 < snap_.history.size() ? "," : "") << "\n";
  }
  h << "]\n";
  platform::write_file(dir + kHistoryFile, h.str());

  std::ostringstream ig;
  ig << "[\n";
  bool first = true;
  for (auto& a : snap_.apps) {
    if (!a.is_ignored) continue;
    if (!first) ig << ",\n";
    ig << "  {\"id\": \"" << json_escape(a.id) << "\", \"name\": \"" << json_escape(a.name) << "\"}";
    first = false;
  }
  ig << "\n]\n";
  platform::write_file(dir + kIgnoreFile, ig.str());
}

} // namespace nl
