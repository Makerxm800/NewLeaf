import re, io, sys

# --- Views.cpp -------------------------------------------------------------
p = 'src/ui/Views.cpp'
s = io.open(p, encoding='utf-8').read()

s = s.replace("""  if (state.filter == 2) {
    visible.clear();
    for (const auto* a : ignored) {
      visible.push_back(a);
    }
  }""", """  if (state.filter == 2) {
    visible.clear();
    for (const auto* a : ignored) visible.push_back(a);
  } else if (state.filter == 1) {
    visible.clear();
    for (const auto& a : snap.apps) {
      if (matches_search(a, search)) visible.push_back(&a);
    }
  }""")

s = s.replace("""  c->draw_text_centered(fonts.pick(FontWeight::SemiBold),
                        state.filter == 2 ? "Ignored apps" : "Ready to update",""",
"""  const char* listTitle = state.filter == 2 ? "Ignored apps"
                                              : (state.filter == 1 ? "All apps" : "Ready to update");
  c->draw_text_centered(fonts.pick(FontWeight::SemiBold), listTitle,""")

# bottom padding inside list cards
s = s.replace("Rect rowsArea(listCard.x, header.bottom(), listCard.w, listCard.h - header.h);",
              "Rect rowsArea(listCard.x, header.bottom(), listCard.w, listCard.h - header.h - 10);")

io.open(p, 'w', encoding='utf-8').write(s)

# --- Icons.cpp : new logo --------------------------------------------------
p = 'src/ui/Icons.cpp'
s = io.open(p, encoding='utf-8').read()
start = s.index('void draw_logo(')
end = s.index('} // namespace nl')
new = '''void draw_logo(Canvas* c, const Rect& box, Color primary, Color secondary) {
  float s = std::min(box.w, box.h);
  Rect badge(box.cx() - s * 0.5f, box.cy() - s * 0.5f, s, s);
  float r = s * 0.30f;

  // Badge with a soft vertical gradient for a little depth.
  c->fill_round_rect(badge, r, Gradient{primary.lighten(0.10f), primary.darken(0.06f)});
  c->fill_round_rect(Rect(badge.x, badge.y, badge.w, badge.h * 0.46f), Corners(r, r, 0, 0),
                     Color::rgba(0xFFFFFF, 0x1C));

  // A leaf made from two mirrored quadratic curves, stem at lower-left.
  float cx = badge.cx(), cy = badge.cy();
  const int N = 22;
  Vec2 p0(-0.30f, 0.32f);
  Vec2 p1(0.32f, -0.32f);
  Vec2 ctrlA(0.36f, 0.30f);
  Vec2 ctrlB(-0.10f, -0.38f);
  std::vector<Vec2> leaf;
  auto toPx = [&](Vec2 v) { return Vec2(cx + v.x * s, cy + v.y * s); };
  for (int i = 0; i <= N; ++i) {
    float t = float(i) / N, u = 1.0f - t;
    leaf.push_back(toPx(Vec2(u * u * p0.x + 2 * u * t * ctrlA.x + t * t * p1.x,
                             u * u * p0.y + 2 * u * t * ctrlA.y + t * t * p1.y)));
  }
  for (int i = N; i >= 0; --i) {
    float t = float(i) / N, u = 1.0f - t;
    leaf.push_back(toPx(Vec2(u * u * p0.x + 2 * u * t * ctrlB.x + t * t * p1.x,
                             u * u * p0.y + 2 * u * t * ctrlB.y + t * t * p1.y)));
  }
  c->fill_polygon(leaf.data(), int(leaf.size()), secondary);
  c->draw_line(toPx(Vec2(-0.24f, 0.27f)), toPx(Vec2(0.24f, -0.24f)), std::max(1.0f, s * 0.05f),
               primary.with_alpha(0.5f));
}

'''
s = s[:start] + new + s[end:]
io.open(p, 'w', encoding='utf-8').write(s)

# --- harness timestamps ----------------------------------------------------
p = 'tools/harness.cpp'
s = io.open(p, encoding='utf-8').read()
s = s.replace('snap.last_scan = 1706700000;', 'snap.last_scan = std::time(nullptr) - 900;')
s = s.replace('e.when = 1706700000 - i * 86400 * 2;', 'e.when = std::time(nullptr) - 3600 - i * 86400 * 2;')
if '#include <ctime>' not in s:
    s = s.replace('#include <string>', '#include <ctime>\n#include <string>')
io.open(p, 'w', encoding='utf-8').write(s)
print('patched')
