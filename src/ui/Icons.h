// NewLeaf — a compact, hand-tuned vector icon set drawn with the Canvas.
// Icons are stroke-based on a 24x24 grid and scale cleanly to any pixel size.
#pragma once

#include "gfx/Types.h"

namespace nl {

class Canvas;

enum class Icon {
  Leaf,
  Refresh,
  Shield,
  Clock,
  History,
  Settings,
  Sliders,
  Download,
  Check,
  CheckCircle,
  X,
  Plus,
  Trash,
  Search,
  Sun,
  Moon,
  Monitor,
  Bell,
  BellOff,
  ArrowUp,
  ArrowDownRight,
  ChevronDown,
  ChevronRight,
  ChevronLeft,
  Sparkle,
  Package,
  Globe,
  Info,
  Alert,
  Filter,
  Sort,
  Close,
  External,
  Stop,
  Play,
  Pause,
  More,
  Star,
  Zap,
  BellRing,
  Folder,
  Cpu,
  Lock,
  Rocket,
  Wifi,
};

// Draw icon centered in `box` at the given stroke color/width.
void draw_icon(Canvas* c, Icon icon, const Rect& box, Color color, float stroke = 1.8f);

// Draw the NewLeaf mark (the app logo) inside box: a stylized leaf.
void draw_logo(Canvas* c, const Rect& box, Color primary, Color secondary);

} // namespace nl
