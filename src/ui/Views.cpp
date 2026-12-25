#include "ui/Views.h"

#include "gfx/Font.h"
#include "app/Managers.h"
#include "platform/Platform.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace nl {

namespace {

bool matches_search(const InstalledApp& a, const std::string& q) {
  if (q.empty()) return true;
  std::string hay = a.name + " " + a.publisher + " " + category_name(a.category);
  std::string needle = q;
  for (auto& ch : hay) ch = char(tolower((unsigned char)ch));
  for (auto& ch : needle) ch = char(tolower((unsigned char)ch));
  return hay.find(needle) != std::string::npos;
}

// Draw a single app row inside a card. Returns the row height used.
struct RowLayout {
  Rect row;
  Rect tile;
  Rect primary_button;
  Rect ignore_button;
  Rect notes;
};

struct RowHit {
  bool primary = false;
  bool ignore = false;
};

// Shared row renderer used by the Updates and Installed screens.
float draw_app_row(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& area, const InstalledApp& a,
                   bool hover, bool primary_hover, bool ignore_hover, bool show_actions, bool compact,
                   RowHit* hit) {
  float h = compact ? 60.0f : 68.0f;
  Rect row = Rect(area.x, area.y, area.w, h);
  if (hover) {
    c->fill_round_rect(row.inset(0, 2), radius::lg, t.surface_hover.with_alpha(t.dark ? 0.6f : 0.7f));
  }

  // App icon tile.
  float tileSize = compact ? 36.0f : 40.0f;
  Rect tile(row.x + 14, row.cy() - tileSize * 0.5f, tileSize, tileSize);
  draw_app_icon(c, fonts, t, tile, a, tileSize * 0.26f);

  // Reserve room for the action cluster on the right.
  float actionsW = show_actions ? (compact ? 0.0f : 178.0f) : 0.0f;
  float textX = tile.right() + 14.0f;
  float textW = row.right() - actionsW + 16.0f - textX;
  if (textW < 60.0f) textW = 60.0f;

  auto line = [&](const std::string& s, float y, float hh, Color col, FontWeight w, float size, float extra = 0.0f) {
    c->draw_text_centered(fonts.pick(w), s, Rect(textX, y, textW - extra, hh), col, w, size, TextAlign::Left);
  };

  if (compact) {
    // Name on top, publisher beneath, version right-aligned.
    std::string ver = a.installed_version;
    Color vcol = t.text_tertiary;
    if (a.has_update()) {
      ver = a.installed_version + "  \u2192  " + a.latest_version;
      vcol = t.accent_text;
    } else if (a.state == UpdateState::Ignored) {
      ver = "ignored";
    } else if (a.state == UpdateState::Unknown) {
      ver = a.installed_version + "  \u00B7  no feed";
    } else if (a.state == UpdateState::OpenedExternal) {
      ver = "download opened";
      vcol = t.accent_text;
    }
    float vw = c->text_width(fonts.pick(FontWeight::Medium), ver, FontWeight::Medium, type::caption);
    c->draw_text_centered(fonts.pick(FontWeight::Medium), ver, Rect(row.right() - vw - 18, row.y, vw + 2, row.h),
                          vcol, FontWeight::Medium, type::caption, TextAlign::Left);
    line(a.name, row.y + 10, 22, t.text_primary, FontWeight::SemiBold, type::body, vw + 24);
    std::string meta = a.publisher.empty() ? category_name(a.category)
                                           : a.publisher + "  \u00B7  " + category_name(a.category);
    if (a.installed_size > 0) meta += "  \u00B7  " + format_bytes(a.installed_size);
    line(meta, row.y + 32, 18, t.text_secondary, FontWeight::Regular, type::caption, vw + 24);
  } else {
    // Three tidy lines: name / publisher / version transition.
    line(a.name, row.y + 8, 21, t.text_primary, FontWeight::SemiBold, type::body);
    std::string meta = a.publisher.empty() ? category_name(a.category)
                                           : a.publisher + "  \u00B7  " + category_name(a.category);
    line(meta, row.y + 28, 16, t.text_secondary, FontWeight::Regular, type::caption);

    Color vcol = t.text_secondary;
    std::string vtext;
    switch (a.state) {
      case UpdateState::UpdateAvailable:
        vtext = a.installed_version + "  \u2192  " + a.latest_version;
        if (!a.channel.empty() && a.channel != "Stable") vtext += "  (" + a.channel + ")";
        if (a.download_size > 0) vtext += "   \u00B7   " + format_bytes(a.download_size);
        vcol = t.text_secondary;
        break;
      case UpdateState::Downloading:
        vtext = "Downloading " + std::to_string(int(a.progress * 100)) + "%";
        vcol = t.accent_text;
        break;
      case UpdateState::Installing:
        vtext = "Installing " + std::to_string(int(a.progress * 100)) + "%";
        vcol = t.accent_text;
        break;
      case UpdateState::OpenedExternal:
        vtext = "Official download opened \u00B7 run the vendor installer, then scan again";
        vcol = t.accent_text;
        break;
      case UpdateState::Done:
        vtext = "Updated to " + a.installed_version;
        vcol = t.success;
        break;
      case UpdateState::Ignored:
        vtext = "Ignored \u00B7 " + a.installed_version;
        vcol = t.text_tertiary;
        break;
      case UpdateState::UpToDate:
        vtext = "Up to date \u00B7 " + a.installed_version;
        vcol = t.text_tertiary;
        break;
      case UpdateState::Failed:
        vtext = "Update failed" + (a.error.empty() ? "" : " \u00B7 " + a.error);
        vcol = t.danger;
        break;
      case UpdateState::Unknown:
        vtext = (a.installed_version.empty() || a.installed_version == "unknown"
                     ? std::string("Version unknown")
                     : "Version " + a.installed_version) +
                " \u00B7 " +
                (a.feed_note.empty() ? std::string("No official update feed for this app yet")
                                     : a.feed_note);
        vcol = t.text_secondary;
        break;
    }
    line(vtext, row.y + 45, 16, vcol, FontWeight::Regular, type::micro);
    if (a.state == UpdateState::Downloading || a.state == UpdateState::Installing) {
      Rect prog(textX, row.y + 62, std::min(210.0f, textW - 20), 3);
      draw_progress(c, t, prog, a.progress, t.accent);
    }
  }

  if (show_actions && !compact) {
    float cy = row.cy();
    float clusterRight = row.right() - 16.0f;
    if (a.state == UpdateState::Downloading || a.state == UpdateState::Installing) {
      Rect btn(clusterRight - 118, cy - 16, 118, 32);
      c->fill_round_rect(btn, radius::lg, t.surface_sunken);
      c->fill_ring(btn.x + 20, cy, 7.0f, 2.0f, t.hairline_strong);
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), std::to_string(int(a.progress * 100)) + "%",
                            Rect(btn.x + 34, btn.y, btn.w - 40, btn.h), t.text_secondary, FontWeight::SemiBold,
                            type::micro, TextAlign::Left);
    } else if (a.state == UpdateState::OpenedExternal) {
      Rect btn(clusterRight - 132, cy - 16, 132, 32);
      c->fill_round_rect(btn, radius::lg, t.accent_soft);
      draw_icon(c, Icon::External, Rect(btn.x + 12, cy - 7, 14, 14), t.accent_text, 1.9f);
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), "Opened",
                            Rect(btn.x + 32, btn.y, btn.w - 36, btn.h), t.accent_text, FontWeight::SemiBold,
                            type::micro, TextAlign::Left);
    } else if (a.state == UpdateState::Done) {
      Rect btn(clusterRight - 118, cy - 16, 118, 32);
      c->fill_round_rect(btn, radius::lg, t.success_soft);
      draw_icon(c, Icon::Check, Rect(btn.x + 14, cy - 7, 14, 14), t.success, 2.0f);
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), "Updated",
                            Rect(btn.x + 34, btn.y, btn.w - 38, btn.h), t.success, FontWeight::SemiBold,
                            type::micro, TextAlign::Left);
    } else if (a.is_ignored || a.state == UpdateState::Ignored) {
      Rect btn(clusterRight - 118, cy - 17, 118, 34);
      draw_button(c, fonts, t, btn, "Restore", ButtonStyle::Secondary, primary_hover, false, Icon::Refresh,
                  true, true, radius::lg);
    } else if (a.state == UpdateState::UpToDate) {
      Rect btn(clusterRight - 118, cy - 16, 118, 32);
      c->fill_round_rect(btn, radius::lg, t.success_soft);
      draw_icon(c, Icon::Check, Rect(btn.x + 14, cy - 7, 14, 14), t.success, 2.0f);
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), "Up to date",
                            Rect(btn.x + 34, btn.y, btn.w - 38, btn.h), t.success, FontWeight::SemiBold,
                            type::micro, TextAlign::Left);
    } else if (a.state == UpdateState::Unknown) {
      Rect btn(clusterRight - 118, cy - 16, 118, 32);
      c->fill_round_rect(btn, radius::lg, t.surface_sunken);
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), "Unknown", btn, t.text_tertiary,
                            FontWeight::SemiBold, type::micro, TextAlign::Center);
    } else {
      Rect btn(clusterRight - 148, cy - 17, 118, 34);
      draw_button(c, fonts, t, btn, a.state == UpdateState::Failed ? "Retry" : "Get update",
                  ButtonStyle::Primary, primary_hover, false, Icon::Download, true, true, radius::lg);
      Rect ig(clusterRight - 28, cy - 14, 28, 28);
      if (ignore_hover) c->fill_round_rect(ig, 9, t.danger_soft);
      draw_icon(c, Icon::X, Rect(ig.x + 8, ig.y + 8, 12, 12), ignore_hover ? t.danger : t.text_secondary, 2.0f);
    }
  }

  // Hairline divider between rows, inset to align with the text column.
  c->fill_rect(Rect(row.x + 70, row.bottom() - 1, row.w - 84, 1), t.hairline.with_alpha(0.45f));
  if (hit) {
    hit->primary = show_actions && !compact;
    hit->ignore = show_actions && !compact;
  }
  return h;
}

