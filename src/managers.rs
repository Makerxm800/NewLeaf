use crate::model::*;
use crate::proc;
use std::time::Duration;

fn make(id: &str, name: &str, desc: &str, docs: &str) -> PackageManager {
    PackageManager { id: id.into(), name: name.into(), description: desc.into(), docs_url: docs.into(),
        enabled: true, state: ManagerState::Checking, version: String::new(), path: String::new(),
        error: String::new(), package_count: -1, last_check: 0, supports_search: true, supports_outdated: true }
}
pub fn catalog() -> Vec<PackageManager> {
    #[cfg(windows)] { vec![
        make("winget","WinGet","Windows Package Manager by Microsoft","https://learn.microsoft.com/windows/package-manager/"),
        make("msstore","Microsoft Store","Apps from the Microsoft Store (via WinGet)","https://apps.microsoft.com/"),
        make("installer","Installer packages","Direct official installers (Chrome, Edge, Firefox)","https://github.com/Makerxm800/NewLeaf"),
        make("scoop","Scoop","Command-line installer for Windows","https://scoop.sh/"),
        make("choco","Chocolatey","Package manager for Windows","https://chocolatey.org/"),
        make("npm","npm","Node.js global packages","https://www.npmjs.com/"),
        make("bun","Bun","Bun global packages","https://bun.sh/"),
        make("pip","pip","Python packages (pip)","https://pypi.org/"),
        make("uv","uv","Python tools managed by uv","https://docs.astral.sh/uv/"),
        make("cargo","Cargo","Rust binaries installed with Cargo","https://crates.io/"),
        make("vcpkg","vcpkg","C/C++ libraries from Microsoft vcpkg","https://vcpkg.io/"),
        make("dotnet",".NET Tool","Global .NET tools","https://www.nuget.org/"),
        make("pwsh7","PowerShell 7.x","PowerShell modules (pwsh)","https://learn.microsoft.com/powershell/"),
        make("pwsh5","PowerShell 5.x","Windows PowerShell modules","https://learn.microsoft.com/powershell/"),
    ]}
    #[cfg(target_os = "macos")] { vec![
        make("brew","Homebrew","The missing package manager for macOS","https://brew.sh/"),
        make("mas","Mac App Store","Apps from the Mac App Store (via mas)","https://apps.apple.com/"),
        make("installer","Installer packages","Direct official installers (Chrome, Edge, Firefox)","https://github.com/Makerxm800/NewLeaf"),
        make("npm","npm","Node.js global packages","https://www.npmjs.com/"),
        make("bun","Bun","Bun global packages","https://bun.sh/"),
        make("pip","pip","Python packages (pip)","https://pypi.org/"),
        make("uv","uv","Python tools managed by uv","https://docs.astral.sh/uv/"),
        make("cargo","Cargo","Rust binaries installed with Cargo","https://crates.io/"),
        make("dotnet",".NET Tool","Global .NET tools","https://www.nuget.org/"),
    ]}
    #[cfg(not(any(windows, target_os = "macos")))] { vec![
        make("apt","APT","Debian/Ubuntu packages","https://wiki.debian.org/Apt"),
        make("dnf","DNF","Fedora/RHEL packages","https://docs.fedoraproject.org/"),
        make("pacman","pacman","Arch Linux packages","https://archlinux.org/pacman/"),
        make("flatpak","Flatpak","Flatpak apps","https://flatpak.org/"),
        make("snap","Snap","Snap packages","https://snapcraft.io/"),
        make("brew","Homebrew","Homebrew on Linux","https://brew.sh/"),
        make("installer","Installer packages","Direct official installers (Chrome, Edge, Firefox)","https://github.com/Makerxm800/NewLeaf"),
        make("npm","npm","Node.js global packages","https://www.npmjs.com/"),
        make("bun","Bun","Bun global packages","https://bun.sh/"),
        make("pip","pip","Python packages (pip)","https://pypi.org/"),
        make("uv","uv","Python tools managed by uv","https://docs.astral.sh/uv/"),
        make("cargo","Cargo","Rust binaries installed with Cargo","https://crates.io/"),
        make("dotnet",".NET Tool","Global .NET tools","https://www.nuget.org/"),
    ]}
}
pub fn exe_name(id: &str) -> Option<&'static str> {
    Some(match id { "msstore" | "installer" => return None, "choco" => "choco", "dotnet" => "dotnet",
        "pwsh7" => "pwsh", "pwsh5" => "powershell", "pip" => "pip3", "mas" => "mas", other => match other {
            "winget" => "winget", "scoop" => "scoop", "npm" => "npm", "bun" => "bun", "uv" => "uv",
            "cargo" => "cargo", "vcpkg" => "vcpkg", "brew" => "brew", "apt" => "apt", "dnf" => "dnf",
            "pacman" => "pacman", "flatpak" => "flatpak", "snap" => "snap", _ => return None } })
}
/// Probe one manager honestly: Disabled / Not found / Ready(+version) / Failed.
pub fn probe(m: &mut PackageManager) {
    if !m.enabled { m.state = ManagerState::Disabled; return; }
    match m.id.as_str() {
        "installer" => { m.state = ManagerState::Ready; m.version = "built-in".into(); return; }
        "msstore" => { // virtual, rides on WinGet
            match proc::find_executable("winget") { Some(p) => { m.path = p; m.state = ManagerState::Ready; }
                None => { m.state = ManagerState::NotFound; m.error = "Needs WinGet".into(); } } return; }
        _ => {}
    }
    let Some(exe) = exe_name(&m.id) else { m.state = ManagerState::Failed; m.error = "Unknown manager".into(); return; };
    let found = proc::find_executable(exe).or_else(|| if m.id == "pip" { proc::find_executable("pip") } else { None });
    let Some(path) = found else { m.state = ManagerState::NotFound; m.error = format!("{exe} not on PATH"); return; };
    m.path = path.clone();
    let args: &[&str] = match m.id.as_str() { "vcpkg" => &["version"], "apt" => &["--version"],
        "scoop" => &["--version"], "mas" => &["version"], _ => &["--version"] };
    match proc::run_timeout(&path, args, Duration::from_secs(15)) {
        Ok(o) => { let v = o.stdout.lines().chain(o.stderr.lines()).next().unwrap_or("").trim().to_string();
            m.version = v.chars().take(60).collect(); m.state = ManagerState::Ready; m.error.clear(); }
        Err(e) => { m.state = ManagerState::Failed; m.error = e; }
    }
    m.last_check = now_unix();
}

