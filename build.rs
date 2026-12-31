fn main() {
    slint_build::compile("ui/app.slint").expect("slint compile");
    #[cfg(windows)]
    {
        let mut res = winresource::WindowsResource::new();
        res.set_icon("assets/windows/newleaf.ico");
        if let Err(e) = res.compile() { println!("cargo:warning=icon embed failed: {e}"); }
    }
}