void draw_scrollbar(Canvas* c, const Theme& t, const Rect& track, float content_h, float view_h, float scroll) {
  if (content_h <= view_h + 1.0f) return;
  float thumbH = std::max(32.0f, track.h * (view_h / content_h));
  float maxScroll = content_h - view_h;
  float frac = maxScroll > 0 ? scroll / maxScroll : 0.0f;
  float thumbY = track.y + (track.h - thumbH) * frac;
  c->fill_round_rect(Rect(track.right() - 6, thumbY, 5, thumbH), 2.5f, t.text_secondary.with_alpha(t.dark ? 0.75f : 0.45f));
}

} // namespace


// ---------------------------------------------------------------------------
// Updates dashboard
// ---------------------------------------------------------------------------
ViewResult draw_updates_view(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& content,
                             const AppSnapshot& snap, UpdateListState& state, const std::string& search,
                             float dt, InputState& input) {
  ViewResult R;
  c->push_clip(content);

  bool clicked = input.clicked;
  auto click_in = [&](const Rect& r) { return clicked && input.hovered(r); };

  int available = 0;
  int unknown = 0;
  int upToDate = 0;
  std::vector<const InstalledApp*> visible;
  std::vector<const InstalledApp*> ignored;
  for (const auto& a : snap.apps) {
    if (a.is_ignored) ignored.push_back(&a);
    else if (a.actionable()) ++available;
    if (!a.is_ignored && a.state == UpdateState::Unknown) ++unknown;
    if (!a.is_ignored && a.state == UpdateState::UpToDate) ++upToDate;
  }
  for (const auto& a : snap.apps) {
    if (!matches_search(a, search)) continue;
    if (state.filter == 2 && !a.is_ignored) continue;
    if (state.filter == 1 && !a.actionable()) continue;
    if (state.filter == 0 && a.is_ignored) continue;
    visible.push_back(&a);
  }
  auto status_rank = [](const InstalledApp* a) {
    if (a->actionable()) return 0;
    if (a->state == UpdateState::Downloading || a->state == UpdateState::Installing) return 0;
    if (a->state == UpdateState::UpToDate || a->state == UpdateState::Done) return 1;
    if (a->state == UpdateState::OpenedExternal) return 1;
    return 2;  // unknown last, still listed with its reason
  };
  std::sort(visible.begin(), visible.end(), [&](const InstalledApp* a, const InstalledApp* b) {
    switch (state.sort_mode) {
      case 1: return a->name < b->name;
      case 2: return a->name > b->name;
      case 3: {
        Version va = Version::parse(a->installed_version);
        Version vb = Version::parse(b->installed_version);
        if (va != vb) return vb < va;
        return a->name < b->name;
      }
      case 4:
        if (a->last_checked != b->last_checked) return a->last_checked > b->last_checked;
        return a->name < b->name;
      default: {
        int ra = status_rank(a), rb = status_rank(b);
        if (ra != rb) return ra < rb;
        return a->name < b->name;
      }
    }
  });

  float x = content.x + 28;
  float w = content.w - 56 - 12;
  float y = content.y + 8;

  // --- Hero ---------------------------------------------------------------
  Rect hero(x, y, w, 106);
  c->fill_round_rect(hero, Corners(radius::xxl), Gradient{t.hero_from, t.hero_to});
  c->fill_round_rect(hero, Corners(radius::xxl),
                     Gradient{t.accent.with_alpha(t.dark ? 0.16f : 0.13f), t.hero_to.with_alpha(0.0f)});
  c->fill_circle_gradient(hero.right() - 30, hero.y + 20, 110, t.accent.with_alpha(t.dark ? 0.16f : 0.12f),
                          t.accent.with_alpha(0.0f));
  c->stroke_round_rect(hero.inset(0.5f), radius::xxl, 1.0f, t.hairline);

  std::string big, sub;
  if (snap.scanning) {
    big = "Checking for updates\u2026";
    sub = snap.scan_status.empty() ? "Hang tight, this only takes a moment." : snap.scan_status;
  } else if (snap.apps.empty() && snap.last_scan == 0) {
    big = "Ready when you are";
    sub = "Scan this machine to see which known apps have updates.";
  } else if (snap.apps.empty()) {
    big = "No apps detected";
    sub = "NewLeaf could not find installed software it can read on this system.";
  } else if (available == 0 && unknown > 0) {
    big = "No known updates";
    sub = std::to_string(unknown) + " apps have unknown update status \u00B7 last checked " +
          format_relative_time(snap.last_scan);
  } else if (available == 0) {
    big = "You're all up to date";
    sub = "Every app NewLeaf can check is current \u00B7 last checked " +
          format_relative_time(snap.last_scan);
  } else {
    big = std::to_string(available) + (available == 1 ? " update available" : " updates available");
    uint64_t pend = 0;
    bool anySize = false;
    for (const auto& a : snap.apps) if (a.actionable() && a.download_size > 0) { pend += a.download_size; anySize = true; }
    sub = (anySize ? format_bytes(pend) + " total \u00B7 " : std::string()) +
          "last checked " + format_relative_time(snap.last_scan);
  }
  c->draw_text_centered(fonts.pick(FontWeight::Bold), big, Rect(hero.x + 26, hero.y + 20, hero.w - 260, 36),
                        t.text_primary, FontWeight::Bold, type::display, TextAlign::Left);
  c->draw_text_centered(fonts.pick(FontWeight::Regular), sub, Rect(hero.x + 28, hero.y + 58, hero.w - 260, 22),
                        t.text_secondary, FontWeight::Regular, type::body, TextAlign::Left);
  if (snap.scanning) {
    Rect pb(hero.x + 28, hero.y + 86, std::min(320.0f, hero.w - 340), 5);
    draw_progress(c, t, pb, snap.scan_progress, t.accent);
  }

  // Hero actions: ONE check button in the whole app. "Get all updates"
  // only appears when updates actually exist.
  bool canUpdateAll = available > 0 && !snap.scanning && !snap.updating_all;
  float heroBtnW = 196.0f;
  if (available > 0 || snap.updating_all) {
    Rect updateAll(hero.right() - heroBtnW - 24, hero.y + 14, heroBtnW, 44);
    bool hoverAll = input.hovered(updateAll);
    draw_button(c, fonts, t, updateAll, snap.updating_all ? "Working…" : "Get all updates",
                ButtonStyle::Primary, hoverAll && canUpdateAll,
                hoverAll && input.down && canUpdateAll, Icon::Download, true, canUpdateAll,
                radius::lg);
    if (click_in(updateAll) && canUpdateAll) R.action = ViewAction::UpdateAll;
  }
  {
    Rect check(hero.right() - heroBtnW - 24, hero.y + (available > 0 ? 66 : 31), heroBtnW, 44);
    bool hoverCheck = input.hovered(check);
    draw_button(c, fonts, t, check, snap.scanning ? "Checking…" : "Check for updates",
                available > 0 ? ButtonStyle::Secondary : ButtonStyle::Primary,
                hoverCheck && !snap.scanning, hoverCheck && input.down && !snap.scanning,
                Icon::Refresh, true, !snap.scanning, radius::lg);
    if (click_in(check) && !snap.scanning) R.action = ViewAction::Scan;
  }

  // --- Stat strip ---------------------------------------------------------
  y = hero.bottom() + 14;
  {
    Rect strip(x, y, w, 58);
    draw_card(c, t, strip, radius::xl, false);
    struct Stat { const char* label; std::string value; Icon icon; Color tint; };
    Stat stats[4] = {
        {"Installed", std::to_string(snap.apps.size()), Icon::Package, t.info},
        {"Up to date", std::to_string(upToDate), Icon::CheckCircle, t.success},
        {"Unknown", std::to_string(unknown), Icon::Alert, t.warning},
        {"Ignored", std::to_string(int(ignored.size())), Icon::BellOff, t.text_tertiary},
    };
    float cellW = strip.w / 4.0f;
    for (int i = 0; i < 4; ++i) {
      Rect cell(strip.x + i * cellW, strip.y, cellW, strip.h);
      if (i > 0) c->fill_rect(Rect(cell.x, cell.y + 12, 1, cell.h - 24), t.hairline);
      Rect ib(cell.x + 16, cell.cy() - 12, 24, 24);
      c->fill_round_rect(ib, 8, stats[i].tint.with_alpha(t.dark ? 0.34f : 0.16f));
      c->stroke_round_rect(ib.inset(0.5f), 8, 1.2f, stats[i].tint.with_alpha(t.dark ? 0.75f : 0.30f));
      draw_icon(c, stats[i].icon, ib.inset(5), stats[i].tint, 1.8f);
      c->draw_text_centered(fonts.pick(FontWeight::Bold), stats[i].value,
                            Rect(cell.x + 48, cell.y + 8, cell.w - 56, 24), t.text_primary,
                            FontWeight::Bold, 19.0f, TextAlign::Left);
      c->draw_text_centered(fonts.pick(FontWeight::Medium), stats[i].label,
                            Rect(cell.x + 48, cell.y + 32, cell.w - 56, 16), t.text_tertiary,
                            FontWeight::Medium, type::caption, TextAlign::Left);
    }
  }
  y += 58 + 16;

  // --- Filter tabs + sort -------------------------------------------------
  std::string labels[3] = {"All apps", "Updates available", "Ignored"};
  Rect tabs(x, y, 430, 42);
  int hoverTab = -1;
  for (int i = 0; i < 3; ++i) {
    Rect cell(tabs.x + tabs.w / 3.0f * i, tabs.y, tabs.w / 3.0f, tabs.h);
    if (input.hovered(cell)) hoverTab = i;
    if (click_in(cell)) { state.filter = i; state.scroll = 0; }
  }
  draw_segmented(c, fonts, t, tabs, labels, 3, state.filter, hoverTab);

  // Sort by: a real dropdown. Big target, opens a menu, checkmark on the
  // current choice, list re-sorts immediately, choice persists (App saves).
  static const char* kSortLabels[5] = {"Status (updates first)", "Name (A–Z)", "Name (Z–A)",
                                       "Version (newest first)", "Recently checked"};
  Rect sortBtn(x + w - 252, y, 252, 42);
  bool hoverSort = input.hovered(sortBtn);
  {
    c->fill_round_rect(sortBtn, radius::lg, hoverSort || state.sort_open ? t.surface_hover : t.surface);
    c->stroke_round_rect(sortBtn.inset(0.5f), radius::lg, 1.0f,
                         state.sort_open ? t.accent : t.hairline_strong);
    draw_icon(c, Icon::Sort, Rect(sortBtn.x + 14, sortBtn.cy() - 9, 18, 18), t.dark ? t.text_primary : t.text_secondary, 2.0f);
    std::string label = std::string("Sort by: ") +
                        kSortLabels[std::max(0, std::min(4, state.sort_mode))];
    // Shorten the status label inside the button.
    if (state.sort_mode == 0) label = "Sort by: Status";
    if (state.sort_mode == 3) label = "Sort by: Version";
    c->draw_text_centered(fonts.pick(FontWeight::SemiBold), label,
                          Rect(sortBtn.x + 42, sortBtn.y, sortBtn.w - 76, sortBtn.h),
                          t.text_primary, FontWeight::SemiBold, type::label, TextAlign::Left);
    draw_icon(c, state.sort_open ? Icon::ChevronDown : Icon::ChevronRight,
              Rect(sortBtn.right() - 30, sortBtn.cy() - 8, 16, 16), t.dark ? t.text_primary : t.text_secondary, 2.0f);
    if (click_in(sortBtn)) state.sort_open = !state.sort_open;
  }
  y += 42 + 14;

  // --- List card ----------------------------------------------------------
  Rect listCard(x, y, w, content.bottom() - y - 20);
  if (listCard.h < 160) listCard.h = 160;
  draw_card(c, t, listCard, radius::xl, false);

  Rect header(listCard.x, listCard.y, listCard.w, 38);
  const char* listTitle = state.filter == 2 ? "Ignored apps" : (state.filter == 1 ? "Updates available" : "All apps");
  c->draw_text_centered(fonts.pick(FontWeight::SemiBold), listTitle,
                        Rect(header.x + 18, header.y, header.w - 36, header.h), t.text_secondary,
                        FontWeight::SemiBold, type::caption, TextAlign::Left);
  c->draw_text_centered(fonts.pick(FontWeight::Regular),
                        std::to_string(visible.size()) + (visible.size() == 1 ? " app" : " apps"),
                        Rect(header.x, header.y, header.w - 18, header.h), t.text_tertiary,
                        FontWeight::Regular, type::caption, TextAlign::Right);
  c->fill_rect(Rect(header.x + 18, header.bottom() - 1, header.w - 36, 1), t.hairline);

  Rect rowsArea(listCard.x, header.bottom(), listCard.w, listCard.h - header.h - 10);
  c->push_clip(rowsArea);

  float rowY = rowsArea.y - state.scroll;
  const float rowH = 68.0f;
  if (visible.empty()) {
    float cy = rowsArea.y + 40;
    if (snap.scanning) {
      c->draw_text_centered(fonts.pick(FontWeight::Medium), "Scanning your software\u2026",
                            Rect(rowsArea.x, cy, rowsArea.w, 24), t.text_secondary, FontWeight::Medium,
                            type::body, TextAlign::Center);
      draw_progress(c, t, Rect(rowsArea.cx() - 100, cy + 34, 200, 6), snap.scan_progress, t.accent);
    } else if (state.filter == 2) {
      Rect ring(rowsArea.cx() - 26, cy, 52, 52);
      c->fill_round_rect(ring, 26, t.surface_sunken);
      draw_icon(c, Icon::BellOff, ring.inset(14), t.dark ? t.text_primary : t.text_tertiary, 2.0f);
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), "No ignored apps",
                            Rect(rowsArea.x, cy + 60, rowsArea.w, 24), t.text_primary, FontWeight::SemiBold,
                            type::body, TextAlign::Center);
      c->draw_text_centered(fonts.pick(FontWeight::Regular), "Apps you ignore appear here.",
                            Rect(rowsArea.x, cy + 84, rowsArea.w, 20), t.text_tertiary, FontWeight::Regular,
                            type::caption, TextAlign::Center);
    } else {
      Rect ring(rowsArea.cx() - 26, cy, 52, 52);
      c->fill_round_rect(ring, 26, t.success_soft);
      draw_icon(c, Icon::CheckCircle, ring.inset(14), t.success, 2.0f);
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold),
                            !search.empty() ? "No matching apps"
                            : snap.apps.empty() ? "Nothing scanned yet" : "Nothing to update",
                            Rect(rowsArea.x, cy + 60, rowsArea.w, 24), t.text_primary, FontWeight::SemiBold,
                            type::body, TextAlign::Center);
      c->draw_text_centered(fonts.pick(FontWeight::Regular),
                            !search.empty() ? "Try a different search."
                            : snap.apps.empty() ? "Use Check for updates to check this machine."
                            : state.filter == 1 ? "No updates are available right now."
                                          : "Every app NewLeaf can check is current.",
                            Rect(rowsArea.x, cy + 84, rowsArea.w, 20), t.text_tertiary, FontWeight::Regular,
                            type::caption, TextAlign::Center);
    }
  }

  for (size_t i = 0; i < visible.size(); ++i) {
    const InstalledApp* a = visible[i];
    Rect rowArea(rowsArea.x + 6, rowY, rowsArea.w - 12, rowH);
    bool onScreen = rowArea.bottom() > rowsArea.y && rowArea.y < rowsArea.bottom();
    Rect primaryBtn(rowArea.right() - 166, rowArea.cy() - 17, 118, 34);
    Rect ignoreBtn(rowArea.right() - 44, rowArea.cy() - 15, 28, 30);
    bool rowHover = onScreen && input.hovered(Rect(rowArea.x, rowArea.y, rowArea.w - 160, rowH));
    bool primHover = onScreen && input.hovered(primaryBtn);
    bool ignHover = onScreen && input.hovered(ignoreBtn);
    if (onScreen) {
      draw_app_row(c, fonts, t, rowArea, *a, rowHover || primHover || ignHover, primHover, ignHover, true, false,
                   nullptr);
      if (click_in(primaryBtn) && a->is_ignored) {
        R.action = ViewAction::IgnoreToggle;
        R.app_id = a->id;
      } else if (click_in(primaryBtn) && a->actionable()) {
        R.action = ViewAction::UpdateApp;
        R.app_id = a->id;
      }
      if (click_in(ignoreBtn) && a->actionable()) {
        R.action = ViewAction::IgnoreToggle;
        R.app_id = a->id;
      }
    }
    rowY += rowH;
  }

  float contentH = rowY - rowsArea.y + state.scroll;
  c->pop_clip();

  float maxScroll = std::max(0.0f, contentH - rowsArea.h);
  apply_scrollbar_drag(state.scroll, state.scrollbar_drag, rowsArea, contentH, rowsArea.h, input);
  if (input.wheel != 0.0f && input.hovered(rowsArea)) state.scroll -= input.wheel;
  state.scroll = clampf(state.scroll, 0.0f, maxScroll);
  draw_scrollbar(c, t, rowsArea, contentH, rowsArea.h, state.scroll);
  R.content_height = contentH;
  R.scrollbar = Rect(rowsArea.right() - 5, rowsArea.y, 4, rowsArea.h);
  R.scroll_track = rowsArea;

  // Sort dropdown menu (overlay, above the list).
  state.sort_anim += ((state.sort_open ? 1.0f : 0.0f) - state.sort_anim) *
                     (animations_enabled() ? std::min(1.0f, dt * 14.0f) : 1.0f);
  if (state.sort_open || state.sort_anim > 0.02f) {
    float menuW = 280.0f;
    float itemH = 42.0f;
    float menuH = itemH * 5 + 12;
    Rect menu(x + w - menuW, tabs.bottom() + 8 - (1.0f - ease::out_cubic(state.sort_anim)) * 6.0f,
              menuW, menuH);
    c->drop_shadow(menu, Corners(radius::xl), t.shadow, 0.0f, 22.0f, 0.0f, 8.0f);
    c->fill_round_rect(menu, radius::xl, t.surface_raised);
    c->stroke_round_rect(menu.inset(0.5f), radius::xl, 1.0f, t.hairline_strong);
    for (int i = 0; i < 5; ++i) {
      Rect item(menu.x + 6, menu.y + 6 + i * itemH, menu.w - 12, itemH);
      bool hov = input.hovered(item);
      bool sel = i == state.sort_mode;
      if (hov) c->fill_round_rect(item, radius::md, t.surface_hover);
      if (sel) c->fill_round_rect(item, radius::md, t.accent_soft);
      c->draw_text_centered(fonts.pick(sel ? FontWeight::SemiBold : FontWeight::Medium),
                            kSortLabels[i], Rect(item.x + 16, item.y, item.w - 52, item.h),
                            sel ? t.accent_text : t.text_primary,
                            sel ? FontWeight::SemiBold : FontWeight::Medium, type::label,
                            TextAlign::Left);
      if (sel)
        draw_icon(c, Icon::Check, Rect(item.right() - 34, item.cy() - 9, 18, 18), t.accent, 2.2f);
      if (state.sort_open && click_in(item)) {
        state.sort_mode = i;
        state.sort_changed = true;
        state.sort_open = false;
        state.scroll = 0;
      }
    }
    // Click elsewhere closes (the button click itself already toggled).
    if (state.sort_open && clicked && !input.hovered(menu) && !input.hovered(sortBtn))
      state.sort_open = false;
  }

  (void)dt;
  c->pop_clip();
  return R;
}

