pub fn desktop_notify(title: &str, body: &str) {
    #[cfg(target_os = "linux")]
    { let _ = crate::proc::run_timeout("notify-send", &["-a", "NewLeaf", title, body], std::time::Duration::from_secs(5)); }
    #[cfg(target_os = "macos")]
    { let script = format!("display notification \"{}\" with title \"{}\"", body.replace('"', "'"), title.replace('"', "'"));
      let _ = crate::proc::run_timeout("osascript", &["-e", &script], std::time::Duration::from_secs(5)); }
    #[cfg(windows)]
    { let _ = (title, body); } // Windows: in-app toast is the honest surface (no fake toast registration)
}
pub fn set_launch_at_login(on: bool) -> Result<(), String> {
    let exe = std::env::current_exe().map_err(|e| e.to_string())?;
    #[cfg(windows)] {
        use winreg::enums::*; use winreg::RegKey;
        let hkcu = RegKey::predef(HKEY_CURRENT_USER);
        let (run, _) = hkcu.create_subkey(r"SOFTWARE\Microsoft\Windows\CurrentVersion\Run").map_err(|e| e.to_string())?;
        if on { run.set_value("NewLeaf", &format!("\"{}\"", exe.display())).map_err(|e| e.to_string())?; }
        else { let _ = run.delete_value("NewLeaf"); }
        Ok(())
    }
    #[cfg(target_os = "macos")] {
        let home = std::env::var("HOME").unwrap_or_default();
        let plist = std::path::PathBuf::from(format!("{home}/Library/LaunchAgents/com.makerxm800.newleaf.plist"));
        if on {
            if let Some(p) = plist.parent() { std::fs::create_dir_all(p).map_err(|e| e.to_string())?; }
            std::fs::write(&plist, format!("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict><key>Label</key><string>com.makerxm800.newleaf</string><key>ProgramArguments</key><array><string>{}</string></array><key>RunAtLoad</key><true/></dict></plist>", exe.display())).map_err(|e| e.to_string())?;
        } else { let _ = std::fs::remove_file(&plist); }
        Ok(())
    }
    #[cfg(not(any(windows, target_os = "macos")))] {
        let home = std::env::var("HOME").unwrap_or_default();
        let file = std::path::PathBuf::from(format!("{home}/.config/autostart/newleaf.desktop"));
        if on {
            if let Some(p) = file.parent() { std::fs::create_dir_all(p).map_err(|e| e.to_string())?; }
            std::fs::write(&file, format!("[Desktop Entry]\nType=Application\nName=NewLeaf\nExec={}\nX-GNOME-Autostart-enabled=true\n", exe.display())).map_err(|e| e.to_string())?;
        } else { let _ = std::fs::remove_file(&file); }
        Ok(())
    }
}
pub fn reduced_motion() -> bool {
    // Honest best-effort: env override + GTK setting on Linux; animations toggle covers the rest.
    if std::env::var("NEWLEAF_REDUCED_MOTION").map(|v| v == "1").unwrap_or(false) { return true; }
    #[cfg(target_os = "linux")]
    if let Ok(o) = crate::proc::run_timeout("gsettings", &["get", "org.gnome.desktop.interface", "enable-animations"], std::time::Duration::from_secs(3)) {
        return o.stdout.trim() == "false";
    }
    false
}
pub fn system_dark() -> bool {
    #[cfg(windows)] {
        use winreg::enums::*; use winreg::RegKey;
        let hkcu = RegKey::predef(HKEY_CURRENT_USER);
        if let Ok(k) = hkcu.open_subkey(r"SOFTWARE\Microsoft\Windows\CurrentVersion\Themes\Personalize") {
            return k.get_value::<u32, _>("AppsUseLightTheme").unwrap_or(1) == 0;
        } false
    }
    #[cfg(target_os = "macos")] {
        crate::proc::run_timeout("defaults", &["read", "-g", "AppleInterfaceStyle"], std::time::Duration::from_secs(3))
            .map(|o| o.stdout.trim() == "Dark").unwrap_or(false)
    }
    #[cfg(not(any(windows, target_os = "macos")))] {
        if let Ok(o) = crate::proc::run_timeout("gsettings", &["get", "org.gnome.desktop.interface", "color-scheme"], std::time::Duration::from_secs(3)) {
            if o.stdout.contains("dark") { return true; }
            if o.stdout.contains("light") { return false; }
        }
        std::env::var("GTK_THEME").map(|t| t.to_lowercase().contains("dark")).unwrap_or(false)
    }
}
