// NewLeaf — the four primary screens. Each view is a pure draw + hit-test pass:
// it takes a content rect plus a small persistent state struct, draws itself,
// and returns any action the user triggered. This keeps rendering deterministic
// and easy to reason about.
#pragma once

#include "app/Model.h"
#include "gfx/Canvas.h"
#include "ui/Chrome.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

#include <string>
#include <vector>

namespace nl {

struct UpdateListState {
  float scroll = 0.0f;
  int hover_row = -1;
  int hover_action = -1;
  int sort_mode = 0;  // mirrors Settings.sort_mode
  bool sort_open = false;
  float sort_anim = 0.0f;
  int filter = 0; // 0 all apps, 1 updates available, 2 ignored
  bool scrollbar_drag = false;
  bool sort_changed = false;  // App persists sort_mode when set
};

struct InstalledViewState {
  float scroll = 0.0f;
  int hover_row = -1;
  int hover_action = -1;
  int sort_mode = 0; // 0 name, 1 publisher, 2 size
  int filter_category = -1;
  int hover_filter = -1;
  bool scrollbar_drag = false;
};

struct HistoryViewState {
  float scroll = 0.0f;
  int hover_row = -1;
  bool confirm_clear = false;
  bool scrollbar_drag = false;
};

struct ManagersViewState {
  float scroll = 0.0f;
  std::string detail_id;  // manager detail popup
  bool scrollbar_drag = false;
};

struct DiscoverViewState {
  float scroll = 0.0f;
  bool scrollbar_drag = false;
};

struct SettingsViewState {
  float scroll = 0.0f;
  std::string query;
  bool search_focused = false;
  int hover_row = -1;
  int hover_control = -1;
  int hover_interval = -1;
  bool show_about = false;
  bool scrollbar_drag = false;
};

// Actions bubbled up from a view to the app shell.
enum class ViewAction {
  None,
  UpdateApp,
  UpdateAll,
  Scan,
  IgnoreToggle,
  OpenApp,
  OpenReleaseNotes,
  OpenDataFolder,
  ToggleManager,
  CheckManager,
  ManagerDocs,
  InstallPackage,
  ExportBundle,
  ImportBundle,
  OpenManagers,
  ClearHistory,
  Navigate,
};

// A clickable region registered by a view during drawing. The shell resolves
// these against the pointer every frame, which keeps hit-testing perfectly in
// sync with what is actually on screen.
enum class HotKind {
  UpdateAll,
  Rescan,
  SortUpdates,
  FilterTab,
  SortInstalled,
  CategoryChip,
  RowUpdate,
  RowIgnore,
  IntervalChoice,
  ClearHistory,
  ReleaseNotes,
};

struct Hotspot {
  Rect rect;
  HotKind kind;
  int index = -1;       // tab/category/sort index
  std::string app_id;   // for row actions
};

// Hotspots collected during a draw pass.
struct HotList {
  std::vector<Hotspot> items;
  void add(const Rect& r, HotKind k, int idx = -1, const std::string& id = std::string()) {
    if (r.w > 0 && r.h > 0) items.push_back({r, k, idx, id});
  }
  void clear() { items.clear(); }
};

// Pointer state for one frame, in logical coordinates.
struct InputState {
  Vec2 mouse;
  bool clicked = false;   // left button pressed this frame
  bool down = false;      // left button held
  float wheel = 0.0f;
  bool hovered(const Rect& r) const { return r.w > 0 && r.h > 0 && r.contains(mouse); }
};

// Drag-to-scroll support shared by the four scrollable views. Mutates scroll
// and dragging; call before clamping and after computing content height.
inline void apply_scrollbar_drag(float& scroll, bool& dragging, const Rect& track,
                                 float content_h, float view_h, const InputState& input) {
  if (content_h <= view_h + 1.0f) { dragging = false; return; }
  const float thumbH = std::max(32.0f, view_h * (view_h / content_h));
  const float maxScroll = content_h - view_h;
  const Rect strip(track.right() - 12, track.y, 12, track.h);  // generous hit area
  auto scrollTo = [&](float mouseY) {
    float f = (mouseY - track.y - thumbH * 0.5f) / std::max(1.0f, view_h - thumbH);
    scroll = clampf(f * maxScroll, 0.0f, maxScroll);
  };
  if (input.clicked && input.hovered(strip)) {
    // Clicking anywhere in the strip jumps the thumb to the pointer.
    dragging = true;
    scrollTo(input.mouse.y);
  }
  if (dragging && input.down) scrollTo(input.mouse.y);
  if (!input.down) dragging = false;
}

struct ViewResult {
  ViewAction action = ViewAction::None;
  std::string app_id;
  std::string extra;  // package name / manager id payload
  Screen navigate_to = Screen::Updates;
  float content_height = 0.0f;
  Rect scrollbar;
  Rect scroll_track;
  bool scroll_changed = false;
};

// --- Updates dashboard ------------------------------------------------------
ViewResult draw_updates_view(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& content,
                             const AppSnapshot& snap, UpdateListState& state, const std::string& search,
                             float dt, InputState& input);

// --- Installed apps ---------------------------------------------------------
ViewResult draw_installed_view(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& content,
                               const AppSnapshot& snap, InstalledViewState& state, const std::string& search,
                               float dt, InputState& input);

// --- History ----------------------------------------------------------------
ViewResult draw_history_view(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& content,
                             const AppSnapshot& snap, HistoryViewState& state, InputState& input);

// --- Package managers -------------------------------------------------------
ViewResult draw_managers_view(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& content,
                              const AppSnapshot& snap, ManagersViewState& state, InputState& input);

// --- Discover ---------------------------------------------------------------
ViewResult draw_discover_view(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& content,
                              const AppSnapshot& snap, DiscoverViewState& state,
                              const std::string& search, InputState& input);

// --- Settings ---------------------------------------------------------------
ViewResult draw_settings_view(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& content,
                              Settings& settings, ThemeMode& mode, SettingsViewState& state,
                              const AppSnapshot& snap, InputState& input);

} // namespace nl