fn pkg(manager: &str, id: &str, name: &str, cur: &str, latest: &str, desc: &str) -> ManagerPackage {
    ManagerPackage { manager_id: manager.into(), id: id.into(), name: name.into(),
        installed_version: cur.into(), latest_version: latest.into(), description: desc.into() }
}
// ---------- parsers (unit-tested) ----------
pub fn parse_winget_upgrade(text: &str) -> Vec<ManagerPackage> {
    let mut out = vec![];
    for line in text.lines() {
        let cols: Vec<&str> = line.split_whitespace().collect();
        if cols.len() >= 4 && Version::parse(cols[cols.len()-2]).valid && Version::parse(cols[cols.len()-1]).valid
            && !line.starts_with("Name") && !line.starts_with('-') {
            let id = cols[cols.len()-3]; let name = cols[..cols.len()-3].join(" ");
            if !name.is_empty() { out.push(pkg("winget", id, &name, cols[cols.len()-2], cols[cols.len()-1], "")); }
        }
    } out
}
pub fn parse_scoop_status(text: &str) -> Vec<ManagerPackage> {
    text.lines().skip_while(|l| !l.contains("----")).skip(1).filter_map(|l| {
        let c: Vec<&str> = l.split_whitespace().collect();
        if c.len() >= 3 { Some(pkg("scoop", c[0], c[0], c[1], c[2].trim_matches(['(', ')']), "")) } else { None }
    }).collect()
}
pub fn parse_choco_outdated(text: &str) -> Vec<ManagerPackage> {
    text.lines().filter_map(|l| { let c: Vec<&str> = l.split('|').collect();
        if c.len() >= 3 && Version::parse(c[1]).valid { Some(pkg("choco", c[0], c[0], c[1], c[2], "")) } else { None } }).collect()
}
pub fn parse_npm_outdated_json(text: &str) -> Vec<ManagerPackage> {
    let Ok(v) = serde_json::from_str::<serde_json::Value>(text) else { return vec![] };
    let Some(obj) = v.as_object() else { return vec![] };
    obj.iter().map(|(name, info)| pkg("npm", name, name,
        info["current"].as_str().unwrap_or(""), info["latest"].as_str().unwrap_or(""), "")).collect()
}
pub fn parse_pip_outdated_json(text: &str) -> Vec<ManagerPackage> {
    let Ok(v) = serde_json::from_str::<serde_json::Value>(text) else { return vec![] };
    v.as_array().map(|a| a.iter().map(|i| pkg("pip", i["name"].as_str().unwrap_or(""), i["name"].as_str().unwrap_or(""),
        i["version"].as_str().unwrap_or(""), i["latest_version"].as_str().unwrap_or(""), "")).collect()).unwrap_or_default()
}
pub fn parse_brew_outdated_json(text: &str) -> Vec<ManagerPackage> {
    let Ok(v) = serde_json::from_str::<serde_json::Value>(text) else { return vec![] };
    let mut out = vec![];
    for key in ["formulae", "casks"] { if let Some(a) = v[key].as_array() {
        for i in a { out.push(pkg("brew", i["name"].as_str().unwrap_or(""), i["name"].as_str().unwrap_or(""),
            i["installed_versions"][0].as_str().unwrap_or(""), i["current_version"].as_str().unwrap_or(""), "")); } } }
    out
}
pub fn parse_flatpak_updates(text: &str) -> Vec<ManagerPackage> {
    text.lines().filter_map(|l| { let c: Vec<&str> = l.split('\t').collect();
        if c.len() >= 3 { Some(pkg("flatpak", c[1], c[0], "", c[2], "")) } else { None } }).collect()
}
pub fn parse_dotnet_outdated(text: &str) -> Vec<ManagerPackage> {
    text.lines().filter_map(|l| { let c: Vec<&str> = l.split_whitespace().collect();
        if c.len() >= 3 && Version::parse(c[1]).valid && c[0] != "Package" && !l.starts_with('-') {
            Some(pkg("dotnet", c[0], c[0], c[1], c[2], "")) } else { None } }).collect()
}
pub fn parse_cargo_install_list(text: &str) -> Vec<ManagerPackage> {
    text.lines().filter_map(|l| { let l = l.trim();
        let (name, rest) = l.split_once(' ')?; let ver = rest.trim().trim_start_matches('v').trim_end_matches(':');
        if Version::parse(ver).valid { Some(pkg("cargo", name, name, ver, "", "")) } else { None } }).collect()
}
pub fn parse_apt_upgradable(text: &str) -> Vec<ManagerPackage> {
    text.lines().filter_map(|l| { let (name, rest) = l.split_once('/')?;
        let latest = rest.split_whitespace().nth(1)?; let cur = l.split("[upgradable from: ").nth(1)?.trim_end_matches(']');
        Some(pkg("apt", name, name, cur, latest, "")) }).collect()
}
pub fn parse_generic_outdated(manager: &str, text: &str) -> Vec<ManagerPackage> {
    // dnf check-update / pacman -Qu / snap refresh --list / mas outdated / uv tool list / bun outdated / vcpkg outdated / pwsh
    let mut out = vec![];
    for line in text.lines() {
        let c: Vec<&str> = line.split_whitespace().collect();
        if c.len() >= 2 && !matches!(c[0], "Name" | "Package" | "Last" | "Obsoleting") {
            let vers: Vec<&&str> = c.iter().filter(|t| Version::parse(t.trim_matches(['(',')','[',']'])).valid).collect();
            if vers.len() >= 2 { out.push(pkg(manager, c[0], c[0], vers[0].trim_matches(['(',')']), vers[1].trim_matches(['(',')']), "")); }
            else if manager == "pacman" && c.len() >= 4 { out.push(pkg(manager, c[0], c[0], c[1], c[3], "")); }
        }
    } out
}

