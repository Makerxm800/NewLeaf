use serde::{Deserialize, Serialize};
use std::path::PathBuf;

pub fn config_dir() -> PathBuf {
    if let Ok(p) = std::env::var("NEWLEAF_CONFIG_DIR") { if !p.is_empty() { return PathBuf::from(p); } }
    #[cfg(windows)] { if let Ok(p) = std::env::var("APPDATA") { return PathBuf::from(p).join("NewLeaf"); } }
    #[cfg(target_os = "macos")] { if let Ok(h) = std::env::var("HOME") { return PathBuf::from(h).join("Library/Application Support/NewLeaf"); } }
    if let Ok(p) = std::env::var("XDG_CONFIG_HOME") { if !p.is_empty() { return PathBuf::from(p).join("NewLeaf"); } }
    PathBuf::from(std::env::var("HOME").unwrap_or_else(|_| ".".into())).join(".config/NewLeaf")
}

/// Fresh-install defaults: consequential toggles OFF (auto-install, tray, launch-at-login, pre-releases).
#[derive(Clone, Debug, Serialize, Deserialize)]
#[serde(default)]
pub struct Settings {
    pub appearance: String,          // "Dark" | "Light" | "Device"
    pub style: String,               // Style · Optional name, "" = none
    pub auto_check: bool,
    pub check_interval_hours: u32,   // 6 | 12 | 24 | 168
    pub last_auto_check: i64,
    pub notifications: bool,
    pub auto_install: bool,          // OFF fresh
    pub include_prerelease: bool,    // OFF fresh (Beta channel)
    pub minimize_to_tray: bool,      // OFF fresh
    pub launch_at_login: bool,       // OFF fresh
    pub animations: bool,
    pub sort_mode: i32,
    pub disabled_managers: Vec<String>,
    pub ignored_apps: Vec<String>,
    pub notify_summary: bool, pub notify_updates: bool, pub notify_silent_running: bool,
    pub notify_failure: bool, pub notify_success: bool, pub notify_sticky: bool,
    // migration sources from v1.x
    #[serde(skip_serializing)] pub theme_mode: Option<i32>,
    #[serde(skip_serializing)] pub accent_index: Option<i32>,
}
impl Default for Settings {
    fn default() -> Self { Self {
        appearance: "Device".into(), style: String::new(), auto_check: true, check_interval_hours: 24,
        last_auto_check: 0, notifications: true, auto_install: false, include_prerelease: false,
        minimize_to_tray: false, launch_at_login: false, animations: true, sort_mode: 0,
        disabled_managers: vec![], ignored_apps: vec![],
        notify_summary: true, notify_updates: true, notify_silent_running: false,
        notify_failure: true, notify_success: true, notify_sticky: false,
        theme_mode: None, accent_index: None } }
}
impl Settings {
    pub fn manager_enabled(&self, id: &str) -> bool { !self.disabled_managers.iter().any(|m| m == id) }
    pub fn set_manager_enabled(&mut self, id: &str, on: bool) {
        self.disabled_managers.retain(|m| m != id);
        if !on { self.disabled_managers.push(id.to_string()); }
    }
    pub fn migrate(mut self) -> Self {
        if let Some(t) = self.theme_mode.take() {
            self.appearance = match t { 0 => "Light", 1 => "Dark", _ => "Device" }.into();
        }
        if let Some(a) = self.accent_index.take() {
            self.style = ["", "Meadow", "Ocean", "Sunset", "Violet"].get(a as usize).copied().unwrap_or("").into();
        }
        if !["Dark", "Light", "Device"].contains(&self.appearance.as_str()) { self.appearance = "Device".into(); }
        if ![6, 12, 24, 168].contains(&self.check_interval_hours) { self.check_interval_hours = 24; }
        self
    }
    pub fn load() -> Self { Self::load_from(&config_dir().join("settings.json")) }
    pub fn load_from(path: &std::path::Path) -> Self {
        match std::fs::read_to_string(path) {
            Ok(text) => serde_json::from_str::<Settings>(&text).map(|s| s.migrate()).unwrap_or_else(|e| {
                crate::log_line(&format!("settings.json corrupt ({e}); using defaults, original kept as .bak"));
                let _ = std::fs::copy(path, path.with_extension("json.bak"));
                Settings::default()
            }),
            Err(_) => Settings::default(),
        }
    }
    pub fn save(&self) -> Result<(), String> { self.save_to(&config_dir().join("settings.json")) }
    pub fn save_to(&self, path: &std::path::Path) -> Result<(), String> {
        if let Some(parent) = path.parent() { std::fs::create_dir_all(parent).map_err(|e| e.to_string())?; }
        let tmp = path.with_extension("json.tmp");
        std::fs::write(&tmp, serde_json::to_string_pretty(self).unwrap()).map_err(|e| e.to_string())?;
        std::fs::rename(&tmp, path).map_err(|e| e.to_string())
    }
    pub fn auto_check_due(&self, now: i64) -> bool {
        self.auto_check && (self.last_auto_check <= 0 || now - self.last_auto_check >= (self.check_interval_hours as i64) * 3600)
    }
}

pub fn load_history() -> Vec<crate::model::HistoryEntry> {
    let path = config_dir().join("history.json");
    match std::fs::read_to_string(&path) {
        Ok(t) => serde_json::from_str(&t).unwrap_or_else(|e| {
            crate::log_line(&format!("history.json corrupt ({e}); starting fresh, original kept as .bak"));
            let _ = std::fs::copy(&path, path.with_extension("json.bak")); vec![] }),
        Err(_) => vec![],
    }
}
pub fn save_history(h: &[crate::model::HistoryEntry]) {
    let path = config_dir().join("history.json");
    if let Some(p) = path.parent() { let _ = std::fs::create_dir_all(p); }
    let capped: Vec<_> = h.iter().take(500).collect();
    let tmp = path.with_extension("json.tmp");
    if std::fs::write(&tmp, serde_json::to_string_pretty(&capped).unwrap_or_default()).is_ok() {
        let _ = std::fs::rename(&tmp, &path);
    }
}
