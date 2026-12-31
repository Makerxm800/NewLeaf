use std::path::PathBuf;

pub struct IconPixels { pub width: u32, pub height: u32, pub rgba: Vec<u8> }
fn cache_path(key: &str) -> PathBuf {
    let hash: String = { use sha2::{Digest, Sha256}; Sha256::digest(key.as_bytes()).iter().map(|b| format!("{b:02x}")).collect::<String>()[..16].to_string() };
    crate::settings::config_dir().join("icons").join(format!("{hash}.png"))
}
fn decode_png_bytes(bytes: &[u8]) -> Option<IconPixels> {
    let img = image::load_from_memory(bytes).ok()?.resize(64, 64, image::imageops::FilterType::Lanczos3).to_rgba8();
    Some(IconPixels { width: img.width(), height: img.height(), rgba: img.into_raw() })
}
fn from_cache_or_store(key: &str, produce: impl FnOnce() -> Option<IconPixels>) -> Option<IconPixels> {
    let path = cache_path(key);
    if let Ok(bytes) = std::fs::read(&path) { if let Some(p) = decode_png_bytes(&bytes) { return Some(p); } }
    let px = produce()?;
    if let Some(parent) = path.parent() { let _ = std::fs::create_dir_all(parent); }
    if let Some(img) = image::RgbaImage::from_raw(px.width, px.height, px.rgba.clone()) {
        let _ = img.save(&path);
    }
    Some(px)
}
/// Real app icon for an installed app; None => letter-tile fallback in the UI.
pub fn load_icon(app: &crate::model::InstalledApp) -> Option<IconPixels> {
    let src = app.icon_source.trim().trim_matches('"').to_string();
    if src.is_empty() { return None; }
    from_cache_or_store(&format!("{}|{}", app.id, src), || {
        #[cfg(windows)] { windows_icon(&src) }
        #[cfg(target_os = "macos")] { macos_icon(&src) }
        #[cfg(not(any(windows, target_os = "macos")))] { linux_icon(&src) }
    })
}
#[cfg(not(any(windows, target_os = "macos")))]
fn linux_icon(src: &str) -> Option<IconPixels> {
    let mut candidates: Vec<PathBuf> = vec![];
    if src.starts_with('/') { candidates.push(PathBuf::from(src)); }
    else {
        let home = std::env::var("HOME").unwrap_or_default();
        for base in ["/usr/share/icons/hicolor".into(), "/usr/share/pixmaps".into(),
                     format!("{home}/.local/share/icons/hicolor"), "/var/lib/flatpak/exports/share/icons/hicolor".into()] {
            for size in ["64x64", "48x48", "128x128", "256x256", "scalable"] {
                candidates.push(PathBuf::from(&base).join(size).join("apps").join(format!("{src}.png")));
            }
            candidates.push(PathBuf::from(&base).join(format!("{src}.png")));
        }
    }
    for c in candidates { if let Ok(bytes) = std::fs::read(&c) {
        if let Some(p) = decode_png_bytes(&bytes) { return Some(p); } } }
    None
}
#[cfg(target_os = "macos")]
fn macos_icon(src: &str) -> Option<IconPixels> {
    let file = std::fs::File::open(src).ok()?;
    let family = icns::IconFamily::read(std::io::BufReader::new(file)).ok()?;
    for t in [icns::IconType::RGBA32_64x64, icns::IconType::RGBA32_128x128, icns::IconType::RGBA32_32x32] {
        if let Ok(img) = family.get_icon_with_type(t) {
            let mut buf = std::io::Cursor::new(Vec::new());
            if img.write_png(&mut buf).is_ok() { return decode_png_bytes(&buf.into_inner()); }
        }
    } None
}
#[cfg(windows)]
fn windows_icon(src: &str) -> Option<IconPixels> {
    // DisplayIcon forms: "C:\path\app.exe,0" | "C:\path\icon.ico" | "C:\path\app.dll,-101"
    let (path, _index) = match src.rsplit_once(',') {
        Some((p, i)) if i.trim().parse::<i32>().is_ok() => (p.trim().to_string(), i.trim().parse::<i32>().unwrap_or(0)),
        _ => (src.to_string(), 0),
    };
    let lower = path.to_lowercase();
    if lower.ends_with(".ico") || lower.ends_with(".png") {
        return decode_png_bytes(&std::fs::read(&path).ok()?);
    }
    // PE resource extraction: find RT_GROUP_ICON + its RT_ICON images, rebuild an .ico.
    let bytes = std::fs::read(&path).ok()?;
    let ico = pe_extract_ico(&bytes)?;
    decode_png_bytes(&ico)
}
#[cfg(windows)]
fn pe_extract_ico(pe: &[u8]) -> Option<Vec<u8>> {
    let u16le = |o: usize| -> Option<u16> { Some(u16::from_le_bytes([*pe.get(o)?, *pe.get(o+1)?])) };
    let u32le = |o: usize| -> Option<u32> { Some(u32::from_le_bytes([*pe.get(o)?, *pe.get(o+1)?, *pe.get(o+2)?, *pe.get(o+3)?])) };
    if pe.get(0..2)? != b"MZ" { return None; }
    let pe_off = u32le(0x3c)? as usize;
    if pe.get(pe_off..pe_off+4)? != b"PE\0\0" { return None; }
    let n_sections = u16le(pe_off + 6)? as usize;
    let opt_size = u16le(pe_off + 20)? as usize;
    let opt = pe_off + 24;
    let magic = u16le(opt)?;
    let dd = opt + if magic == 0x20b { 112 } else { 96 };
    let rsrc_rva = u32le(dd + 16)? as usize; // data directory #2 = resources
    if rsrc_rva == 0 { return None; }
    let sec = opt + opt_size;
    let rva_to_off = |rva: usize| -> Option<usize> {
        for i in 0..n_sections {
            let s = sec + i * 40;
            let vsize = u32le(s + 8)? as usize; let vaddr = u32le(s + 12)? as usize;
            let raw = u32le(s + 20)? as usize;
            if rva >= vaddr && rva < vaddr + vsize.max(1) { return Some(raw + (rva - vaddr)); }
        } None
    };
    let rsrc = rva_to_off(rsrc_rva)?;
    // walk: type dir -> name dir -> lang dir -> data entry
    fn entries(pe: &[u8], dir: usize) -> Vec<(u32, usize, bool)> {
        let u16le = |o: usize| u16::from_le_bytes([pe[o], pe[o+1]]);
        let u32le = |o: usize| u32::from_le_bytes([pe[o], pe[o+1], pe[o+2], pe[o+3]]);
        let count = (u16le(dir + 12) + u16le(dir + 14)) as usize;
        (0..count).map(|i| { let e = dir + 16 + i * 8;
            (u32le(e), (u32le(e + 4) & 0x7fff_ffff) as usize, u32le(e + 4) & 0x8000_0000 != 0) }).collect()
    }
    let mut group: Option<&[u8]> = None;
    let mut icons: std::collections::HashMap<u32, &[u8]> = Default::default();
    for (type_id, off, is_dir) in entries(pe, rsrc) {
        if !is_dir || (type_id != 3 && type_id != 14) { continue; } // RT_ICON=3, RT_GROUP_ICON=14
        for (name_id, off2, is_dir2) in entries(pe, rsrc + off) {
            if !is_dir2 { continue; }
            for (_lang, off3, is_dir3) in entries(pe, rsrc + off2) {
                if is_dir3 { continue; }
                let de = rsrc + off3;
                let data_rva = u32le(de)? as usize; let size = u32le(de + 4)? as usize;
                let data_off = rva_to_off(data_rva)?;
                let slice = pe.get(data_off..data_off + size)?;
                if type_id == 14 && group.is_none() { group = Some(slice); }
                if type_id == 3 { icons.insert(name_id, slice); }
            }
        }
    }
    let group = group?;
    if group.len() < 6 { return None; }
    let count = u16::from_le_bytes([group[4], group[5]]) as usize;
    // rebuild .ico: header + entries (14 bytes each in group -> 16 in ico) + image data
    let mut ico = Vec::new();
    ico.extend_from_slice(&group[0..6]);
    let mut offset = 6 + count * 16;
    let mut images: Vec<&[u8]> = vec![];
    for i in 0..count {
        let e = 6 + i * 14;
        if e + 14 > group.len() { return None; }
        let id = u16::from_le_bytes([group[e+12], group[e+13]]) as u32;
        let img = icons.get(&id)?;
        ico.extend_from_slice(&group[e..e+12]);
        ico.extend_from_slice(&(offset as u32).to_le_bytes());
        offset += img.len(); images.push(img);
    }
    for img in images { ico.extend_from_slice(img); }
    Some(ico)
}
