use crate::model::*;
use std::time::Duration;

pub struct Feed { pub key: &'static str, pub name: &'static str, pub page: &'static str }
pub const FEEDS: [Feed; 3] = [
    Feed { key: "chrome", name: "Google Chrome", page: "https://www.google.com/chrome/" },
    Feed { key: "edge", name: "Microsoft Edge", page: "https://www.microsoft.com/edge/download" },
    Feed { key: "firefox", name: "Mozilla Firefox", page: "https://www.mozilla.org/firefox/new/" },
];
pub fn feed_for_app(name: &str) -> Option<&'static Feed> {
    let n = name.to_lowercase();
    if n.contains("google chrome") || n == "chrome" { Some(&FEEDS[0]) }
    else if n.contains("microsoft edge") || n == "edge" { Some(&FEEDS[1]) }
    else if n.contains("firefox") { Some(&FEEDS[2]) } else { None }
}
fn agent() -> ureq::Agent {
    crate::ensure_tls();
    ureq::Agent::config_builder().timeout_global(Some(Duration::from_secs(20)))
        .user_agent("NewLeaf/2.0.0").build().into()
}
pub fn fetch_text(url: &str) -> Result<String, String> {
    agent().get(url).call().map_err(|e| e.to_string())?
        .body_mut().read_to_string().map_err(|e| e.to_string())
}
pub fn parse_chrome_feed(json: &str, beta: bool) -> Option<String> {
    let v: serde_json::Value = serde_json::from_str(json).ok()?;
    let channel = if beta { "beta" } else { "stable" };
    let os = if cfg!(windows) { "win" } else if cfg!(target_os = "macos") { "mac" } else { "linux" };
    v["releases"].as_array()?.iter()
        .find(|r| r["channel"].as_str() == Some(channel) && r["platform"].as_str() == Some(os))
        .and_then(|r| r["version"].as_str()).map(|s| s.to_string())
        .or_else(|| v["releases"].as_array()?.iter()
            .find(|r| r["channel"].as_str() == Some(channel))
            .and_then(|r| r["version"].as_str()).map(|s| s.to_string()))
}
pub fn parse_edge_feed(json: &str, beta: bool) -> Option<String> {
    let v: serde_json::Value = serde_json::from_str(json).ok()?;
    let want = if beta { "Beta" } else { "Stable" };
    let os = if cfg!(windows) { "Windows" } else if cfg!(target_os = "macos") { "MacOS" } else { "Linux" };
    for product in v.as_array()? {
        if product["Product"].as_str() != Some(want) { continue; }
        for rel in product["Releases"].as_array()? {
            if rel["Platform"].as_str() == Some(os) {
                if let Some(ver) = rel["ProductVersion"].as_str() { return Some(ver.to_string()); }
            }
        }
    } None
}
pub fn parse_firefox_feed(json: &str, beta: bool) -> Option<String> {
    let v: serde_json::Value = serde_json::from_str(json).ok()?;
    v[if beta { "LATEST_FIREFOX_DEVEL_VERSION" } else { "LATEST_FIREFOX_VERSION" }]
        .as_str().map(|s| s.to_string())
}
pub fn latest_version(key: &str, beta: bool) -> Result<String, String> {
    let (url, parse): (&str, fn(&str, bool) -> Option<String>) = match key {
        "chrome" => ("https://versionhistory.googleapis.com/v1/chrome/platforms/all/channels/all/versions/all/releases?filter=endtime=none", parse_chrome_feed),
        "edge" => ("https://edgeupdates.microsoft.com/api/products", parse_edge_feed),
        "firefox" => ("https://product-details.mozilla.org/1.0/firefox_versions.json", parse_firefox_feed),
        _ => return Err("no feed".into()),
    };
    let text = fetch_text(url)?;
    parse(&text, beta).ok_or_else(|| format!("{key} feed had no {} version", if beta { "Beta" } else { "Stable" }))
}
pub fn installer_url(key: &str, beta: bool) -> String {
    match (key, cfg!(windows), cfg!(target_os = "macos")) {
        ("chrome", true, _) => "https://dl.google.com/chrome/install/latest/chrome_installer.exe".into(),
        ("chrome", _, true) => "https://dl.google.com/chrome/mac/stable/GGRO/googlechrome.dmg".into(),
        ("firefox", true, _) => format!("https://download.mozilla.org/?product=firefox-{}-latest-ssl&os=win64&lang=en-US", if beta {"beta"} else {"stable"}),
        ("firefox", _, true) => format!("https://download.mozilla.org/?product=firefox-{}-latest-ssl&os=osx&lang=en-US", if beta {"beta"} else {"stable"}),
        ("firefox", _, _) => format!("https://download.mozilla.org/?product=firefox-{}-latest-ssl&os=linux64&lang=en-US", if beta {"beta"} else {"stable"}),
        _ => String::new(), // Edge: vendor page only, no honest direct link
    }
}
/// Apply feed results to detected apps. Unknown stays Unknown with a reason.
pub fn apply_feeds(apps: &mut [InstalledApp], beta: bool, ignored: &[String]) {
    let mut cache: std::collections::HashMap<&str, Result<String, String>> = Default::default();
    for app in apps.iter_mut() {
        app.is_ignored = ignored.iter().any(|i| i == &app.id);
        if app.is_ignored { app.state = UpdateState::Ignored; continue; }
        match feed_for_app(&app.name) {
            Some(feed) => {
                app.channel = if beta { "Beta".into() } else { "Stable".into() };
                app.update_url = feed.page.into();
                app.installer_url = installer_url(feed.key, beta);
                let res = cache.entry(feed.key).or_insert_with(|| latest_version(feed.key, beta)).clone();
                match res {
                    Ok(latest) => { app.latest_version = latest.clone(); app.last_checked = now_unix();
                        app.state = if is_newer(&app.installed_version, &latest) { UpdateState::UpdateAvailable } else { UpdateState::UpToDate };
                        app.feed_note.clear(); }
                    Err(e) => { app.state = UpdateState::Unknown; app.feed_note = format!("Feed check failed: {e}"); }
                }
            }
            None => { app.state = UpdateState::Unknown;
                app.feed_note = "No official version feed for this app yet".into(); }
        }
    }
}