// ---------------------------------------------------------------------------
// Installed apps
// ---------------------------------------------------------------------------
ViewResult draw_installed_view(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& content,
                               const AppSnapshot& snap, InstalledViewState& state, const std::string& search,
                               float dt, InputState& input) {
  ViewResult R;
  c->push_clip(content);
  bool clicked = input.clicked;
  auto click_in = [&](const Rect& r) { return clicked && input.hovered(r); };

  std::vector<const InstalledApp*> list;
  for (const auto& a : snap.apps) {
    if (!matches_search(a, search)) continue;
    if (state.filter_category >= 0 && int(a.category) != state.filter_category) continue;
    list.push_back(&a);
  }
  std::sort(list.begin(), list.end(), [&](const InstalledApp* a, const InstalledApp* b) {
    switch (state.sort_mode) {
      case 1: return a->publisher < b->publisher;
      case 2: return a->installed_size > b->installed_size;
      default: return a->name < b->name;
    }
  });

  float x = content.x + 28;
  float w = content.w - 56 - 12;
  float y = content.y + 8;

  // Category chips.
  struct Chip { std::string label; int cat; };
  std::vector<Chip> chips = {{"All", -1}};
  for (int i = 0; i <= int(AppCategory::Other); ++i) chips.push_back({category_name(AppCategory(i)), i});

  float cx = x;
  for (const auto& chip : chips) {
    float tw = c->text_width(fonts.pick(FontWeight::Medium), chip.label, FontWeight::Medium, type::caption);
    Rect cr(cx, y, tw + 32, 40);
    if (cr.right() > x + w - 236) break;
    bool sel = state.filter_category == chip.cat;
    bool hov = input.hovered(cr);
    Color bg = sel ? t.accent : (hov ? t.surface_hover : t.surface);
    Color fg = sel ? t.text_on_accent : (hov ? t.text_primary : t.text_secondary);
    c->fill_round_rect(cr, 10, bg);
    if (!sel) c->stroke_round_rect(cr.inset(0.5f), 10, 1.0f, t.hairline);
    c->draw_text_centered(fonts.pick(sel ? FontWeight::SemiBold : FontWeight::Medium), chip.label, cr, fg,
                          sel ? FontWeight::SemiBold : FontWeight::Medium, type::caption, TextAlign::Center);
    if (click_in(cr)) {
      state.filter_category = chip.cat;
      state.scroll = 0;
    }
    cx = cr.right() + 8;
  }

  // Sort segmented (animated pill).
  Rect sortBox(x + w - 240, y, 240, 40);
  std::string sortLabels[3] = {"Name", "Publisher", "Size"};
  int hoverSort = -1;
  for (int i = 0; i < 3; ++i) {
    Rect cell(sortBox.x + sortBox.w / 3.0f * i, sortBox.y, sortBox.w / 3.0f, sortBox.h);
    if (input.hovered(cell)) hoverSort = i;
    if (click_in(cell)) state.sort_mode = i;
  }
  draw_segmented(c, fonts, t, sortBox, sortLabels, 3, state.sort_mode, hoverSort);
  y += 40 + 16;

  // List card.
  Rect listCard(x, y, w, content.bottom() - y - 20);
  if (listCard.h < 160) listCard.h = 160;
  draw_card(c, t, listCard, radius::xl, false);
  Rect header(listCard.x, listCard.y, listCard.w, 38);
  c->draw_text_centered(fonts.pick(FontWeight::SemiBold), "My apps",
                        Rect(header.x + 18, header.y, header.w - 36, header.h), t.text_secondary,
                        FontWeight::SemiBold, type::caption, TextAlign::Left);
  c->draw_text_centered(fonts.pick(FontWeight::Regular),
                        std::to_string(list.size()) + (list.size() == 1 ? " app" : " apps"),
                        Rect(header.x, header.y, header.w - 18, header.h), t.text_tertiary,
                        FontWeight::Regular, type::caption, TextAlign::Right);
  c->fill_rect(Rect(header.x + 18, header.bottom() - 1, header.w - 36, 1), t.hairline);

  Rect rowsArea(listCard.x, header.bottom(), listCard.w, listCard.h - header.h - 10);
  c->push_clip(rowsArea);
  float rowY = rowsArea.y - state.scroll;
  const float rowH = 64.0f;
  if (list.empty()) {
    c->draw_text_centered(fonts.pick(FontWeight::Medium),
                          snap.apps.empty() ? "No apps detected yet \u2014 run a scan" : "No apps match your search",
                          Rect(rowsArea.x, rowsArea.y + 50, rowsArea.w, 24), t.text_secondary,
                          FontWeight::Medium, type::body, TextAlign::Center);
  }
  for (size_t i = 0; i < list.size(); ++i) {
    const InstalledApp* a = list[i];
    Rect rowArea(rowsArea.x + 6, rowY, rowsArea.w - 12, rowH);
    bool onScreen = rowArea.bottom() > rowsArea.y && rowArea.y < rowsArea.bottom();
    if (onScreen) {
      bool hover = input.hovered(rowArea);
      draw_app_row(c, fonts, t, rowArea, *a, hover, false, false, false, true, nullptr);
      if (click_in(rowArea)) {
        R.action = ViewAction::OpenApp;
        R.app_id = a->id;
      }
    }
    rowY += rowH;
  }
  float contentH = rowY - rowsArea.y + state.scroll;
  c->pop_clip();

  float maxScroll = std::max(0.0f, contentH - rowsArea.h);
  apply_scrollbar_drag(state.scroll, state.scrollbar_drag, rowsArea, contentH, rowsArea.h, input);
  if (input.wheel != 0.0f && input.hovered(rowsArea)) state.scroll -= input.wheel;
  state.scroll = clampf(state.scroll, 0.0f, maxScroll);
  draw_scrollbar(c, t, rowsArea, contentH, rowsArea.h, state.scroll);
  R.content_height = contentH;
  R.scrollbar = Rect(rowsArea.right() - 5, rowsArea.y, 4, rowsArea.h);
  R.scroll_track = rowsArea;
  (void)dt;
  c->pop_clip();
  return R;
}

