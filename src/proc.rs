use std::process::{Child, Command, Stdio};
use std::time::{Duration, Instant};

/// Every subprocess goes through here: silent on Windows (CREATE_NO_WINDOW), hard timeout.
pub fn silent_command(program: &str) -> Command {
    #[allow(unused_mut)]
    let mut c = Command::new(program);
    #[cfg(windows)] {
        use std::os::windows::process::CommandExt;
        const CREATE_NO_WINDOW: u32 = 0x0800_0000;
        c.creation_flags(CREATE_NO_WINDOW);
    }
    c
}
pub struct Output { pub success: bool, pub code: i32, pub stdout: String, pub stderr: String }
pub fn run_timeout(program: &str, args: &[&str], timeout: Duration) -> Result<Output, String> {
    let mut child: Child = silent_command(program).args(args)
        .stdin(Stdio::null()).stdout(Stdio::piped()).stderr(Stdio::piped())
        .spawn().map_err(|e| format!("could not start {program}: {e}"))?;
    let start = Instant::now();
    loop {
        match child.try_wait() {
            Ok(Some(_)) => {
                let out = child.wait_with_output().map_err(|e| e.to_string())?;
                return Ok(Output { success: out.status.success(), code: out.status.code().unwrap_or(-1),
                    stdout: String::from_utf8_lossy(&out.stdout).into_owned(),
                    stderr: String::from_utf8_lossy(&out.stderr).into_owned() });
            }
            Ok(None) => {
                if start.elapsed() > timeout { let _ = child.kill(); let _ = child.wait();
                    return Err(format!("{program} timed out after {}s", timeout.as_secs())); }
                std::thread::sleep(Duration::from_millis(25));
            }
            Err(e) => return Err(e.to_string()),
        }
    }
}
pub fn find_executable(name: &str) -> Option<String> {
    let path = std::env::var_os("PATH")?;
    let exts: Vec<String> = if cfg!(windows) {
        std::env::var("PATHEXT").unwrap_or_else(|_| ".EXE;.CMD;.BAT".into())
            .split(';').map(|e| e.to_lowercase()).collect()
    } else { vec![String::new()] };
    for dir in std::env::split_paths(&path) {
        for ext in &exts {
            let cand = dir.join(format!("{name}{ext}"));
            if cand.is_file() { return Some(cand.to_string_lossy().into_owned()); }
        }
        let cand = dir.join(name);
        if cand.is_file() { return Some(cand.to_string_lossy().into_owned()); }
    }
    // Common install spots not always on PATH
    let home = std::env::var("HOME").unwrap_or_default();
    for cand in [format!("{home}/.cargo/bin/{name}"), format!("{home}/.local/bin/{name}"),
                 format!("/opt/homebrew/bin/{name}"), format!("/usr/local/bin/{name}")] {
        if std::path::Path::new(&cand).is_file() { return Some(cand); }
    }
    None
}
