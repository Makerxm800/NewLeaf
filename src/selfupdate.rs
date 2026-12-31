use crate::model::*;
use sha2::{Digest, Sha256};
use std::io::Read;
use std::path::PathBuf;

#[derive(Debug, Clone)]
pub struct ReleaseAsset { pub name: String, pub url: String, pub size: u64, pub digest: String }
#[derive(Debug, Clone)]
pub struct Release { pub tag: String, pub version: String, pub assets: Vec<ReleaseAsset>, pub page: String }

pub fn parse_release(json: &str) -> Result<Release, String> {
    let v: serde_json::Value = serde_json::from_str(json).map_err(|e| e.to_string())?;
    let tag = v["tag_name"].as_str().ok_or("release has no tag")?.to_string();
    let assets = v["assets"].as_array().map(|a| a.iter().map(|x| ReleaseAsset {
        name: x["name"].as_str().unwrap_or("").into(),
        url: x["browser_download_url"].as_str().unwrap_or("").into(),
        size: x["size"].as_u64().unwrap_or(0),
        digest: x["digest"].as_str().unwrap_or("").trim_start_matches("sha256:").into(),
    }).collect()).unwrap_or_default();
    Ok(Release { version: tag.trim_start_matches('v').into(), tag, assets,
        page: v["html_url"].as_str().unwrap_or("").into() })
}
pub fn check_latest() -> Result<Release, String> {
    let text = crate::feeds::fetch_text("https://api.github.com/repos/Makerxm800/NewLeaf/releases/latest")?;
    parse_release(&text)
}
/// Pick the asset for this platform/arch. Portable copies are never silently converted:
/// NewLeaf ships portable exes/zips, so the replacement is the same kind of file.
pub fn select_asset<'a>(rel: &'a Release, os: &str, arch: &str) -> Option<&'a ReleaseAsset> {
    let want: &[&str] = match (os, arch) {
        ("windows", "x86_64") => &["windows-x64", "win64"],
        ("windows", "x86") => &["windows-x86", "win32"],
        ("macos", "aarch64") => &["macos-arm64", "mac-arm64", "macos.zip"],
        ("macos", "x86_64") => &["macos-x64", "mac-x64", "macos.zip"],
        ("linux", _) => &["linux-x64", "linux"],
        _ => &[],
    };
    for w in want {
        if let Some(a) = rel.assets.iter().find(|a| a.name.to_lowercase().contains(w)) { return Some(a); }
    } None
}
pub fn current_asset<'a>(rel: &'a Release) -> Option<&'a ReleaseAsset> {
    select_asset(rel, std::env::consts::OS, std::env::consts::ARCH)
}
pub fn verify(bytes: &[u8], asset: &ReleaseAsset) -> Result<(), String> {
    if asset.size > 0 && bytes.len() as u64 != asset.size {
        return Err(format!("download size mismatch: got {} bytes, expected {}", bytes.len(), asset.size)); }
    if !asset.digest.is_empty() {
        let got: String = Sha256::digest(bytes).iter().map(|b| format!("{b:02x}")).collect();
        if got != asset.digest.to_lowercase() { return Err("download digest mismatch; not installing".into()); }
    } Ok(())
}
pub fn download(url: &str, mut progress: impl FnMut(f32)) -> Result<Vec<u8>, String> {
    crate::ensure_tls();
    let agent: ureq::Agent = ureq::Agent::config_builder()
        .timeout_global(Some(std::time::Duration::from_secs(300))).user_agent("NewLeaf/2.0.0").build().into();
    let mut resp = agent.get(url).call().map_err(|e| e.to_string())?;
    let total: u64 = resp.headers().get("content-length")
        .and_then(|h| h.to_str().ok()).and_then(|s| s.parse().ok()).unwrap_or(0);
    let mut reader = resp.body_mut().as_reader();
    let mut buf = Vec::new(); let mut chunk = [0u8; 65536];
    loop { let n = reader.read(&mut chunk).map_err(|e| e.to_string())?;
        if n == 0 { break; } buf.extend_from_slice(&chunk[..n]);
        if total > 0 { progress(buf.len() as f32 / total as f32); } }
    progress(1.0); Ok(buf)
}
/// Replace the running executable (same kind of copy) and relaunch. On any failure the
/// working version stays in place and an honest error is returned.
pub fn install_and_relaunch(bytes: &[u8], asset_name: &str) -> Result<(), String> {
    let exe = std::env::current_exe().map_err(|e| e.to_string())?;
    let dir = exe.parent().ok_or("no install folder")?.to_path_buf();
    if asset_name.to_lowercase().ends_with(".exe") || cfg!(windows) {
        let staged = dir.join("NewLeaf.update.exe");
        std::fs::write(&staged, bytes).map_err(|e| format!("could not write update: {e}"))?;
        // Helper waits for this process to exit, swaps the exe, relaunches. Same folder, same kind.
        let script = format!("timeout /t 2 /nobreak >nul & move /y \"{}\" \"{}\" & start \"\" \"{}\"",
            staged.display(), exe.display(), exe.display());
        crate::proc::silent_command("cmd").args(["/C", &script]).spawn().map_err(|e| e.to_string())?;
        std::process::exit(0);
    }
    if asset_name.to_lowercase().ends_with(".zip") {
        // macOS app zip: hand off honestly — extract next to the app and open it.
        let staged: PathBuf = dir.join("NewLeaf-update.zip");
        std::fs::write(&staged, bytes).map_err(|e| e.to_string())?;
        crate::proc::run_timeout("ditto", &["-x", "-k", &staged.to_string_lossy(), &dir.to_string_lossy()],
            std::time::Duration::from_secs(120)).map_err(|e| format!("extract failed, current version kept: {e}"))?;
        let _ = open::that(dir.join("NewLeaf.app"));
        std::process::exit(0);
    }
    if asset_name.to_lowercase().ends_with(".tar.gz") {
        let staged = dir.join("newleaf-update.tar.gz");
        std::fs::write(&staged, bytes).map_err(|e| e.to_string())?;
        let tmp = dir.join(".newleaf-update");
        let _ = std::fs::create_dir_all(&tmp);
        crate::proc::run_timeout("tar", &["-xzf", &staged.to_string_lossy(), "-C", &tmp.to_string_lossy()],
            std::time::Duration::from_secs(120)).map_err(|e| format!("extract failed, current version kept: {e}"))?;
        // find the NewLeaf binary inside
        fn find(dir: &std::path::Path) -> Option<PathBuf> {
            for e in std::fs::read_dir(dir).ok()?.flatten() {
                let p = e.path();
                if p.is_dir() { if let Some(f) = find(&p) { return Some(f); } }
                else if p.file_name().map(|n| n == "NewLeaf").unwrap_or(false) { return Some(p); }
            } None
        }
        let new_bin = find(&tmp).ok_or("update archive had no NewLeaf binary; current version kept")?;
        let backup = dir.join("NewLeaf.bak");
        std::fs::copy(&exe, &backup).map_err(|e| e.to_string())?;
        if let Err(e) = std::fs::copy(&new_bin, &exe) {
            let _ = std::fs::copy(&backup, &exe);
            return Err(format!("replace failed ({e}); working version restored"));
        }
        #[cfg(unix)] { use std::os::unix::fs::PermissionsExt;
            let _ = std::fs::set_permissions(&exe, std::fs::Permissions::from_mode(0o755)); }
        crate::proc::silent_command(&exe.to_string_lossy()).spawn().map_err(|e| e.to_string())?;
        std::process::exit(0);
    }
    Err(format!("don't know how to install {asset_name}; open the release page instead"))
}
pub fn update_available(current: &str, rel: &Release) -> bool { is_newer(current, &rel.version) }
