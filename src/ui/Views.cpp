#include "ui/Views.h"

#include "gfx/Font.h"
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
  draw_app_tile(c, fonts, t, tile, a.icon_glyph, uint32_t(std::hash<std::string>{}(a.name)), tileSize * 0.26f);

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
      ver = a.installed_version + "  \u00B7  unknown";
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
    line(meta, row.y + 32, 18, t.text_tertiary, FontWeight::Regular, type::caption, vw + 24);
  } else {
    // Three tidy lines: name / publisher / version transition.
    line(a.name, row.y + 8, 21, t.text_primary, FontWeight::SemiBold, type::body);
    std::string meta = a.publisher.empty() ? category_name(a.category)
                                           : a.publisher + "  \u00B7  " + category_name(a.category);
    line(meta, row.y + 28, 16, t.text_tertiary, FontWeight::Regular, type::caption);

    Color vcol = t.text_secondary;
    std::string vtext;
    switch (a.state) {
      case UpdateState::UpdateAvailable:
        vtext = a.installed_version + "  \u2192  " + a.latest_version;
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
        vtext = "Update status unknown \u00B7 " +
                (a.installed_version.empty() ? std::string("unknown version") : a.installed_version);
        vcol = t.text_tertiary;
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
      draw_icon(c, Icon::X, Rect(ig.x + 8, ig.y + 8, 12, 12), ignore_hover ? t.danger : t.text_tertiary, 1.9f);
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
  c->fill_round_rect(Rect(track.right() - 5, thumbY, 4, thumbH), 2, t.text_tertiary.with_alpha(0.35f));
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
    if (state.filter == 0 && !a.actionable()) continue;
    visible.push_back(&a);
  }
  std::sort(visible.begin(), visible.end(), [&](const InstalledApp* a, const InstalledApp* b) {
    if (state.sort_by_size) return a->download_size > b->download_size;
    return a->name < b->name;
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
  c->draw_text_centered(fonts.pick(FontWeight::Bold), big, Rect(hero.x + 26, hero.y + 20, hero.w - 280, 36),
                        t.text_primary, FontWeight::Bold, type::display, TextAlign::Left);
  c->draw_text_centered(fonts.pick(FontWeight::Regular), sub, Rect(hero.x + 28, hero.y + 58, hero.w - 280, 22),
                        t.text_secondary, FontWeight::Regular, type::body, TextAlign::Left);
  if (snap.scanning) {
    Rect pb(hero.x + 28, hero.y + 86, std::min(320.0f, hero.w - 340), 5);
    draw_progress(c, t, pb, snap.scan_progress, t.accent);
  }

  // Hero actions.
  bool canUpdateAll = available > 0 && !snap.scanning && !snap.updating_all;
  Rect updateAll(hero.right() - 208, hero.y + 14, 180, 42);
  bool hoverAll = input.hovered(updateAll);
  draw_button(c, fonts, t, updateAll, snap.updating_all ? "Opening\u2026" : "Get all updates", ButtonStyle::Primary,
              hoverAll && canUpdateAll, hoverAll && input.down && canUpdateAll, Icon::Download, true, canUpdateAll, radius::lg);
  if (click_in(updateAll) && canUpdateAll) R.action = ViewAction::UpdateAll;

  Rect rescan(hero.right() - 208, hero.y + 62, 180, 32);
  bool hoverRescan = input.hovered(rescan);
  draw_button(c, fonts, t, rescan, "Check again", ButtonStyle::Ghost, hoverRescan, hoverRescan && input.down, Icon::Refresh, true,
              !snap.scanning, radius::lg);
  if (click_in(rescan) && !snap.scanning) R.action = ViewAction::Scan;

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
      c->fill_round_rect(ib, 8, stats[i].tint.with_alpha(0.16f));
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
  std::string labels[3] = {"Available", "All apps", "Ignored"};
  Rect tabs(x, y, 300, 34);
  int hoverTab = -1;
  for (int i = 0; i < 3; ++i) {
    Rect cell(tabs.x + tabs.w / 3.0f * i, tabs.y, tabs.w / 3.0f, tabs.h);
    if (input.hovered(cell)) hoverTab = i;
    if (click_in(cell)) { state.filter = i; state.scroll = 0; }
  }
  draw_segmented(c, fonts, t, tabs, labels, 3, state.filter, hoverTab);

  Rect sortBtn(x + w - 138, y, 138, 34);
  std::string sortLabel = state.sort_by_size ? "Largest first" : "Name (A\u2013Z)";
  bool hoverSort = input.hovered(sortBtn);
  draw_button(c, fonts, t, sortBtn, sortLabel, ButtonStyle::Secondary, hoverSort, hoverSort && input.down, Icon::Sort, true, true,
              radius::lg);
  if (click_in(sortBtn)) state.sort_by_size = !state.sort_by_size;
  y += 34 + 14;

  // --- List card ----------------------------------------------------------
  Rect listCard(x, y, w, content.bottom() - y - 20);
  if (listCard.h < 160) listCard.h = 160;
  draw_card(c, t, listCard, radius::xl, false);

  Rect header(listCard.x, listCard.y, listCard.w, 38);
  const char* listTitle = state.filter == 2 ? "Ignored apps" : (state.filter == 1 ? "All apps" : "Ready to update");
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
      draw_icon(c, Icon::BellOff, ring.inset(14), t.text_tertiary, 1.9f);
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
                            : snap.apps.empty() ? "Use Scan for updates to check this machine."
                            : unknown > 0 ? "Apps with unknown status are in All apps."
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
    Rect cr(cx, y, tw + 26, 32);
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
  Rect sortBox(x + w - 220, y, 220, 32);
  std::string sortLabels[3] = {"Name", "Publisher", "Size"};
  int hoverSort = -1;
  for (int i = 0; i < 3; ++i) {
    Rect cell(sortBox.x + sortBox.w / 3.0f * i, sortBox.y, sortBox.w / 3.0f, sortBox.h);
    if (input.hovered(cell)) hoverSort = i;
    if (click_in(cell)) state.sort_mode = i;
  }
  draw_segmented(c, fonts, t, sortBox, sortLabels, 3, state.sort_mode, hoverSort);
  y += 32 + 16;

  // List card.
  Rect listCard(x, y, w, content.bottom() - y - 20);
  if (listCard.h < 160) listCard.h = 160;
  draw_card(c, t, listCard, radius::xl, false);
  Rect header(listCard.x, listCard.y, listCard.w, 38);
  c->draw_text_centered(fonts.pick(FontWeight::SemiBold), "Installed software",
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
  c->draw_text_centered(fonts.pick(FontWeight::Medium), "Downloads opened",
                        Rect(summary.x + 224, summary.y + 48, 200, 18), t.text_tertiary, FontWeight::Medium,
                        type::caption, TextAlign::Left);
  if (total > 0) {
    Rect bar(summary.x + 430, summary.y + 35, std::min(260.0f, summary.w - 620), 8);
    draw_progress(c, t, bar, float(success) / float(total), t.success, 999, false);
  }

  Rect clear(summary.right() - 154, summary.cy() - 17, 134, 34);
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
    draw_icon(c, Icon::History, ring.inset(14), t.text_tertiary, 1.9f);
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
      draw_app_tile(c, fonts, t, tile, glyph, uint32_t(std::hash<std::string>{}(h.app_name)), 10.0f);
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
// Settings
// ---------------------------------------------------------------------------
ViewResult draw_settings_view(Canvas* c, const UiFonts& fonts, const Theme& t, const Rect& content,
                              Settings& settings, ThemeMode& mode, SettingsViewState& state,
                              const AppSnapshot& snap, InputState& input) {
  ViewResult R;
  c->push_clip(content);
  bool clicked = input.clicked;
  auto click_in = [&](const Rect& r) { return clicked && input.hovered(r); };

  float x = content.x + 28;
  float w = content.w - 56 - 12;
  float y = content.y + 8 - state.scroll;

  auto section_label = [&](const std::string& title) {
    draw_section_label(c, fonts, Rect(x + 4, y, w, 18), title, t.text_tertiary);
    y += 26;
  };

  // Draws a settings row and returns its rect. Toggle controls are placed by the
  // caller so their hit areas line up exactly with the drawn switch.
  auto row = [&](const std::string& title, const std::string& desc, float rowH) {
    Rect r(x, y, w, rowH);
    bool hover = input.hovered(r);
    if (hover) c->fill_round_rect(r, radius::lg, t.surface_hover.with_alpha(0.45f));
    float titleY = desc.empty() ? r.y + (rowH - 20) * 0.5f : r.y + 9;
    float textW = r.w < 760 ? r.w - 356 : r.w - 240;
    c->push_clip(Rect(r.x + 20, r.y, textW, rowH));
    c->draw_text_centered(fonts.pick(FontWeight::Medium), title, Rect(r.x + 20, titleY, textW, 20),
                          t.text_primary, FontWeight::Medium, type::body, TextAlign::Left);
    if (!desc.empty()) {
      c->draw_text_centered(fonts.pick(FontWeight::Regular), desc, Rect(r.x + 20, titleY + 20, textW, 17),
                            t.text_tertiary, FontWeight::Regular, type::caption, TextAlign::Left);
    }
    c->pop_clip();
    y += rowH;
    return r;
  };

  // --- Appearance ---------------------------------------------------------
  section_label("APPEARANCE");
  {
    Rect card(x, y, w, 184);
    draw_card(c, t, card, radius::xl, false);
    Rect r = row("Theme", "Choose how NewLeaf looks. System follows your OS setting.", 64);
    Rect seg(card.right() - 316, r.cy() - 17, 296, 34);
    std::string names[3] = {"Light", "Dark", "System"};
    int hoverTheme = -1;
    for (int i = 0; i < 3; ++i) {
      Rect cell(seg.x + seg.w / 3.0f * i, seg.y, seg.w / 3.0f, seg.h);
      if (input.hovered(cell)) hoverTheme = i;
      if (click_in(cell)) mode = ThemeMode(i);
    }
    draw_segmented(c, fonts, t, seg, names, 3, int(mode), hoverTheme);
    c->fill_rect(Rect(card.x + 20, card.y + 64, card.w - 40, 1), t.hairline);
    Rect r2 = row("Accent color", "NewLeaf green is tuned for clarity in both themes.", 58);
    // Accent swatches: each is a real selectable preference, persisted with
    // the rest of the settings. Theme recomputes its accent roles from it.
    for (int i = 0; i < 5; ++i) {
      float sx = card.right() - 300 + i * 34;
      Rect sw2(sx, r2.cy() - 10, 22, 22);
      Color col = t.accent_for_index(i);
      c->fill_circle(sw2.cx(), sw2.cy(), 10, col);
      bool sel = i == settings.accent_index;
      if (sel) c->fill_ring(sw2.cx(), sw2.cy(), 14, 2.0f, col);
      if (input.hovered(sw2.outset(4))) c->fill_ring(sw2.cx(), sw2.cy(), 12, 1.5f, col.with_alpha(0.5f));
      if (click_in(sw2.outset(4))) settings.accent_index = i;
    }
    c->fill_rect(Rect(card.x + 20, card.y + 122, card.w - 40, 1), t.hairline);
    Rect r3 = row("Animations", "Smooth button, toggle, and screen transitions.", 62);
    Rect tr3(card.right() - 92, r3.cy() - 15, 52, 30);
    draw_toggle(c, t, tr3, settings.animations, input.hovered(tr3), true, "animations");
    if (click_in(tr3) || (click_in(r3) && input.mouse.x < tr3.x - 8)) settings.animations = !settings.animations;
    y = card.bottom() + 20;
  }

  // --- Updates ------------------------------------------------------------
  section_label("UPDATES");
  {
    float cardH = 64 + 64 + 58 + 58;
    Rect card(x, y, w, cardH);
    draw_card(c, t, card, radius::xl, false);
    Rect r1 = row("Automatic checks", "Look for new versions in the background.", 64);
    Rect tr1(card.right() - 92, r1.cy() - 15, 52, 30);
    draw_toggle(c, t, tr1, settings.auto_check, input.hovered(tr1), true, "auto_check");
    if (click_in(tr1) || (click_in(r1) && input.mouse.x < tr1.x - 8)) settings.auto_check = !settings.auto_check;
    c->fill_rect(Rect(card.x + 20, card.y + 64, card.w - 40, 1), t.hairline);

    Rect r2 = row("Check frequency", "How often to scan automatically.", 64);
    const int intervals[4] = {6, 12, 24, 168};
    Rect seg(card.right() - 276, r2.cy() - 16, 256, 32);
    std::string ilabels[4] = {"6h", "12h", "Daily", "Weekly"};
    int selInterval = 2, hoverInterval = -1;
    for (int i = 0; i < 4; ++i) {
      if (settings.check_interval_hours == intervals[i]) selInterval = i;
      Rect cell(seg.x + seg.w / 4.0f * i, seg.y, seg.w / 4.0f, seg.h);
      if (input.hovered(cell)) hoverInterval = i;
      if (click_in(cell)) settings.check_interval_hours = intervals[i];
    }
    draw_segmented(c, fonts, t, seg, ilabels, 4, selInterval, hoverInterval);
    c->fill_rect(Rect(card.x + 20, card.y + 128, card.w - 40, 1), t.hairline);

    Rect r3 = row("Install updates automatically", "Not available yet \u2014 NewLeaf opens official downloads.", 58);
    Rect tr3(card.right() - 92, r3.cy() - 15, 52, 30);
    draw_toggle(c, t, tr3, false, false, false, "auto_update_all");  // not implemented yet
    c->fill_rect(Rect(card.x + 20, card.y + 186, card.w - 40, 1), t.hairline);

    Rect r4 = row("Include pre-releases", "Not available yet \u2014 version feeds are stable-only.", 58);
    Rect tr4(card.right() - 92, r4.cy() - 15, 52, 30);
    draw_toggle(c, t, tr4, false, false, false, "include_prerelease");  // stable feeds only
    y = card.bottom() + 22;
  }

  // --- Notifications ------------------------------------------------------
  section_label("NOTIFICATIONS");
  {
    Rect card(x, y, w, 180);
    draw_card(c, t, card, radius::xl, false);
    Rect r1 = row("Desktop notifications", "Tell me when new updates are ready.", 64);
    Rect tr1(card.right() - 92, r1.cy() - 15, 52, 30);
    draw_toggle(c, t, tr1, settings.notifications, input.hovered(tr1), true, "notifications");
    if (click_in(tr1) || (click_in(r1) && input.mouse.x < tr1.x - 8)) settings.notifications = !settings.notifications;
    c->fill_rect(Rect(card.x + 20, card.y + 64, card.w - 40, 1), t.hairline);
    Rect rLaunch = row("Launch at login", "Start NewLeaf when you sign in.", 58);
    Rect trLaunch(card.right() - 92, rLaunch.cy() - 15, 52, 30);
    draw_toggle(c, t, trLaunch, settings.launch_at_login, input.hovered(trLaunch), true, "launch_at_login");
    if (click_in(trLaunch) || (click_in(rLaunch) && input.mouse.x < trLaunch.x - 8))
      settings.launch_at_login = !settings.launch_at_login;
    c->fill_rect(Rect(card.x + 20, card.y + 122, card.w - 40, 1), t.hairline);
    Rect r2 = row("Minimize to tray", "Not available yet \u2014 no tray icon on this build.", 58);
    Rect tr2(card.right() - 92, r2.cy() - 15, 52, 30);
    draw_toggle(c, t, tr2, false, false, false, "minimize_to_tray");  // no tray implementation yet
    y = card.bottom() + 22;
  }

  // --- About --------------------------------------------------------------
  section_label("ABOUT");
  {
    Rect card(x, y, w, 100);
    draw_card(c, t, card, radius::xl, false);
    Rect mark(card.x + 22, card.cy() - 22, 44, 44);
    draw_logo(c, mark, t.accent, Color::rgb(0xFFFFFF));
    c->draw_text_centered(fonts.pick(FontWeight::Bold), "NewLeaf", Rect(mark.right() + 16, card.y + 24, 240, 24),
                          t.text_primary, FontWeight::Bold, type::heading, TextAlign::Left);
    c->draw_text_centered(fonts.pick(FontWeight::Regular),
                          std::string("Version ") + NL_VERSION + "  \u00B7  " + platform::os_name() +
                              (sizeof(void*) == 8 ? " 64-bit" : " 32-bit"),
                          Rect(mark.right() + 16, card.y + 50, 420, 20), t.text_tertiary,
                          FontWeight::Regular, type::caption, TextAlign::Left);
    Rect link(card.right() - 178, card.cy() - 16, 158, 32);
    draw_button(c, fonts, t, link, "View release notes", ButtonStyle::Ghost, input.hovered(link),
                input.hovered(link) && input.down, Icon::External, true, true, radius::lg);
    if (click_in(link)) R.action = ViewAction::OpenReleaseNotes;
    y = card.bottom() + 28;
  }

  float contentH = (y + state.scroll) - (content.y + 8);
  c->pop_clip();

  // Scroll support.
  float maxScroll = std::max(0.0f, contentH - content.h + 16);
  apply_scrollbar_drag(state.scroll, state.scrollbar_drag, Rect(content.x, content.y, content.w - 8, content.h),
                       contentH, content.h, input);
  if (input.wheel != 0.0f && input.hovered(content)) state.scroll -= input.wheel;
  state.scroll = clampf(state.scroll, 0.0f, maxScroll);
  draw_scrollbar(c, t, Rect(content.x, content.y, content.w - 8, content.h), contentH, content.h, state.scroll);
  R.content_height = contentH;
  (void)snap;
  return R;
}

} // namespace nl