/// Read-only outdated check. Err = honest failure reason.
pub fn outdated(m: &PackageManager) -> Result<Vec<ManagerPackage>, String> {
    if m.state == ManagerState::Disabled { return Err("Disabled".into()); }
    if m.state == ManagerState::NotFound { return Err("Not found".into()); }
    let exe = if m.path.is_empty() { exe_name(&m.id).unwrap_or("").to_string() } else { m.path.clone() };
    let t = Duration::from_secs(90);
    let run = |args: &[&str]| proc::run_timeout(&exe, args, t);
    Ok(match m.id.as_str() {
        "installer" => vec![],
        "winget" => parse_winget_upgrade(&run(&["upgrade", "--include-unknown"])?.stdout),
        "msstore" => { let mut v = parse_winget_upgrade(&run(&["upgrade", "--source", "msstore"])?.stdout);
            for p in &mut v { p.manager_id = "msstore".into(); } v }
        "scoop" => parse_scoop_status(&run(&["status"])?.stdout),
        "choco" => parse_choco_outdated(&run(&["outdated", "-r"])?.stdout),
        "npm" => parse_npm_outdated_json(&run(&["outdated", "-g", "--json"])?.stdout),
        "pip" => parse_pip_outdated_json(&run(&["list", "--outdated", "--format=json"])?.stdout),
        "brew" => parse_brew_outdated_json(&run(&["outdated", "--json=v2"])?.stdout),
        "flatpak" => parse_flatpak_updates(&run(&["remote-ls", "--updates", "--columns=name,application,version"])?.stdout),
        "dotnet" => parse_dotnet_outdated(&run(&["tool", "list", "-g"])?.stdout),
        "cargo" => parse_cargo_install_list(&run(&["install", "--list"])?.stdout),
        "apt" => parse_apt_upgradable(&run(&["list", "--upgradable"])?.stdout),
        "dnf" => parse_generic_outdated("dnf", &run(&["check-update", "--quiet"])?.stdout),
        "pacman" => parse_generic_outdated("pacman", &run(&["-Qu"])?.stdout),
        "snap" => parse_generic_outdated("snap", &run(&["refresh", "--list"])?.stdout),
        "mas" => parse_generic_outdated("mas", &run(&["outdated"])?.stdout),
        "uv" => parse_generic_outdated("uv", &run(&["tool", "list", "--outdated"])?.stdout),
        "bun" => parse_generic_outdated("bun", &run(&["outdated", "-g"])?.stdout),
        "vcpkg" => parse_generic_outdated("vcpkg", &run(&["outdated"])?.stdout),
        "pwsh7" | "pwsh5" => parse_generic_outdated(&m.id, &run(&["-NoProfile", "-Command",
            "Get-InstalledModule | ForEach-Object { \"$($_.Name) $($_.Version)\" }"])?.stdout),
        other => return Err(format!("{other}: outdated check not supported")),
    })
}
pub fn search(m: &PackageManager, query: &str) -> Result<Vec<ManagerPackage>, String> {
    if !m.supports_search { return Err(format!("{} does not support search in NewLeaf yet", m.name)); }
    let exe = if m.path.is_empty() { exe_name(&m.id).unwrap_or("").to_string() } else { m.path.clone() };
    let t = Duration::from_secs(60);
    let text = match m.id.as_str() {
        "winget" => proc::run_timeout(&exe, &["search", query, "--accept-source-agreements"], t)?.stdout,
        "msstore" => proc::run_timeout(&exe, &["search", query, "--source", "msstore", "--accept-source-agreements"], t)?.stdout,
        "scoop" => proc::run_timeout(&exe, &["search", query], t)?.stdout,
        "choco" => proc::run_timeout(&exe, &["search", query, "-r", "--limit-output"], t)?.stdout,
        "brew" => proc::run_timeout(&exe, &["search", query], t)?.stdout,
        "npm" => proc::run_timeout(&exe, &["search", query, "--json"], t)?.stdout,
        "flatpak" => proc::run_timeout(&exe, &["search", "--columns=name,application,version,description", query], t)?.stdout,
        "apt" => proc::run_timeout(&exe, &["search", query], t)?.stdout,
        "dnf" => proc::run_timeout(&exe, &["search", query], t)?.stdout,
        "pacman" => proc::run_timeout(&exe, &["-Ss", query], t)?.stdout,
        "snap" => proc::run_timeout(&exe, &["find", query], t)?.stdout,
        "cargo" => proc::run_timeout(&exe, &["search", query, "--limit", "20"], t)?.stdout,
        "pip" => proc::run_timeout(&exe, &["index", "versions", query], t)?.stdout,
        "mas" => proc::run_timeout(&exe, &["search", query], t)?.stdout,
        other => return Err(format!("{other} does not support search in NewLeaf yet")),
    };
    Ok(parse_search(&m.id, &text))
}
pub fn parse_search(manager: &str, text: &str) -> Vec<ManagerPackage> {
    if manager == "npm" { if let Ok(v) = serde_json::from_str::<serde_json::Value>(text) {
        if let Some(a) = v.as_array() { return a.iter().take(30).map(|i| pkg("npm",
            i["name"].as_str().unwrap_or(""), i["name"].as_str().unwrap_or(""), "",
            i["version"].as_str().unwrap_or(""), i["description"].as_str().unwrap_or(""))).collect(); } } }
    if manager == "choco" { return text.lines().filter_map(|l| { let c: Vec<&str> = l.split('|').collect();
        if c.len() >= 2 { Some(pkg("choco", c[0], c[0], "", c[1], "")) } else { None } }).take(30).collect(); }
    if manager == "flatpak" { return text.lines().filter_map(|l| { let c: Vec<&str> = l.split('\t').collect();
        if c.len() >= 3 { Some(pkg("flatpak", c[1], c[0], "", c[2], c.get(3).copied().unwrap_or(""))) } else { None } }).take(30).collect(); }
    text.lines().filter(|l| !l.trim().is_empty() && !l.starts_with("Name") && !l.starts_with('-'))
        .take(30).map(|l| { let first = l.split_whitespace().next().unwrap_or("").trim_end_matches(':');
            pkg(manager, first, first, "", "", l.trim()) }).filter(|p| !p.id.is_empty()).collect()
}
pub fn install_command(m: &PackageManager, package_id: &str, upgrade: bool) -> Result<(String, Vec<String>), String> {
    if package_id.is_empty() || package_id.chars().any(|c| matches!(c, ';' | '&' | '|' | '`' | '$' | '\n')) {
        return Err("Invalid package id".into()); }
    let exe = if m.path.is_empty() { exe_name(&m.id).unwrap_or("").to_string() } else { m.path.clone() };
    let id = package_id.to_string();
    let args: Vec<String> = match m.id.as_str() {
        "winget" => vec![if upgrade {"upgrade"} else {"install"}.into(), "--id".into(), id, "--exact".into(),
            "--accept-package-agreements".into(), "--accept-source-agreements".into(), "--silent".into()],
        "msstore" => vec![if upgrade {"upgrade"} else {"install"}.into(), "--id".into(), id, "--source".into(), "msstore".into(),
            "--accept-package-agreements".into(), "--accept-source-agreements".into()],
        "scoop" => vec![if upgrade {"update"} else {"install"}.into(), id],
        "choco" => vec![if upgrade {"upgrade"} else {"install"}.into(), id, "-y".into()],
        "npm" => vec!["install".into(), "-g".into(), format!("{id}@latest")],
        "bun" => vec!["install".into(), "-g".into(), id],
        "pip" => vec!["install".into(), "--upgrade".into(), id],
        "uv" => vec!["tool".into(), if upgrade {"upgrade"} else {"install"}.into(), id],
        "cargo" => vec!["install".into(), id, "--force".into()],
        "dotnet" => vec!["tool".into(), if upgrade {"update"} else {"install"}.into(), "-g".into(), id],
        "brew" => vec![if upgrade {"upgrade"} else {"install"}.into(), id],
        "mas" => vec![if upgrade {"upgrade"} else {"install"}.into(), id],
        "flatpak" => vec![if upgrade {"update"} else {"install"}.into(), "-y".into(), id],
        "snap" => vec![if upgrade {"refresh"} else {"install"}.into(), id],
        "apt" => vec!["install".into(), "-y".into(), id],
        "dnf" => vec![if upgrade {"upgrade"} else {"install"}.into(), "-y".into(), id],
        "pacman" => vec!["-S".into(), "--noconfirm".into(), id],
        "vcpkg" => vec!["install".into(), id],
        "pwsh7" | "pwsh5" => vec!["-NoProfile".into(), "-Command".into(),
            format!("Install-Module -Name '{id}' -Force -Scope CurrentUser")],
        "installer" => return Err("Installer packages update from the Overview tab".into()),
        other => return Err(format!("{other} installs are not supported in NewLeaf yet")),
    };
    Ok((exe, args))
}
pub fn run_install(m: &PackageManager, package_id: &str, upgrade: bool) -> Result<String, String> {
    let (exe, args) = install_command(m, package_id, upgrade)?;
    let refs: Vec<&str> = args.iter().map(|s| s.as_str()).collect();
    // Elevation only for the step that needs it (system package managers on Linux).
    #[cfg(target_os = "linux")]
    let (exe, refs) = if matches!(m.id.as_str(), "apt" | "dnf" | "pacman" | "snap") && unsafe { libc_geteuid() } != 0 {
        let mut r = vec![exe.as_str()]; r.extend(refs.iter().copied());
        ("pkexec".to_string(), r)
    } else { (exe, refs) };
    let o = proc::run_timeout(&exe, &refs, Duration::from_secs(900))?;
    if o.success { Ok(format!("{} {} done", m.name, package_id)) }
    else { Err(format!("{} exited with code {}: {}", m.name, o.code,
        o.stderr.lines().last().unwrap_or(o.stdout.lines().last().unwrap_or("no output")))) }
}
#[cfg(target_os = "linux")] unsafe fn libc_geteuid() -> u32 {
    unsafe extern "C" { fn geteuid() -> u32; } unsafe { geteuid() }
}
