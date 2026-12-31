pub mod bundle;
pub mod demo;
pub mod detect;
pub mod feeds;
pub mod icons;
pub mod managers;
pub mod model;
pub mod platform;
pub mod proc;
pub mod selfupdate;
pub mod settings;
pub mod theme;

pub const VERSION: &str = env!("CARGO_PKG_VERSION");

pub fn log_line(msg: &str) {
    let dir = settings::config_dir();
    let _ = std::fs::create_dir_all(&dir);
    use std::io::Write;
    if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(dir.join("newleaf.log")) {
        let _ = writeln!(f, "[{}] {}", model::format_date(model::now_unix()), msg);
    }
    eprintln!("NewLeaf: {msg}");
}

pub fn ensure_tls() {
    static ONCE: std::sync::Once = std::sync::Once::new();
    #[allow(deprecated)]
    ONCE.call_once(|| { let _ = rustls::crypto::ring::default_provider().install_default(); });
}