// ---------------------------------------------------------------------------
// History
// ---------------------------------------------------------------------------
ViewResult draw_history_view(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& content,
                             const AppSnapshot& snap, HistoryViewState& state, InputState& input) {
  ViewResult R;
  c->push_clip(content);
  bool clicked = input.clicked;
  auto click_in = [&](const Rect& r) { return clicked && input.hovered(r); };

  float x = content.x + 28;
  float w = content.w - 56 - 12;
  float y = content.y + 8;

  // Summary.
  Rect summary(x, y, w, 78);
  draw_card(c, t, summary, radius::xl, false);
  int total = int(snap.history.size());
  int success = 0;
  for (const auto& h : snap.history) if (h.success) ++success;
  c->draw_text_centered(fonts.pick(FontWeight::Bold), std::to_string(total),
                        Rect(summary.x + 24, summary.y + 12, 120, 34), t.text_primary, FontWeight::Bold, 30.0f,
                        TextAlign::Left);
  c->draw_text_centered(fonts.pick(FontWeight::Medium), "Update actions",
                        Rect(summary.x + 24, summary.y + 48, 200, 18), t.text_tertiary, FontWeight::Medium,
                        type::caption, TextAlign::Left);
  c->fill_rect(Rect(summary.x + 200, summary.y + 20, 1, summary.h - 40), t.hairline);
  c->draw_text_centered(fonts.pick(FontWeight::Bold), std::to_string(success),
                        Rect(summary.x + 224, summary.y + 12, 120, 34), t.success, FontWeight::Bold, 30.0f,
                        TextAlign::Left);
  c->draw_text_centered(fonts.pick(FontWeight::Medium), "Completed actions",
                        Rect(summary.x + 224, summary.y + 48, 200, 18), t.text_tertiary, FontWeight::Medium,
                        type::caption, TextAlign::Left);
  if (total > 0) {
    Rect bar(summary.x + 430, summary.y + 35, std::min(260.0f, summary.w - 620), 8);
    draw_progress(c, t, bar, float(success) / float(total), t.success, 999, false);
  }

  Rect clear(summary.right() - 174, summary.cy() - 20, 154, 40);
  bool clearHover = input.hovered(clear) && !snap.history.empty();
  draw_button(c, fonts, t, clear, state.confirm_clear ? "Click again to clear" : "Clear history",
              state.confirm_clear ? ButtonStyle::Danger : ButtonStyle::Ghost, clearHover,
              clearHover && input.down, Icon::Trash, true, !snap.history.empty(), radius::lg);
  if (click_in(clear) && !snap.history.empty()) {
    if (state.confirm_clear) {
      R.action = ViewAction::ClearHistory;
      state.confirm_clear = false;
    } else {
      state.confirm_clear = true;
    }
  } else if (clicked && !input.hovered(clear)) {
    state.confirm_clear = false;
  }

  y += 78 + 16;

  Rect listCard(x, y, w, content.bottom() - y - 20);
  if (listCard.h < 160) listCard.h = 160;
  draw_card(c, t, listCard, radius::xl, false);
  Rect rowsArea(listCard.x, listCard.y + 8, listCard.w, listCard.h - 18);
  c->push_clip(rowsArea);

  if (snap.history.empty()) {
    float cy = rowsArea.y + 60;
    Rect ring(rowsArea.cx() - 26, cy, 52, 52);
    c->fill_round_rect(ring, 26, t.surface_sunken);
    draw_icon(c, Icon::History, ring.inset(14), t.dark ? t.text_primary : t.text_tertiary, 2.0f);
    c->draw_text_centered(fonts.pick(FontWeight::SemiBold), "No update actions yet",
                          Rect(rowsArea.x, cy + 60, rowsArea.w, 24), t.text_primary, FontWeight::SemiBold,
                          type::body, TextAlign::Center);
    c->draw_text_centered(fonts.pick(FontWeight::Regular), "Official downloads you open and any failures will be listed here.",
                          Rect(rowsArea.x, cy + 84, rowsArea.w, 20), t.text_tertiary, FontWeight::Regular,
                          type::caption, TextAlign::Center);
  }

  float rowY = rowsArea.y - state.scroll;
  const float rowH = 64.0f;
  for (const auto& h : snap.history) {
    Rect row(rowsArea.x + 8, rowY, rowsArea.w - 16, rowH);
    bool onScreen = row.bottom() > rowsArea.y && row.y < rowsArea.bottom();
    if (onScreen) {
      bool hover = input.hovered(row);
      if (hover) c->fill_round_rect(row, radius::lg, t.surface_hover);
      Rect tile(row.x + 10, row.cy() - 18, 36, 36);
      std::string glyph;
      for (char ch : h.app_name) {
        if (std::isalpha((unsigned char)ch)) {
          glyph += char(std::toupper((unsigned char)ch));
          if (glyph.size() == 2) break;
        }
      }
      if (glyph.empty()) glyph = "?";
      draw_app_icon_by_id(c, fonts, t, tile, h.app_id, h.app_name, glyph, 10.0f);
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), h.app_name,
                            Rect(tile.right() + 14, row.y + 12, row.w - 380, 20), t.text_primary,
                            FontWeight::SemiBold, type::body, TextAlign::Left);
      std::string ver = h.from_version.empty() || h.to_version.empty()
                            ? h.to_version
                            : h.from_version + "  \u2192  " + h.to_version;
      c->draw_text_centered(fonts.pick(FontWeight::Regular), ver,
                            Rect(tile.right() + 14, row.y + 33, row.w - 380, 18), t.text_tertiary,
                            FontWeight::Regular, type::caption, TextAlign::Left);
      // Status chip.
      Rect chip(row.right() - 262, row.cy() - 12, 92, 24);
      c->fill_round_rect(chip, 12, h.success ? t.success_soft : t.danger_soft);
      draw_icon(c, h.success ? Icon::Check : Icon::Alert, Rect(chip.x + 9, chip.cy() - 6, 12, 12),
                h.success ? t.success : t.danger, 2.0f);
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), h.success ? "Opened" : "Failed",
                            Rect(chip.x + 25, chip.y, chip.w - 29, chip.h), h.success ? t.success : t.danger,
                            FontWeight::SemiBold, type::micro, TextAlign::Left);
      c->draw_text_centered(fonts.pick(FontWeight::Medium), format_relative_time(h.when),
                            Rect(row.right() - 156, row.y, 140, row.h), t.text_tertiary, FontWeight::Medium,
                            type::caption, TextAlign::Right);
      c->fill_rect(Rect(row.x + 60, row.bottom() - 1, row.w - 60, 1), t.hairline.with_alpha(0.45f));
    }
    rowY += rowH;
  }
  float contentH = rowY - rowsArea.y + state.scroll;
  c->pop_clip();
  float maxScroll = std::max(0.0f, contentH - rowsArea.h);
  apply_scrollbar_drag(state.scroll, state.scrollbar_drag, rowsArea, contentH, rowsArea.h, input);
  if (input.wheel != 0.0f && input.hovered(rowsArea)) state.scroll -= input.wheel;
  state.scroll = clampf(state.scroll, 0.0f, maxScroll);
  draw_scrollbar(c, t, rowsArea, contentH, rowsArea.h, state.scroll);
  R.content_height = contentH;
  R.scrollbar = Rect(rowsArea.right() - 5, rowsArea.y, 4, rowsArea.h);
  R.scroll_track = rowsArea;
  c->pop_clip();
  return R;
}


