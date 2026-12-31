use newleaf::model::*;
use newleaf::{bundle, feeds, managers, selfupdate, settings::Settings};

#[test] fn version_compare() {
    assert!(is_newer("1.2.3", "1.2.4"));
    assert!(is_newer("143.0.7499.40", "143.0.7499.109"));
    assert!(!is_newer("2.0.0", "2.0.0"));
    assert!(!is_newer("2.0.1", "2.0.0"));
    assert!(is_newer("1.0.0-beta", "1.0.0"));
    assert!(!is_newer("garbage", "1.0.0"));
    assert!(Version::parse("v1.2").valid);
}
#[test] fn parsers() {
    let w = managers::parse_winget_upgrade("Name Id Version Available\n----\n7-Zip 7zip.7zip 24.09 25.01\n");
    assert_eq!(w.len(), 1); assert_eq!(w[0].id, "7zip.7zip"); assert_eq!(w[0].latest_version, "25.01");
    let c = managers::parse_choco_outdated("git|2.47.0|2.52.0|false\n");
    assert_eq!(c[0].latest_version, "2.52.0");
    let n = managers::parse_npm_outdated_json(r#"{"typescript":{"current":"5.7.2","latest":"5.9.3"}}"#);
    assert_eq!(n[0].name, "typescript");
    let p = managers::parse_pip_outdated_json(r#"[{"name":"requests","version":"2.32.0","latest_version":"2.32.5"}]"#);
    assert_eq!(p[0].latest_version, "2.32.5");
    let b = managers::parse_brew_outdated_json(r#"{"formulae":[{"name":"git","installed_versions":["2.47.0"],"current_version":"2.52.0"}],"casks":[]}"#);
    assert_eq!(b[0].installed_version, "2.47.0");
    let f = managers::parse_flatpak_updates("Firefox\torg.mozilla.firefox\t146.0.1\n");
    assert_eq!(f[0].id, "org.mozilla.firefox");
    let a = managers::parse_apt_upgradable("curl/stable 8.14.1 amd64 [upgradable from: 8.11.0]\n");
    assert_eq!(a[0].installed_version, "8.11.0"); assert_eq!(a[0].latest_version, "8.14.1");
    let cg = managers::parse_cargo_install_list("ripgrep v14.1.0:\n    rg\n");
    assert_eq!(cg[0].name, "ripgrep");
    let d = managers::parse_dotnet_outdated("Package Id Version Latest\n------\ndotnet-ef 9.0.0 10.0.0\n");
    assert_eq!(d[0].latest_version, "10.0.0");
    let s = managers::parse_scoop_status("Name Installed Latest\n---- -------- ------\ngit 2.47.0 2.52.0\n");
    assert_eq!(s.len(), 1);
}
#[test] fn feeds_parse() {
    assert_eq!(feeds::parse_firefox_feed(r#"{"LATEST_FIREFOX_VERSION":"146.0.1","LATEST_FIREFOX_DEVEL_VERSION":"147.0b3"}"#, false).unwrap(), "146.0.1");
    assert_eq!(feeds::parse_firefox_feed(r#"{"LATEST_FIREFOX_VERSION":"146.0.1","LATEST_FIREFOX_DEVEL_VERSION":"147.0b3"}"#, true).unwrap(), "147.0b3");
    let edge = r#"[{"Product":"Stable","Releases":[{"Platform":"Windows","ProductVersion":"143.0.3650.80"}]}]"#;
    if cfg!(windows) { assert_eq!(feeds::parse_edge_feed(edge, false).unwrap(), "143.0.3650.80"); }
    let chrome = r#"{"releases":[{"channel":"stable","platform":"win","version":"143.0.1"}]}"#;
    assert!(feeds::parse_chrome_feed(chrome, false).is_some());
    assert!(feeds::feed_for_app("Google Chrome").is_some());
    assert!(feeds::feed_for_app("Some Random App").is_none());
}
#[test] fn settings_defaults_and_corrupt_and_migration() {
    let d = Settings::default();
    assert!(!d.auto_install && !d.minimize_to_tray && !d.launch_at_login && !d.include_prerelease,
        "fresh-install consequential toggles must be OFF");
    let dir = std::env::temp_dir().join(format!("newleaf-test-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let path = dir.join("settings.json");
    std::fs::write(&path, "{ not json !!").unwrap();
    let loaded = Settings::load_from(&path);
    assert_eq!(loaded.appearance, "Device");
    assert!(path.with_extension("json.bak").exists(), "corrupt file kept as .bak");
    std::fs::write(&path, r#"{"theme_mode":1,"accent_index":4,"auto_install":true}"#).unwrap();
    let migrated = Settings::load_from(&path);
    assert_eq!(migrated.appearance, "Dark");
    assert_eq!(migrated.style, "Violet");
    assert!(migrated.auto_install);
    migrated.save_to(&path).unwrap();
    assert_eq!(Settings::load_from(&path).style, "Violet");
    let mut s = Settings::default();
    assert!(s.auto_check_due(1_000_000));
    s.last_auto_check = 1_000_000;
    assert!(!s.auto_check_due(1_000_000 + 3600));
    assert!(s.auto_check_due(1_000_000 + 25 * 3600));
}
#[test] fn bundle_round_trip() {
    let pkgs = vec![ManagerPackage { manager_id: "winget".into(), id: "7zip.7zip".into(),
        name: "7-Zip".into(), installed_version: "24.09".into(), latest_version: "25.01".into(), description: String::new() }];
    let text = bundle::export_bundle(&pkgs);
    assert_eq!(bundle::import_bundle(&text).unwrap(), pkgs);
    assert!(bundle::import_bundle("{}").is_err());
    assert!(bundle::import_bundle("nope").is_err());
}
#[test] fn sort_and_filter() {
    let mk = |name: &str, state: UpdateState| InstalledApp { name: name.into(), state, ..Default::default() };
    let mut apps = vec![mk("Zebra", UpdateState::UpToDate), mk("Alpha", UpdateState::UpdateAvailable),
        mk("Mid", UpdateState::Unknown)];
    sort_apps(&mut apps, SortMode::Status);
    assert_eq!(apps[0].name, "Alpha");
    sort_apps(&mut apps, SortMode::NameDesc);
    assert_eq!(apps[0].name, "Zebra");
    assert_eq!(filter_apps(&apps, "alp", "All").len(), 1);
    assert_eq!(filter_apps(&apps, "", "Unknown").len(), 1);
    assert_eq!(filter_apps(&apps, "", "Updates").len(), 1);
}
#[test] fn self_update_asset_selection_and_verify() {
    let json = r#"{"tag_name":"v2.1.0","html_url":"https://example.invalid","assets":[
        {"name":"NewLeaf-Windows-x64.exe","browser_download_url":"https://x/win64","size":4,"digest":"sha256:2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824"},
        {"name":"NewLeaf-Windows-x86.exe","browser_download_url":"https://x/win86","size":4},
        {"name":"NewLeaf-macOS-arm64.zip","browser_download_url":"https://x/macarm","size":4},
        {"name":"NewLeaf-macOS-x64.zip","browser_download_url":"https://x/macx64","size":4},
        {"name":"NewLeaf-Linux-x64.tar.gz","browser_download_url":"https://x/linux","size":4}]}"#;
    let rel = selfupdate::parse_release(json).unwrap();
    assert_eq!(rel.version, "2.1.0");
    assert!(selfupdate::update_available("2.0.0", &rel));
    assert!(!selfupdate::update_available("2.1.0", &rel));
    assert_eq!(selfupdate::select_asset(&rel, "windows", "x86_64").unwrap().name, "NewLeaf-Windows-x64.exe");
    assert_eq!(selfupdate::select_asset(&rel, "windows", "x86").unwrap().name, "NewLeaf-Windows-x86.exe");
    assert_eq!(selfupdate::select_asset(&rel, "macos", "aarch64").unwrap().name, "NewLeaf-macOS-arm64.zip");
    assert_eq!(selfupdate::select_asset(&rel, "macos", "x86_64").unwrap().name, "NewLeaf-macOS-x64.zip");
    assert_eq!(selfupdate::select_asset(&rel, "linux", "x86_64").unwrap().name, "NewLeaf-Linux-x64.tar.gz");
    let asset = &rel.assets[0];
    assert!(selfupdate::verify(b"hell", asset).is_err(), "digest mismatch must fail"); // size ok, digest of "hell" != sha256("hello")
    assert!(selfupdate::verify(b"hello", asset).is_err(), "size mismatch must fail");
    let mut good = asset.clone(); good.size = 5;
    assert!(selfupdate::verify(b"hello", &good).is_ok());
}
#[test] fn install_command_safety() {
    let mut m = managers::catalog().into_iter().next().unwrap();
    m.path = "winget".into();
    assert!(managers::install_command(&m, "ok.id", true).is_ok());
    assert!(managers::install_command(&m, "bad; rm -rf", true).is_err());
    assert!(managers::install_command(&m, "", true).is_err());
}
#[cfg(not(any(windows, target_os = "macos")))]
#[test] fn desktop_entry_parse() {
    let text = "[Desktop Entry]\nType=Application\nName=Firefox\nIcon=firefox\nExec=/usr/bin/firefox %u\nCategories=Network;WebBrowser;\n";
    let app = newleaf::detect::parse_desktop_entry(text, "/usr/share/applications/firefox.desktop").unwrap();
    assert_eq!(app.name, "Firefox"); assert_eq!(app.icon_source, "firefox");
    assert!(newleaf::detect::parse_desktop_entry("[Desktop Entry]\nType=Application\nName=X\nNoDisplay=true\n", "x").is_none());
}
