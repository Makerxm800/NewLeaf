use serde::{Deserialize, Serialize};
use std::cmp::Ordering;

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub enum UpdateState { UpToDate, UpdateAvailable, Downloading, Installing, Done, Failed, OpenedExternal, Ignored, Unknown }
impl UpdateState {
    pub fn label(&self) -> &'static str { match self {
        Self::UpToDate => "Up to date", Self::UpdateAvailable => "Update available",
        Self::Downloading => "Downloading", Self::Installing => "Installing", Self::Done => "Done",
        Self::Failed => "Failed", Self::OpenedExternal => "Opened", Self::Ignored => "Ignored",
        Self::Unknown => "Unknown" } }
}

#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub struct InstalledApp {
    pub id: String, pub name: String, pub publisher: String, pub category: String,
    pub installed_version: String, pub latest_version: String, pub install_path: String,
    pub icon_source: String, pub channel: String, pub feed_note: String, pub source: String,
    pub update_url: String, pub installer_url: String, pub is_demo: bool,
    pub download_size: u64, pub installed_size: u64, pub is_ignored: bool,
    pub last_checked: i64, pub state: UpdateState, pub progress: f32, pub error: String,
}
impl Default for UpdateState { fn default() -> Self { Self::Unknown } }
impl InstalledApp {
    pub fn has_update(&self) -> bool { matches!(self.state, UpdateState::UpdateAvailable | UpdateState::Downloading | UpdateState::Installing | UpdateState::Failed) }
    pub fn actionable(&self) -> bool { matches!(self.state, UpdateState::UpdateAvailable | UpdateState::Failed) && !self.is_ignored }
    pub fn glyph(&self) -> String { self.name.chars().filter(|c| c.is_alphanumeric()).take(1).collect::<String>().to_uppercase() }
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct HistoryEntry { pub when: i64, pub app_id: String, pub app_name: String,
    pub from_version: String, pub to_version: String, pub success: bool, pub note: String }

#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub enum ManagerState { Ready, Disabled, NotFound, Failed, Checking }
impl ManagerState { pub fn label(&self) -> &'static str { match self {
    Self::Ready => "Ready", Self::Disabled => "Disabled", Self::NotFound => "Not found",
    Self::Failed => "Failed", Self::Checking => "Checking" } } }

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct PackageManager { pub id: String, pub name: String, pub description: String,
    pub docs_url: String, pub enabled: bool, pub state: ManagerState, pub version: String,
    pub path: String, pub error: String, pub package_count: i64, pub last_check: i64,
    pub supports_search: bool, pub supports_outdated: bool }

#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct ManagerPackage { pub manager_id: String, pub id: String, pub name: String,
    pub installed_version: String, pub latest_version: String, pub description: String }