// ---------------------------------------------------------------------------
// Package managers
// ---------------------------------------------------------------------------
namespace {
Color manager_state_color(const Theme& t, ManagerState s) {
  switch (s) {
    case ManagerState::Ready: return t.success;
    case ManagerState::Failed: return t.danger;
    case ManagerState::Checking: return t.info;
    case ManagerState::NotFound: return t.warning;
    default: return t.text_secondary;  // Disabled: readable, not dim grey
  }
}
std::string manager_initials(const std::string& name) {
  std::string out;
  bool start = true;
  for (char ch : name) {
    if (std::isalnum((unsigned char)ch)) {
      if (start) out += char(std::toupper((unsigned char)ch));
      start = false;
      if (out.size() >= 2) break;
    } else start = true;
  }
  return out.empty() ? "?" : out;
}
}  // namespace

ViewResult draw_managers_view(Canvas* c, const UiFonts& fonts, const Theme& t,
                              const Rect& content, const AppSnapshot& snap,
                              ManagersViewState& state, InputState& input) {
  ViewResult R;
  c->push_clip(content);
  bool clicked = input.clicked;
  auto click_in = [&](const Rect& r) { return clicked && input.hovered(r); };
  float x = content.x + 28;
  float w = content.w - 56 - 12;
  float y = content.y + 8;

  // Header actions: bundles.
  Rect exportBtn(x + w - 320, y, 154, 42);
  Rect importBtn(x + w - 154, y, 154, 42);
  draw_button(c, fonts, t, exportBtn, "Export bundle", ButtonStyle::Secondary,
              input.hovered(exportBtn), input.hovered(exportBtn) && input.down, Icon::Download,
              true, true, radius::lg);
  if (click_in(exportBtn)) R.action = ViewAction::ExportBundle;
  draw_button(c, fonts, t, importBtn, "Import bundle", ButtonStyle::Secondary,
              input.hovered(importBtn), input.hovered(importBtn) && input.down, Icon::Package,
              true, true, radius::lg);
  if (click_in(importBtn)) R.action = ViewAction::ImportBundle;
  c->draw_text_centered(fonts.pick(FontWeight::Regular),
                        "Enabled managers are checked during every update check.",
                        Rect(x, y, w - 340, 42), t.text_secondary, FontWeight::Regular,
                        type::body, TextAlign::Left);
  y += 56;

  Rect listCard(x, y, w, content.bottom() - y - 20);
  if (listCard.h < 160) listCard.h = 160;
  draw_card(c, t, listCard, radius::xl, false);
  Rect rowsArea(listCard.x, listCard.y + 6, listCard.w, listCard.h - 16);
  c->push_clip(rowsArea);
  float rowY = rowsArea.y - state.scroll;
  const float rowH = 72.0f;
  if (snap.managers.empty()) {
    c->draw_text_centered(fonts.pick(FontWeight::Medium), "Detecting package managers…",
                          Rect(rowsArea.x, rowsArea.y + 50, rowsArea.w, 24), t.text_secondary,
                          FontWeight::Medium, type::body, TextAlign::Center);
  }
  for (const auto& m : snap.managers) {
    Rect row(rowsArea.x + 8, rowY, rowsArea.w - 16, rowH);
    bool onScreen = row.bottom() > rowsArea.y && row.y < rowsArea.bottom();
    if (onScreen) {
      bool hover = input.hovered(row);
      if (hover) c->fill_round_rect(row.inset(0, 3), radius::lg, t.surface_hover);
      Rect tile(row.x + 12, row.cy() - 22, 44, 44);
      draw_app_tile(c, fonts, t, tile, manager_initials(m.name),
                    uint32_t(std::hash<std::string>{}(m.id)), 12.0f);
      float textX = tile.right() + 16;
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), m.name,
                            Rect(textX, row.y + 13, row.w - 430, 22), t.text_primary,
                            FontWeight::SemiBold, type::body, TextAlign::Left);
      std::string desc = m.description;
      if (!m.version.empty() && m.state == ManagerState::Ready)
        desc += "  ·  v" + m.version;
      if (m.package_count >= 0 && m.state == ManagerState::Ready)
        desc += "  ·  " + std::to_string(m.package_count) + " outdated";
      c->draw_text_centered(fonts.pick(FontWeight::Regular), desc,
                            Rect(textX, row.y + 37, row.w - 430, 18), t.text_secondary,
                            FontWeight::Regular, type::caption, TextAlign::Left);
      // Status badge.
      std::string badge = manager_state_name(m.enabled ? m.state : ManagerState::Disabled);
      Color bc = manager_state_color(t, m.enabled ? m.state : ManagerState::Disabled);
      float bw = c->text_width(fonts.pick(FontWeight::SemiBold), badge, FontWeight::SemiBold,
                               type::micro) + 30;
      Rect bb(row.right() - 190 - bw, row.cy() - 13, bw, 26);
      c->fill_round_rect(bb, 13, bc.with_alpha(t.dark ? 0.32f : 0.13f));
      c->stroke_round_rect(bb.inset(0.5f), 13, 1.2f, bc.with_alpha(0.80f));
      c->fill_circle(bb.x + 13, bb.cy(), 4.5f, bc);
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), badge,
                            Rect(bb.x + 20, bb.y, bb.w - 24, bb.h), bc, FontWeight::SemiBold,
                            type::micro, TextAlign::Left);
      // Toggle (56x32, whole right cluster is the target).
      Rect tr(row.right() - 116, row.cy() - 16, 56, 32);
      draw_toggle(c, t, tr, m.enabled, hover, true, "mgr:" + m.id);
      Rect chev(row.right() - 48, row.cy() - 20, 40, 40);
      draw_icon(c, Icon::ChevronRight, chev.inset(11), t.dark ? t.text_primary : t.text_tertiary, 2.1f);
      c->fill_rect(Rect(row.x + 72, row.bottom() - 1, row.w - 88, 1),
                   t.hairline.with_alpha(0.45f));
      Rect toggleHit(row.right() - 176, row.y, 124, rowH);
      if (!state.detail_id.empty()) {
        // Detail popup is modal.
      } else if (click_in(toggleHit)) {
        R.action = ViewAction::ToggleManager;
        R.app_id = m.id;
      } else if (click_in(row)) {
        state.detail_id = m.id;
      }
    }
    rowY += rowH;
  }
  float contentH = rowY - rowsArea.y + state.scroll;
  c->pop_clip();
  float maxScroll = std::max(0.0f, contentH - rowsArea.h);
  apply_scrollbar_drag(state.scroll, state.scrollbar_drag, rowsArea, contentH, rowsArea.h, input);
  if (input.wheel != 0.0f && input.hovered(rowsArea) && state.detail_id.empty())
    state.scroll -= input.wheel;
  state.scroll = clampf(state.scroll, 0.0f, maxScroll);
  draw_scrollbar(c, t, rowsArea, contentH, rowsArea.h, state.scroll);

  // Detail popup.
  if (!state.detail_id.empty()) {
    const PackageManager* sel = nullptr;
    for (const auto& m : snap.managers)
      if (m.id == state.detail_id) sel = &m;
    if (!sel) {
      state.detail_id.clear();
    } else {
      c->fill_rect(content, t.overlay);
      float pw = std::min(520.0f, content.w - 48);
      float ph = 380.0f;
      Rect popup(content.cx() - pw * 0.5f, content.cy() - ph * 0.5f, pw, ph);
      c->drop_shadow(popup, Corners(radius::xxl), Color::rgba(0x000000, 0x55), 0, 30, 0, 12);
      c->fill_round_rect(popup, radius::xxl, t.surface_raised);
      c->stroke_round_rect(popup.inset(0.5f), radius::xxl, 1.0f, t.hairline_strong);
      Rect tile(popup.x + 24, popup.y + 24, 52, 52);
      draw_app_tile(c, fonts, t, tile, manager_initials(sel->name),
                    uint32_t(std::hash<std::string>{}(sel->id)), 14.0f);
      c->draw_text_centered(fonts.pick(FontWeight::Bold), sel->name,
                            Rect(tile.right() + 16, popup.y + 26, pw - 160, 26),
                            t.text_primary, FontWeight::Bold, type::title, TextAlign::Left);
      c->draw_text_centered(fonts.pick(FontWeight::Regular), sel->description,
                            Rect(tile.right() + 16, popup.y + 54, pw - 160, 20),
                            t.text_secondary, FontWeight::Regular, type::caption,
                            TextAlign::Left);
      Rect close(popup.right() - 58, popup.y + 14, 44, 44);
      if (input.hovered(close))
        c->fill_circle(close.cx(), close.cy(), 19, t.surface_hover);
      draw_icon(c, Icon::X, close.inset(13), t.dark ? t.text_primary : t.text_secondary, 2.1f);
      float ly = popup.y + 104;
      auto info_row = [&](const std::string& label, const std::string& value) {
        c->draw_text_centered(fonts.pick(FontWeight::Medium), label,
                              Rect(popup.x + 24, ly, 150, 22), t.text_secondary,
                              FontWeight::Medium, type::label, TextAlign::Left);
        c->draw_text_centered(fonts.pick(FontWeight::Regular),
                              value.empty() ? "—" : value,
                              Rect(popup.x + 180, ly, pw - 204, 22), t.text_primary,
                              FontWeight::Regular, type::label, TextAlign::Left);
        ly += 34;
      };
      info_row("Status", manager_state_name(sel->enabled ? sel->state : ManagerState::Disabled));
      info_row("Version", sel->version);
      info_row("Path", sel->path);
      info_row("Outdated", sel->package_count >= 0 ? std::to_string(sel->package_count) : "—");
      info_row("Last check",
               sel->last_check ? format_relative_time(sel->last_check) : "never");
      if (!sel->error.empty()) info_row("Error", sel->error);
      float by = popup.bottom() - 64;
      float bw3 = (pw - 48 - 24) / 3.0f;
      Rect toggleBtn(popup.x + 24, by, bw3, 42);
      draw_button(c, fonts, t, toggleBtn, sel->enabled ? "Disable" : "Enable",
                  ButtonStyle::Secondary, input.hovered(toggleBtn),
                  input.hovered(toggleBtn) && input.down, Icon::Settings, true, true,
                  radius::lg);
      if (click_in(toggleBtn)) {
        R.action = ViewAction::ToggleManager;
        R.app_id = sel->id;
      }
      Rect checkBtn(popup.x + 24 + bw3 + 12, by, bw3, 42);
      draw_button(c, fonts, t, checkBtn, "Check now", ButtonStyle::Primary,
                  input.hovered(checkBtn), input.hovered(checkBtn) && input.down,
                  Icon::Refresh, true, sel->enabled, radius::lg);
      if (click_in(checkBtn) && sel->enabled) {
        R.action = ViewAction::CheckManager;
        R.app_id = sel->id;
      }
      Rect docsBtn(popup.x + 24 + (bw3 + 12) * 2, by, bw3, 42);
      draw_button(c, fonts, t, docsBtn, "Website", ButtonStyle::Secondary,
                  input.hovered(docsBtn), input.hovered(docsBtn) && input.down,
                  Icon::External, true, true, radius::lg);
      if (click_in(docsBtn)) {
        R.action = ViewAction::ManagerDocs;
        R.app_id = sel->docs_url;
      }
      if (clicked && (input.hovered(close) || !input.hovered(popup)))
        state.detail_id.clear();
    }
  }
  c->pop_clip();
  return R;
}

