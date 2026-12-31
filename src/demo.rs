//! Screenshot/video harness data ONLY. Never used by a real scan.
use crate::model::*;
fn app(name: &str, publisher: &str, cat: &str, cur: &str, latest: &str, state: UpdateState, note: &str) -> InstalledApp {
    InstalledApp { id: format!("demo:{name}"), name: name.into(), publisher: publisher.into(), category: cat.into(),
        installed_version: cur.into(), latest_version: latest.into(), state, feed_note: note.into(),
        channel: "Stable".into(), is_demo: true, last_checked: now_unix() - 600, ..Default::default() }
}
pub fn demo_apps() -> Vec<InstalledApp> {
    vec![
        app("Google Chrome", "Google", "Browser", "143.0.7499.40", "143.0.7499.109", UpdateState::UpdateAvailable, ""),
        app("Mozilla Firefox", "Mozilla", "Browser", "146.0", "146.0.1", UpdateState::UpdateAvailable, ""),
        app("Microsoft Edge", "Microsoft", "Browser", "143.0.3650.80", "143.0.3650.80", UpdateState::UpToDate, ""),
        app("Visual Studio Code", "Microsoft", "Developer", "1.107.0", "", UpdateState::Unknown, "No official version feed for this app yet"),
        app("VLC media player", "VideoLAN", "Media", "3.0.21", "", UpdateState::Unknown, "No official version feed for this app yet"),
        app("Discord", "Discord Inc.", "Communication", "1.0.9216", "", UpdateState::Unknown, "No official version feed for this app yet"),
        app("Git", "The Git Development Community", "Developer", "2.52.0", "", UpdateState::Unknown, "No official version feed for this app yet"),
        { let mut a = app("Spotify", "Spotify AB", "Media", "1.2.74.477", "", UpdateState::Ignored, ""); a.is_ignored = true; a },
    ]
}
pub fn demo_managers() -> Vec<PackageManager> {
    let mut ms = crate::managers::catalog();
    for (i, m) in ms.iter_mut().enumerate() {
        match i % 4 { 0 => { m.state = ManagerState::Ready; m.version = "1.12.350".into(); m.package_count = 14; }
            1 => { m.state = ManagerState::Ready; m.version = "2.4.1".into(); m.package_count = 6; }
            2 => { m.state = ManagerState::NotFound; m.error = "not on PATH".into(); }
            _ => { m.state = ManagerState::Ready; m.version = "10.9.2".into(); m.package_count = 23; } }
        m.last_check = now_unix() - 900;
    }
    if let Some(m) = ms.iter_mut().find(|m| m.id == "installer") { m.state = ManagerState::Ready; m.version = "built-in".into(); }
    ms
}
pub fn demo_outdated() -> Vec<ManagerPackage> {
    let first = crate::managers::catalog().first().map(|m| m.id.clone()).unwrap_or_default();
    vec![
        ManagerPackage { manager_id: first.clone(), id: "curl".into(), name: "curl".into(), installed_version: "8.11.0".into(), latest_version: "8.14.1".into(), description: String::new() },
        ManagerPackage { manager_id: first.clone(), id: "vlc".into(), name: "VLC".into(), installed_version: "3.0.21".into(), latest_version: "3.0.23".into(), description: String::new() },
        ManagerPackage { manager_id: "npm".into(), id: "typescript".into(), name: "typescript".into(), installed_version: "5.7.2".into(), latest_version: "5.9.3".into(), description: String::new() },
    ]
}
pub fn demo_discover() -> Vec<ManagerPackage> {
    let first = crate::managers::catalog().first().map(|m| m.id.clone()).unwrap_or_default();
    vec![
        ManagerPackage { manager_id: first.clone(), id: "firefox".into(), name: "Mozilla Firefox".into(), installed_version: String::new(), latest_version: "146.0.1".into(), description: "Fast, private web browser".into() },
        ManagerPackage { manager_id: first, id: "p7zip-full".into(), name: "7-Zip".into(), installed_version: "16.02".into(), latest_version: "23.01".into(), description: "File archiver".into() },
        ManagerPackage { manager_id: "npm".into(), id: "prettier".into(), name: "prettier".into(), installed_version: String::new(), latest_version: "3.7.4".into(), description: "Opinionated code formatter".into() },
    ]
}
pub fn demo_history() -> Vec<HistoryEntry> {
    vec![
        HistoryEntry { when: now_unix() - 3600, app_id: "demo:chrome".into(), app_name: "Google Chrome".into(), from_version: "142.0.7444.60".into(), to_version: "143.0.7499.40".into(), success: true, note: "Opened official download page".into() },
        HistoryEntry { when: now_unix() - 86400, app_id: "npm:typescript".into(), app_name: "typescript (npm)".into(), from_version: "5.6.3".into(), to_version: "5.7.2".into(), success: true, note: "Updated with npm".into() },
        HistoryEntry { when: now_unix() - 172800, app_id: "demo:vlc".into(), app_name: "VLC media player".into(), from_version: "3.0.20".into(), to_version: "3.0.21".into(), success: false, note: "Download failed: connection timed out".into() },
    ]
}