#[derive(Clone, Debug, Default)]
pub struct Version { pub parts: Vec<u64>, pub prerelease: String, pub raw: String, pub valid: bool }
impl Version {
    pub fn parse(s: &str) -> Self {
        let raw = s.trim().trim_start_matches(['v', 'V']).to_string();
        let (core, pre) = match raw.split_once('-') { Some((a, b)) => (a, b.to_string()), None => (raw.as_str(), String::new()) };
        let core = core.split('+').next().unwrap_or("");
        let mut parts = Vec::new(); let mut valid = !core.is_empty();
        for p in core.split('.') {
            let digits: String = p.chars().take_while(|c| c.is_ascii_digit()).collect();
            if digits.is_empty() { valid = false; break; }
            parts.push(digits.parse().unwrap_or(0));
        }
        let valid = valid && !parts.is_empty();
        Self { parts, prerelease: pre, raw: s.trim().to_string(), valid }
    }
}
impl Ord for Version {
    fn cmp(&self, o: &Self) -> Ordering {
        let n = self.parts.len().max(o.parts.len());
        for i in 0..n { let a = self.parts.get(i).copied().unwrap_or(0); let b = o.parts.get(i).copied().unwrap_or(0);
            if a != b { return a.cmp(&b); } }
        match (self.prerelease.is_empty(), o.prerelease.is_empty()) {
            (true, false) => Ordering::Greater, (false, true) => Ordering::Less,
            _ => self.prerelease.cmp(&o.prerelease) }
    }
}
impl PartialOrd for Version { fn partial_cmp(&self, o: &Self) -> Option<Ordering> { Some(self.cmp(o)) } }
impl PartialEq for Version { fn eq(&self, o: &Self) -> bool { self.cmp(o) == Ordering::Equal } }
impl Eq for Version {}
pub fn is_newer(installed: &str, latest: &str) -> bool {
    let (a, b) = (Version::parse(installed), Version::parse(latest));
    a.valid && b.valid && b > a
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum SortMode { Status, NameAsc, NameDesc, Version, Checked }
impl SortMode { pub fn from_i32(i: i32) -> Self { match i { 1 => Self::NameAsc, 2 => Self::NameDesc, 3 => Self::Version, 4 => Self::Checked, _ => Self::Status } }
    pub fn label(&self) -> &'static str { match self { Self::Status => "Status", Self::NameAsc => "Name A–Z", Self::NameDesc => "Name Z–A", Self::Version => "Version", Self::Checked => "Last checked" } } }

pub fn sort_apps(apps: &mut [InstalledApp], mode: SortMode) {
    fn rank(a: &InstalledApp) -> u8 { match a.state { UpdateState::UpdateAvailable => 0, UpdateState::Failed => 1,
        UpdateState::Downloading | UpdateState::Installing => 2, UpdateState::UpToDate => 3,
        UpdateState::Unknown => 4, _ => 5 } }
    apps.sort_by(|a, b| match mode {
        SortMode::Status => rank(a).cmp(&rank(b)).then(a.name.to_lowercase().cmp(&b.name.to_lowercase())),
        SortMode::NameAsc => a.name.to_lowercase().cmp(&b.name.to_lowercase()),
        SortMode::NameDesc => b.name.to_lowercase().cmp(&a.name.to_lowercase()),
        SortMode::Version => Version::parse(&b.installed_version).cmp(&Version::parse(&a.installed_version)),
        SortMode::Checked => b.last_checked.cmp(&a.last_checked),
    });
}
pub fn filter_apps<'a>(apps: &'a [InstalledApp], query: &str, filter: &str) -> Vec<&'a InstalledApp> {
    let q = query.to_lowercase();
    apps.iter().filter(|a| {
        (q.is_empty() || a.name.to_lowercase().contains(&q) || a.publisher.to_lowercase().contains(&q))
        && match filter { "Updates" => a.has_update(), "Up to date" => a.state == UpdateState::UpToDate,
            "Unknown" => a.state == UpdateState::Unknown, "Ignored" => a.is_ignored, _ => true }
    }).collect()
}
pub fn format_bytes(b: u64) -> String {
    if b == 0 { return String::new(); }
    const U: [&str; 5] = ["B", "KB", "MB", "GB", "TB"]; let mut v = b as f64; let mut i = 0;
    while v >= 1024.0 && i < 4 { v /= 1024.0; i += 1; }
    if i == 0 { format!("{b} B") } else { format!("{v:.1} {}", U[i]) }
}
pub fn now_unix() -> i64 { std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0) }
pub fn format_relative(when: i64) -> String {
    if when <= 0 { return "Never".into(); }
    let d = now_unix() - when;
    if d < 60 { "Just now".into() } else if d < 3600 { format!("{} min ago", d / 60) }
    else if d < 86400 { format!("{} h ago", d / 3600) } else { format!("{} d ago", d / 86400) }
}
pub fn format_date(when: i64) -> String {
    if when <= 0 { return String::new(); }
    // civil-from-days (Howard Hinnant algorithm), UTC
    let days = when.div_euclid(86400); let secs = when.rem_euclid(86400);
    let z = days + 719468; let era = z.div_euclid(146097); let doe = z.rem_euclid(146097);
    let yoe = (doe - doe/1460 + doe/36524 - doe/146096) / 365; let y = yoe + era * 400;
    let doy = doe - (365*yoe + yoe/4 - yoe/100); let mp = (5*doy + 2)/153;
    let d = doy - (153*mp+2)/5 + 1; let m = if mp < 10 { mp + 3 } else { mp - 9 };
    let y = if m <= 2 { y + 1 } else { y };
    format!("{y:04}-{m:02}-{d:02} {:02}:{:02}", secs/3600, (secs%3600)/60)
}