// ---------------------------------------------------------------------------
// Discover
// ---------------------------------------------------------------------------
ViewResult draw_discover_view(Canvas* c, const UiFonts& fonts, const Theme& t,
                              const Rect& content, const AppSnapshot& snap,
                              DiscoverViewState& state, const std::string& search,
                              InputState& input) {
  ViewResult R;
  c->push_clip(content);
  bool clicked = input.clicked;
  auto click_in = [&](const Rect& r) { return clicked && input.hovered(r); };
  float x = content.x + 28;
  float w = content.w - 56 - 12;
  float y = content.y + 8;

  std::string hint = search.empty()
      ? "Type in the search box above to search enabled package managers."
      : snap.discover_busy ? "Searching package managers…"
                           : std::to_string(snap.discover.size()) + " results for \"" + search +
                                 "\"";
  c->draw_text_centered(fonts.pick(FontWeight::Regular), hint, Rect(x, y, w, 24),
                        t.text_secondary, FontWeight::Regular, type::body, TextAlign::Left);
  y += 36;
  if (snap.discover_busy) {
    draw_progress(c, t, Rect(x, y, std::min(320.0f, w), 5), 0.6f, t.accent);
    y += 16;
  }
  Rect listCard(x, y, w, content.bottom() - y - 20);
  if (listCard.h < 160) listCard.h = 160;
  draw_card(c, t, listCard, radius::xl, false);
  Rect rowsArea(listCard.x, listCard.y + 6, listCard.w, listCard.h - 16);
  c->push_clip(rowsArea);
  float rowY = rowsArea.y - state.scroll;
  const float rowH = 68.0f;
  if (snap.discover.empty() && !snap.discover_busy) {
    Rect ring(rowsArea.cx() - 26, rowsArea.y + 50, 52, 52);
    c->fill_round_rect(ring, 26, t.surface_sunken);
    draw_icon(c, Icon::Search, ring.inset(14), t.dark ? t.text_primary : t.text_tertiary, 2.0f);
    c->draw_text_centered(fonts.pick(FontWeight::SemiBold),
                          search.empty() ? "Find new software" : "No packages found",
                          Rect(rowsArea.x, rowsArea.y + 114, rowsArea.w, 24), t.text_primary,
                          FontWeight::SemiBold, type::body, TextAlign::Center);
    c->draw_text_centered(
        fonts.pick(FontWeight::Regular),
        search.empty() ? "Results come from WinGet, Scoop, npm, Homebrew and your other "
                         "enabled managers."
                       : "Try a different name, or enable more package managers.",
        Rect(rowsArea.x, rowsArea.y + 140, rowsArea.w, 20), t.text_secondary,
        FontWeight::Regular, type::caption, TextAlign::Center);
  }
  for (const auto& pkg : snap.discover) {
    Rect row(rowsArea.x + 8, rowY, rowsArea.w - 16, rowH);
    bool onScreen = row.bottom() > rowsArea.y && row.y < rowsArea.bottom();
    if (onScreen) {
      bool hover = input.hovered(row);
      if (hover) c->fill_round_rect(row.inset(0, 3), radius::lg, t.surface_hover);
      Rect tile(row.x + 12, row.cy() - 20, 40, 40);
      draw_app_tile(c, fonts, t, tile, manager_initials(pkg.name),
                    uint32_t(std::hash<std::string>{}(pkg.manager_id + pkg.name)), 11.0f);
      float textX = tile.right() + 14;
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), pkg.name,
                            Rect(textX, row.y + 11, row.w - 360, 22), t.text_primary,
                            FontWeight::SemiBold, type::body, TextAlign::Left);
      std::string meta = pkg.id;
      if (!pkg.latest_version.empty()) meta += "  ·  v" + pkg.latest_version;
      if (!pkg.description.empty()) meta += "  ·  " + pkg.description;
      c->draw_text_centered(fonts.pick(FontWeight::Regular), meta,
                            Rect(textX, row.y + 35, row.w - 360, 18), t.text_secondary,
                            FontWeight::Regular, type::caption, TextAlign::Left);
      // Source badge.
      std::string src = pkg.manager_id;
      float bw = c->text_width(fonts.pick(FontWeight::SemiBold), src, FontWeight::SemiBold,
                               type::micro) + 24;
      Rect bb(row.right() - 150 - bw, row.cy() - 13, bw, 26);
      c->fill_round_rect(bb, 13, t.accent_soft);
      c->stroke_round_rect(bb.inset(0.5f), 13, 1.2f, t.accent.with_alpha(t.dark ? 0.85f : 0.40f));
      c->draw_text_centered(fonts.pick(FontWeight::SemiBold), src, bb, t.accent_text,
                            FontWeight::SemiBold, type::micro, TextAlign::Center);
      Rect btn(row.right() - 134, row.cy() - 20, 118, 40);
      draw_button(c, fonts, t, btn, "Install", ButtonStyle::Primary, input.hovered(btn),
                  input.hovered(btn) && input.down, Icon::Download, true, true, radius::lg);
      if (click_in(btn)) {
        R.action = ViewAction::InstallPackage;
        R.app_id = pkg.manager_id + "\n" + pkg.id;
        R.extra = pkg.name;
      }
      c->fill_rect(Rect(row.x + 66, row.bottom() - 1, row.w - 82, 1),
                   t.hairline.with_alpha(0.45f));
    }
    rowY += rowH;
  }
  float contentH = rowY - rowsArea.y + state.scroll;
  c->pop_clip();
  float maxScroll = std::max(0.0f, contentH - rowsArea.h);
  apply_scrollbar_drag(state.scroll, state.scrollbar_drag, rowsArea, contentH, rowsArea.h, input);
  if (input.wheel != 0.0f && input.hovered(rowsArea)) state.scroll -= input.wheel;
  state.scroll = clampf(state.scroll, 0.0f, maxScroll);
  draw_scrollbar(c, t, rowsArea, contentH, rowsArea.h, state.scroll);
  c->pop_clip();
  return R;
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------
ViewResult draw_settings_view(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& content,
                              Settings& settings, ThemeMode& mode, SettingsViewState& state,
                              const AppSnapshot& snap, InputState& input) {
  ViewResult R;
  c->push_clip(content);
  bool clicked = input.clicked;
  auto click_in = [&](const Rect& r) { return clicked && input.hovered(r); };

  // Popup layout: comfortable padding, full-width rows, big hit targets.
  float x = content.x + 24;
  float w = content.w - 48;
  float y = content.y + 8 - state.scroll;

  // Search settings (filters whole sections by keyword).
  {
    Rect search(x, y, w, 42);
    draw_search_field(c, fonts, t, search, state.query, state.search_focused,
                      input.hovered(search), !state.query.empty(), "Search settings");
    if (click_in(search)) state.search_focused = true;
    else if (clicked) state.search_focused = false;
    y += 56;
  }
  auto section_visible = [&](const std::string& keywords) {
    if (state.query.empty()) return true;
    std::string q = state.query;
    for (auto& ch : q) ch = char(std::tolower((unsigned char)ch));
    return keywords.find(q) != std::string::npos;
  };
  auto section_label = [&](const std::string& title, Icon icon) {
    Rect chip(x + 2, y - 3, 26, 26);
    c->fill_round_rect(chip, 8, t.accent_soft);
    c->stroke_round_rect(chip.inset(0.5f), 8, 1.2f, t.accent.with_alpha(t.dark ? 0.70f : 0.35f));
    draw_icon(c, icon, chip.inset(5), t.accent_text, 2.0f);
    draw_section_label(c, fonts, Rect(x + 36, y, w - 36, 18), title, t.text_primary);
    y += 30;
  };

  auto row = [&](const std::string& title, const std::string& desc, float rowH) {
    Rect r(x, y, w, rowH);
    bool hover = input.hovered(r);
    if (hover) c->fill_round_rect(r, radius::lg, t.surface_hover.with_alpha(0.5f));
    float titleY = desc.empty() ? r.y + (rowH - 20) * 0.5f : r.y + 10;
    float textW = r.w - 210;
    c->push_clip(Rect(r.x + 18, r.y, textW, rowH));
    c->draw_text_centered(fonts.pick(FontWeight::SemiBold), title, Rect(r.x + 18, titleY, textW, 20),
                          t.text_primary, FontWeight::SemiBold, type::body, TextAlign::Left);
    if (!desc.empty()) {
      c->draw_text_centered(fonts.pick(FontWeight::Regular), desc,
                            Rect(r.x + 18, titleY + 21, textW, 17), t.text_secondary,
                            FontWeight::Regular, type::caption, TextAlign::Left);
    }
    c->pop_clip();
    y += rowH;
    return r;
  };

  // Toggle row: whole row is the hit target (min 58px tall), switch 56x32
  // with an On/Off label so state is unmistakable.
  auto toggle_row = [&](const std::string& title, const std::string& desc, bool& value,
                        const char* id) {
    Rect r = row(title, desc, 62);
    Rect tr(r.right() - 108, r.cy() - 16, 56, 32);
    c->draw_text_centered(fonts.pick(FontWeight::SemiBold), value ? "Enabled" : "Disabled",
                          Rect(tr.x - 84, r.y, 76, r.h), value ? t.accent_text : t.text_primary,
                          FontWeight::SemiBold, type::caption, TextAlign::Right);
    draw_toggle(c, t, tr, value, input.hovered(r), true, id);
    if (click_in(r)) value = !value;
    return r;
  };
  auto divider = [&](const Rect& card, float at_y) {
    c->fill_rect(Rect(card.x + 18, at_y, card.w - 36, 1), t.hairline);
  };

  // --- Appearance ---------------------------------------------------------
  if (section_visible("appearance theme accent color animations dark light")) {
  section_label("APPEARANCE", Icon::Sun);
  {
    Rect card(x, y, w, 62 + 58 + 62);
    draw_card(c, t, card, radius::xl, false);
    Rect r = row("Theme", "Light, dark, or follow your system.", 62);
    Rect seg(card.right() - 292, r.cy() - 20, 272, 40);
    std::string names[3] = {"Light", "Dark", "System"};
    int hoverTheme = -1;
    for (int i = 0; i < 3; ++i) {
      Rect cell(seg.x + seg.w / 3.0f * i, seg.y, seg.w / 3.0f, seg.h);
      if (input.hovered(cell)) hoverTheme = i;
      if (click_in(cell)) mode = ThemeMode(i);
    }
    draw_segmented(c, fonts, t, seg, names, 3, int(mode), hoverTheme);
    divider(card, card.y + 62);
    Rect r2 = row("Accent color", "Pick NewLeaf's highlight colour.", 58);
    for (int i = 0; i < 5; ++i) {
      float sx = card.right() - 252 + i * 46;
      Rect hit(sx - 6, r2.cy() - 21, 42, 42);  // 42px hit target
      Color col = t.dark ? t.accent_for_index(i).lighten(0.22f) : t.accent_for_index(i);
      bool sel = i == settings.accent_index;
      if (input.hovered(hit)) c->fill_circle(hit.cx(), hit.cy(), 19, col.with_alpha(0.16f));
      c->fill_circle(hit.cx(), hit.cy(), 13, col);
      c->fill_ring(hit.cx(), hit.cy(), 13, 1.4f, t.dark ? Color::rgba(0xFFFFFF, 0x80) : Color::rgba(0x1E3A24, 0x2E));
      if (sel) {
        c->fill_ring(hit.cx(), hit.cy(), 18, 2.4f, col);
        draw_icon(c, Icon::Check, Rect(hit.cx() - 7, hit.cy() - 7, 14, 14),
                  Color(255, 255, 255), 2.4f);
      }
      if (click_in(hit)) settings.accent_index = i;
    }
    divider(card, card.y + 120);
    toggle_row("Animations", "Smooth transitions, toggles and menus.", settings.animations,
               "animations");
    y = card.bottom() + 20;
  }
  }

  // --- Updates ------------------------------------------------------------
  if (section_visible("updates automatic checks frequency install pre-releases beta stable")) {
  section_label("UPDATES", Icon::Download);
  {
    Rect card(x, y, w, 62 * 4);
    draw_card(c, t, card, radius::xl, false);
    toggle_row("Automatic checks", "Look for new versions in the background.",
               settings.auto_check, "auto_check");
    divider(card, card.y + 62);
    Rect r2 = row("Check frequency", "How often to check automatically.", 62);
    const int intervals[4] = {6, 12, 24, 168};
    Rect seg(card.right() - 292, r2.cy() - 20, 272, 40);
    std::string ilabels[4] = {"6h", "12h", "Daily", "Weekly"};
    int selInterval = 2, hoverInterval = -1;
    for (int i = 0; i < 4; ++i) {
      if (settings.check_interval_hours == intervals[i]) selInterval = i;
      Rect cell(seg.x + seg.w / 4.0f * i, seg.y, seg.w / 4.0f, seg.h);
      if (input.hovered(cell)) hoverInterval = i;
      if (click_in(cell)) settings.check_interval_hours = intervals[i];
    }
    draw_segmented(c, fonts, t, seg, ilabels, 4, selInterval, hoverInterval);
    divider(card, card.y + 124);
    toggle_row("Install updates automatically",
               "Download the official installer and launch it for you.",
               settings.auto_update_all, "auto_update_all");
    divider(card, card.y + 186);
    toggle_row("Include pre-releases",
               "Check Chrome, Edge and Firefox Beta instead of Stable.",
               settings.include_prerelease, "include_prerelease");
    y = card.bottom() + 20;
  }
  }

  // --- Package managers shortcut ------------------------------------------
  if (section_visible("package managers winget scoop chocolatey npm pip cargo brew")) {
    section_label("PACKAGE MANAGERS", Icon::Package);
    Rect card(x, y, w, 62);
    draw_card(c, t, card, radius::xl, false);
    Rect r = row("Package managers", "Enable sources and check them individually.", 62);
    Rect btn(card.right() - 172, r.cy() - 20, 152, 40);
    draw_button(c, fonts, t, btn, "Open managers", ButtonStyle::Secondary,
                input.hovered(btn), input.hovered(btn) && input.down, Icon::ChevronRight, true,
                true, radius::lg);
    if (click_in(btn)) R.action = ViewAction::OpenManagers;
    y = card.bottom() + 20;
  }

  // --- Notifications --------------------------------------------------------
  if (section_visible("notifications toast summary silent failure success sticky dismiss")) {
  section_label("NOTIFICATIONS", Icon::Bell);
  {
    Rect card(x, y, w, 62 * 7);
    draw_card(c, t, card, radius::xl, false);
    toggle_row("Desktop notifications", "Master switch for all notifications.",
               settings.notifications, "notifications");
    divider(card, card.y + 62);
    toggle_row("Summary when finished", "In-app summary when a batch of updates finishes.",
               settings.notify_summary, "notify_summary");
    divider(card, card.y + 124);
    toggle_row("Updates available", "Notify when new updates are found.",
               settings.notify_updates, "notify_updates");
    divider(card, card.y + 186);
    toggle_row("Silent while running", "No OS notification while an operation is running.",
               settings.notify_silent_running, "notify_silent_running");
    divider(card, card.y + 248);
    toggle_row("Notify on failure", "Tell me when something fails.",
               settings.notify_failure, "notify_failure");
    divider(card, card.y + 310);
    toggle_row("Notify on success", "Tell me when installs and updates succeed.",
               settings.notify_success, "notify_success");
    divider(card, card.y + 372);
    toggle_row("Keep until dismissed", "Update notifications stay on screen until you close them.",
               settings.notify_sticky, "notify_sticky");
    y = card.bottom() + 20;
  }
  }

  // --- Behavior -------------------------------------------------------------
  if (section_visible("behavior launch login tray minimize startup")) {
  section_label("BEHAVIOR", Icon::Settings);
  {
    Rect card(x, y, w, 62 * 2);
    draw_card(c, t, card, radius::xl, false);
    toggle_row("Launch at login", "Start NewLeaf when you sign in.", settings.launch_at_login,
               "launch_at_login");
    divider(card, card.y + 62);
#if defined(_WIN32)
    toggle_row("Minimize to system tray",
               "Tray icon with Open, Check and Quit. Click it to restore.",
               settings.minimize_to_tray, "minimize_to_tray");
#elif defined(__APPLE__)
    toggle_row("Minimize to tray",
               "Hides to the Dock instead of the taskbar area.",
               settings.minimize_to_tray, "minimize_to_tray");
#else
    toggle_row("Minimize to tray",
               "Minimizes out of the way; restore from your taskbar/dock.",
               settings.minimize_to_tray, "minimize_to_tray");
#endif
    y = card.bottom() + 20;
  }
  }

  // --- About --------------------------------------------------------------
  if (section_visible("about version license credits release notes data log folder")) {
  section_label("ABOUT", Icon::Info);
  {
    Rect card(x, y, w, 176);
    draw_card(c, t, card, radius::xl, false);
    Rect mark(card.x + 22, card.y + 22, 52, 52);
    draw_logo(c, mark, t.accent, Color::rgb(0xFFFFFF));
    c->draw_text_centered(fonts.pick(FontWeight::Bold), "NewLeaf",
                          Rect(mark.right() + 16, card.y + 24, 300, 26), t.text_primary,
                          FontWeight::Bold, type::heading, TextAlign::Left);
    c->draw_text_centered(fonts.pick(FontWeight::Regular),
                          std::string("Version ") + NL_VERSION + "  ·  " + platform::os_name() +
                              (sizeof(void*) == 8 ? " 64-bit" : " 32-bit") +
                              "  ·  MIT License",
                          Rect(mark.right() + 16, card.y + 52, card.w - 220, 20),
                          t.text_secondary, FontWeight::Regular, type::caption, TextAlign::Left);
    c->draw_text_centered(fonts.pick(FontWeight::Regular),
                          "Honest software updater — checks Chrome, Edge and Firefox against "
                          "official feeds. Credits: Inter font (SIL OFL), SDL2 (zlib), stb.",
                          Rect(card.x + 22, card.y + 90, card.w - 44, 20), t.text_secondary,
                          FontWeight::Regular, type::caption, TextAlign::Left);
    float bw = (card.w - 44 - 12) / 2.0f;
    Rect notes(card.x + 22, card.y + 120, bw, 40);
    draw_button(c, fonts, t, notes, "View release notes", ButtonStyle::Secondary,
                input.hovered(notes), input.hovered(notes) && input.down, Icon::External, true,
                true, radius::lg);
    if (click_in(notes)) R.action = ViewAction::OpenReleaseNotes;
    Rect folder(card.x + 22 + bw + 12, card.y + 120, bw, 40);
    draw_button(c, fonts, t, folder, "Open data & log folder", ButtonStyle::Secondary,
                input.hovered(folder), input.hovered(folder) && input.down, Icon::Folder, true,
                true, radius::lg);
    if (click_in(folder)) R.action = ViewAction::OpenDataFolder;
    y = card.bottom() + 24;
  }
  }

  float contentH = (y + state.scroll) - (content.y + 8);
  c->pop_clip();

  float maxScroll = std::max(0.0f, contentH - content.h + 16);
  apply_scrollbar_drag(state.scroll, state.scrollbar_drag,
                       Rect(content.x, content.y, content.w - 8, content.h), contentH, content.h,
                       input);
  if (input.wheel != 0.0f && input.hovered(content)) state.scroll -= input.wheel;
  state.scroll = clampf(state.scroll, 0.0f, maxScroll);
  draw_scrollbar(c, t, Rect(content.x, content.y, content.w - 8, content.h), contentH, content.h,
                 state.scroll);
  R.content_height = contentH;
  (void)snap;
  return R;
}

} // namespace nl
