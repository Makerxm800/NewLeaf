#[derive(Clone, Copy, Debug)]
pub struct Palette {
    pub bg: (u8,u8,u8), pub surface: (u8,u8,u8), pub surface2: (u8,u8,u8), pub border: (u8,u8,u8),
    pub text: (u8,u8,u8), pub muted: (u8,u8,u8), pub accent: (u8,u8,u8), pub on_accent: (u8,u8,u8),
    pub good: (u8,u8,u8), pub warn: (u8,u8,u8), pub bad: (u8,u8,u8),
    pub frame: (u8,u8,u8), pub titlebar: (u8,u8,u8), pub sidebar: (u8,u8,u8),
    pub toggle_off: (u8,u8,u8), pub input: (u8,u8,u8),
}
pub struct StyleDef { pub name: &'static str, pub is_new: bool,
    pub accent_dark: (u8,u8,u8), pub accent_light: (u8,u8,u8),
    pub tint_dark: (u8,u8,u8), pub tint_light: (u8,u8,u8) }
/// Style · Optional list (one unseparated list). New styles tagged NEW in the UI.
pub const STYLES: &[StyleDef] = &[
    StyleDef { name: "Meadow",   is_new: false, accent_dark:(74,222,128),  accent_light:(21,128,61),  tint_dark:(16,32,22),   tint_light:(232,245,236) },
    StyleDef { name: "Ocean",    is_new: false, accent_dark:(56,189,248),  accent_light:(3,105,161),  tint_dark:(10,28,42),   tint_light:(230,242,250) },
    StyleDef { name: "Sunset",   is_new: false, accent_dark:(251,146,60),  accent_light:(194,65,12),  tint_dark:(40,24,12),   tint_light:(253,240,228) },
    StyleDef { name: "Violet",   is_new: false, accent_dark:(167,139,250), accent_light:(109,40,217), tint_dark:(30,20,52),   tint_light:(240,234,253) },
    StyleDef { name: "Crimson",  is_new: true,  accent_dark:(248,113,113), accent_light:(185,28,28),  tint_dark:(46,14,16),   tint_light:(253,234,234) },
    StyleDef { name: "Graphite", is_new: true,  accent_dark:(203,213,225), accent_light:(51,65,85),   tint_dark:(24,27,32),   tint_light:(238,241,245) },
    StyleDef { name: "Ice",      is_new: true,  accent_dark:(165,243,252), accent_light:(14,116,144), tint_dark:(12,34,40),   tint_light:(232,250,252) },
    StyleDef { name: "Rose",     is_new: true,  accent_dark:(249,168,212), accent_light:(190,24,93),  tint_dark:(44,16,32),   tint_light:(253,236,244) },
    StyleDef { name: "Forest",   is_new: true,  accent_dark:(52,211,153),  accent_light:(6,95,70),    tint_dark:(8,34,26),    tint_light:(228,246,238) },
    StyleDef { name: "Amber",    is_new: true,  accent_dark:(252,211,77),  accent_light:(180,83,9),   tint_dark:(42,32,8),    tint_light:(254,246,224) },
];
fn mix(a:(u8,u8,u8), b:(u8,u8,u8), t:f32) -> (u8,u8,u8) {
    let f = |x:u8,y:u8| (x as f32 + (y as f32 - x as f32)*t).round() as u8;
    (f(a.0,b.0), f(a.1,b.1), f(a.2,b.2))
}
/// Every theme repaints borders AND the outside window frame/titlebar.
pub fn palette(dark: bool, style_name: &str) -> Palette {
    let style = STYLES.iter().find(|s| s.name == style_name);
    if dark {
        let accent = style.map(|s| s.accent_dark).unwrap_or((74,222,128));
        let tint = style.map(|s| s.tint_dark).unwrap_or((18,24,20));
        Palette {
            bg: mix((15,18,16), tint, 0.55), surface: mix((26,31,28), tint, 0.45),
            surface2: mix((36,42,38), tint, 0.4), border: mix(accent, (30,36,32), 0.62),
            text: (243,247,244), muted: (178,190,182), accent, on_accent: (8,20,12),
            good: (74,222,128), warn: (251,191,36), bad: (248,113,113),
            frame: mix(accent, (10,13,11), 0.78), titlebar: mix((12,15,13), tint, 0.6),
            sidebar: mix((19,24,21), tint, 0.5), toggle_off: (92,104,97), input: mix((22,27,24), tint, 0.4),
        }
    } else {
        let accent = style.map(|s| s.accent_light).unwrap_or((21,128,61));
        let tint = style.map(|s| s.tint_light).unwrap_or((240,246,241));
        Palette {
            bg: mix((247,249,247), tint, 0.5), surface: (255,255,255),
            surface2: mix((238,242,239), tint, 0.55), border: mix(accent, (205,214,208), 0.55),
            text: (17,24,20), muted: (71,85,78), accent, on_accent: (255,255,255),
            good: (21,128,61), warn: (180,83,9), bad: (185,28,28),
            frame: mix(accent, (232,238,234), 0.62), titlebar: mix((255,255,255), tint, 0.65),
            sidebar: mix((241,245,242), tint, 0.55), toggle_off: (148,163,154), input: (255,255,255),
        }
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    fn lum(c:(u8,u8,u8)) -> f32 { let f=|v:u8|{let v=v as f32/255.0; if v<=0.03928 {v/12.92} else {((v+0.055)/1.055).powf(2.4)}};
        0.2126*f(c.0)+0.7152*f(c.1)+0.0722*f(c.2) }
    fn contrast(a:(u8,u8,u8),b:(u8,u8,u8))->f32{let (x,y)=(lum(a),lum(b));(x.max(y)+0.05)/(x.min(y)+0.05)}
    #[test] fn every_theme_readable_both_modes() {
        for dark in [true,false] { for name in ["", "Meadow","Ocean","Sunset","Violet","Crimson","Graphite","Ice","Rose","Forest","Amber"] {
            let p = palette(dark, name);
            assert!(contrast(p.text,p.bg) > 7.0, "{name} dark={dark} text/bg {}", contrast(p.text,p.bg));
            assert!(contrast(p.text,p.surface) > 7.0, "{name} dark={dark} text/surface");
            assert!(contrast(p.muted,p.bg) > 4.5, "{name} dark={dark} muted/bg {}", contrast(p.muted,p.bg));
            assert!(contrast(p.muted,p.surface) > 4.5, "{name} dark={dark} muted/surface {}", contrast(p.muted,p.surface));
            assert!(contrast(p.accent,p.bg) > 3.0, "{name} dark={dark} accent/bg {}", contrast(p.accent,p.bg));
            assert!(contrast(p.toggle_off,p.surface) > 2.0, "{name} dark={dark} toggle off visible");
            assert_ne!(p.border, p.bg); assert_ne!(p.frame, p.bg);
        } }
    }
    #[test] fn frame_follows_mode_and_style() {
        assert!(lum(palette(true,"").frame) < 0.05, "dark frame must be dark");
        assert!(lum(palette(false,"").frame) > 0.4, "light frame must be light");
        assert_ne!(palette(true,"Crimson").frame, palette(true,"Ocean").frame);
        assert_ne!(palette(true,"Crimson").border, palette(true,"").border);
    }
}
