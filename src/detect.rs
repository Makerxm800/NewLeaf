use crate::model::*;

fn category(name: &str, cats: &str) -> String {
    let n = format!("{} {}", name.to_lowercase(), cats.to_lowercase());
    for (k, v) in [("chrome","Browser"),("firefox","Browser"),("edge","Browser"),("browser","Browser"),
        ("code","Developer"),("studio","Developer"),("git","Developer"),("python","Developer"),("node","Developer"),
        ("vlc","Media"),("spotify","Media"),("media","Media"),("player","Media"),("photo","Media"),("image","Media"),
        ("office","Productivity"),("word","Productivity"),("excel","Productivity"),("notion","Productivity"),
        ("discord","Communication"),("slack","Communication"),("telegram","Communication"),("zoom","Communication"),
        ("antivirus","Security"),("security","Security"),("vpn","Security")] {
        if n.contains(k) { return v.into(); }
    } "Utility".into()
}
pub fn detect_apps() -> Vec<InstalledApp> {
    #[cfg(windows)] { detect_windows() }
    #[cfg(target_os = "macos")] { detect_macos() }
    #[cfg(not(any(windows, target_os = "macos")))] { detect_linux() }
}

#[cfg(windows)]
fn detect_windows() -> Vec<InstalledApp> {
    use winreg::enums::*;
    use winreg::RegKey;
    let mut out: Vec<InstalledApp> = vec![];
    let roots = [(HKEY_LOCAL_MACHINE, KEY_READ | KEY_WOW64_64KEY), (HKEY_LOCAL_MACHINE, KEY_READ | KEY_WOW64_32KEY),
                 (HKEY_CURRENT_USER, KEY_READ | KEY_WOW64_64KEY), (HKEY_CURRENT_USER, KEY_READ | KEY_WOW64_32KEY)];
    for (hive, flags) in roots {
        let base = RegKey::predef(hive);
        let Ok(uninstall) = base.open_subkey_with_flags(r"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall", flags) else { continue };
        for sub in uninstall.enum_keys().flatten() {
            let Ok(key) = uninstall.open_subkey_with_flags(&sub, flags) else { continue };
            let get = |n: &str| key.get_value::<String, _>(n).unwrap_or_default();
            let name = get("DisplayName");
            if name.is_empty() || key.get_value::<u32, _>("SystemComponent").unwrap_or(0) == 1 { continue; }
            if out.iter().any(|a: &InstalledApp| a.name == name && a.installed_version == get("DisplayVersion")) { continue; }
            out.push(InstalledApp { id: format!("win:{sub}"), name: name.clone(), publisher: get("Publisher"),
                category: category(&name, ""), installed_version: get("DisplayVersion"),
                install_path: get("InstallLocation"), icon_source: get("DisplayIcon"),
                installed_size: key.get_value::<u32, _>("EstimatedSize").unwrap_or(0) as u64 * 1024,
                update_url: get("URLUpdateInfo"), state: UpdateState::Unknown, ..Default::default() });
        }
    }
    out.sort_by(|a, b| a.name.to_lowercase().cmp(&b.name.to_lowercase())); out
}

#[cfg(target_os = "macos")]
fn detect_macos() -> Vec<InstalledApp> {
    let mut out = vec![];
    let home = std::env::var("HOME").unwrap_or_default();
    for dir in ["/Applications".to_string(), format!("{home}/Applications")] {
        let Ok(entries) = std::fs::read_dir(&dir) else { continue };
        for e in entries.flatten() {
            let path = e.path();
            if path.extension().map(|x| x != "app").unwrap_or(true) { continue; }
            let plist = path.join("Contents/Info.plist");
            let text = std::fs::read_to_string(&plist).unwrap_or_default();
            let val = |key: &str| -> String {
                let pat = format!("<key>{key}</key>");
                text.split(&pat).nth(1).and_then(|r| r.split("<string>").nth(1))
                    .and_then(|r| r.split("</string>").next()).unwrap_or("").trim().to_string() };
            let name = { let n = val("CFBundleDisplayName"); if n.is_empty() { val("CFBundleName") } else { n } };
            let name = if name.is_empty() { path.file_stem().unwrap_or_default().to_string_lossy().into_owned() } else { name };
            let icon = val("CFBundleIconFile");
            let icon_path = if icon.is_empty() { String::new() } else {
                path.join("Contents/Resources").join(if icon.ends_with(".icns") { icon } else { format!("{icon}.icns") })
                    .to_string_lossy().into_owned() };
            out.push(InstalledApp { id: format!("mac:{}", val("CFBundleIdentifier")), name: name.clone(),
                publisher: String::new(), category: category(&name, &val("LSApplicationCategoryType")),
                installed_version: { let v = val("CFBundleShortVersionString"); if v.is_empty() { val("CFBundleVersion") } else { v } },
                install_path: path.to_string_lossy().into_owned(), icon_source: icon_path,
                state: UpdateState::Unknown, ..Default::default() });
        }
    }
    out.sort_by(|a, b| a.name.to_lowercase().cmp(&b.name.to_lowercase())); out
}

#[cfg(not(any(windows, target_os = "macos")))]
pub fn parse_desktop_entry(text: &str, path: &str) -> Option<InstalledApp> {
    let mut name = ""; let mut icon = ""; let mut exec = ""; let mut cats = ""; let mut version = "";
    let mut in_entry = false;
    for line in text.lines() {
        let line = line.trim();
        if line.starts_with('[') { in_entry = line == "[Desktop Entry]"; continue; }
        if !in_entry { continue; }
        if let Some((k, v)) = line.split_once('=') {
            match k.trim() { "Name" if name.is_empty() => name = v.trim(), "Icon" => icon = v.trim(),
                "Exec" => exec = v.trim(), "Categories" => cats = v.trim(),
                "X-AppImage-Version" | "Version" if version.is_empty() => version = v.trim(),
                "NoDisplay" if v.trim() == "true" => return None,
                "Type" if v.trim() != "Application" => return None, _ => {} }
        }
    }
    if name.is_empty() { return None; }
    Some(InstalledApp { id: format!("linux:{path}"), name: name.into(), publisher: String::new(),
        category: category(name, cats), installed_version: version.into(),
        install_path: exec.split_whitespace().next().unwrap_or("").into(), icon_source: icon.into(),
        state: UpdateState::Unknown, ..Default::default() })
}
#[cfg(not(any(windows, target_os = "macos")))]
fn detect_linux() -> Vec<InstalledApp> {
    let home = std::env::var("HOME").unwrap_or_default();
    let mut dirs = vec!["/usr/share/applications".into(), "/usr/local/share/applications".into(),
        "/var/lib/flatpak/exports/share/applications".into(), format!("{home}/.local/share/applications"),
        format!("{home}/.local/share/flatpak/exports/share/applications")];
    if let Ok(x) = std::env::var("XDG_DATA_DIRS") { for d in x.split(':') { dirs.push(format!("{d}/applications")); } }
    let mut out: Vec<InstalledApp> = vec![];
    for dir in dirs {
        let Ok(entries) = std::fs::read_dir(&dir) else { continue };
        for e in entries.flatten() {
            let path = e.path();
            if path.extension().map(|x| x != "desktop").unwrap_or(true) { continue; }
            if let Ok(text) = std::fs::read_to_string(&path) {
                if let Some(app) = parse_desktop_entry(&text, &path.to_string_lossy()) {
                    if !out.iter().any(|a| a.name == app.name) { out.push(app); }
                }
            }
        }
    }
    out.sort_by(|a, b| a.name.to_lowercase().cmp(&b.name.to_lowercase())); out
}
