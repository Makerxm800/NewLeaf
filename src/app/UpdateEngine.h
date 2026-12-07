// NewLeaf — the update engine.
//
// Owns the app catalog and a single worker thread that performs scanning,
// version lookups and (simulated) downloads/installs. All state changes are
// funneled through a thread-safe queue that the UI drains each frame, so the
// UI never blocks and there are no data races on the model.
#pragma once

#include "app/Model.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <set>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace nl {

class UpdateEngine {
 public:
  UpdateEngine();
  ~UpdateEngine();

  // Starts the worker thread. Call once.
  void start();
  void stop();

  // --- Commands (thread-safe, queued to the worker) ----------------------
  void scan(bool full = false);
  void check_all();
  void update_app(const std::string& app_id);
  void update_all();
  void cancel(const std::string& app_id);
  void cancel_all();
  void set_ignored(const std::string& app_id, bool ignored);
  void set_auto_update(const std::string& app_id, bool on);
  void clear_history();

  // --- State access (UI thread only) -------------------------------------
  // Drops the lock and applies any queued worker events. Call once per frame.
  void pump();
  // The UI owns the state during the frame, so these do not lock. Call pump()
  // before touching them; the worker only writes snap_ under state_mutex_.
  const AppSnapshot& snapshot() const { return snap_; }
  AppSnapshot& mutable_snapshot() { return snap_; }
  Settings& mutable_settings() { return settings_; }
  Settings& settings() { return settings_; }
  const Settings& settings() const { return settings_; }
  bool is_busy() const { return busy_.load(); }

  // Thread-safe snapshot for rendering (worker may be mutating settings).
  AppSnapshot snapshot_copy() { return copy_snapshot(); }

  // Persist/load settings, ignore list and history.
  void load_state();
  void save_state();

  // Callback fired when a background job finishes (used for OS notifications).
  std::function<void(const std::string& title, const std::string& body)> on_notify;

  // Summary helpers.
  int update_count() const;
  uint64_t pending_download_bytes() const;

  enum class JobType { Scan, CheckAll, UpdateOne, UpdateAll };

  struct Job {
    JobType type;
    std::string app_id;
  };

 private:

  struct Event {
    enum Kind { ScanProgress, ScanDone, AppProgress, AppDone, AppFailed, CheckDone, Notify } kind;
    std::string app_id;
    float progress = 0.0f;
    std::string text;
  };

  void post(const Event& e);
  void worker_main();
  void handle_job(const Job& job);
  AppSnapshot copy_snapshot();
  InstalledApp* app_by_id(const std::string& id);

  AppSnapshot snap_;
  Settings settings_;
  bool loaded_ = false;

  std::thread worker_;
  std::atomic<bool> running_{false};
  std::atomic<bool> busy_{false};
  std::atomic<bool> cancel_requested_{false};

  std::deque<Job> jobs_;
  std::mutex job_mutex_;
  std::condition_variable job_cv_;

  std::mutex event_mutex_;
  std::deque<Event> events_;
  std::unique_ptr<AppSnapshot> pending_snapshot_;
  bool have_pending_snapshot_ = false;

  // Guards snap_ against concurrent access from the worker thread.
  std::mutex state_mutex_;
  // Ignore list survives rescans; ids only.
  std::set<std::string> ignored_ids_;
};

} // namespace nl
