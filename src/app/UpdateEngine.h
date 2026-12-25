// NewLeaf — the update engine.
//
// Owns the app catalog and a single worker thread that performs scanning and
// version lookups. NewLeaf does not silently download or install third-party
// software: when an update is known, it opens the vendor's official download
// page and records exactly that. It never fabricates a successful install.
//
// Threading: snapshot/settings access is mutex-guarded; worker results are
// applied on the UI thread through pump().
#pragma once

#include "app/Managers.h"
#include "app/Model.h"

#include <atomic>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace nl {

class UpdateEngine {
 public:
  UpdateEngine();
  ~UpdateEngine();

  void start();
  void stop();

  void scan(bool full = false);
  void check_all();
  void update_app(const std::string& app_id);
  void update_all();
  // Shell actions run on the worker: ShellExecute/xdg-open can block ~1s.
  void open_external(const std::string& target, bool is_url);
  void probe_managers();
  void check_manager(const std::string& manager_id);
  void discover_search(const std::string& query);
  void install_package(const std::string& manager_id, const std::string& package_id,
                       const std::string& name);
  void export_bundle();
  void import_bundle();
  void cancel_operation() { cancel_requested_.store(true); }
  int pending_jobs() const;
  uint64_t revision() const { return revision_.load(); }
  void cancel(const std::string& app_id);
  void cancel_all();
  void set_ignored(const std::string& app_id, bool ignored);
  void clear_history();

  void pump();
  AppSnapshot snapshot() const;
  void set_snapshot_for_test(AppSnapshot snap);
  Settings settings() const;
  void commit_settings(const Settings& settings);
  bool is_busy() const { return busy_.load(); }
  bool auto_check_due(time_t now) const;

  void set_persistence_enabled(bool enabled) { persistence_enabled_ = enabled; }
  bool persistence_enabled() const { return persistence_enabled_; }
  void load_state();
  void save_state();

  std::function<void(const std::string& title, const std::string& body)> on_notify;

  int update_count() const;
  uint64_t pending_download_bytes() const;

  enum class JobType { Scan, CheckAll, UpdateOne, UpdateAll, OpenExternal, ProbeManagers,
                       CheckManager, Discover, InstallPackage, ExportBundle, ImportBundle };
  struct Job {
    JobType type;
    std::string app_id;
    bool flag = false;  // OpenExternal: target is a URL
    std::string extra;  // InstallPackage: package name
  };

 private:
  struct Event {
    enum Kind { ScanProgress, ScanDone, AppState, Notify, Managers, Discover, Operation } kind;
    std::string app_id;
    float progress = 0.0f;
    std::string text;
    UpdateState state = UpdateState::Unknown;
    bool add_history = false;
    bool history_success = false;
  };

  void post(const Event& e);
  void load_state_inner();
  void save_state_inner();
  void worker_main();
  void handle_job(const Job& job);
  void refresh_app(InstalledApp& app, bool include_prerelease) const;
  bool enqueue(Job job);  // false when an identical job is queued/running
  void request_save();
  InstalledApp* app_by_id_locked(const std::string& id);

  mutable std::mutex state_mutex_;
  AppSnapshot snap_;
  Settings settings_;
  std::set<std::string> ignored_ids_;
  bool loaded_ = false;
  bool persistence_enabled_ = false;

  std::thread worker_;
  std::atomic<bool> running_{false};
  std::atomic<bool> busy_{false};
  std::atomic<int> running_type_{-1};
  std::atomic<bool> cancel_requested_{false};

  std::deque<Job> jobs_;
  std::atomic<uint64_t> revision_{0};
  std::atomic<bool> save_pending_{false};
  std::thread saver_;
  std::mutex save_mutex_;
  std::condition_variable save_cv_;
  std::mutex job_mutex_;
  std::condition_variable job_cv_;

  std::mutex event_mutex_;
  std::deque<Event> events_;
  std::unique_ptr<AppSnapshot> pending_snapshot_;
  std::vector<PackageManager> pending_managers_;
  bool has_pending_managers_ = false;
  std::vector<ManagerPackage> pending_discover_;
  std::string pending_discover_query_;
  bool has_pending_discover_ = false;
  std::atomic<uint64_t> discover_gen_{0};
};

}  // namespace nl
