#![cfg_attr(all(windows, not(debug_assertions)), windows_subsystem = "windows")]
use newleaf::model::*;
use newleaf::settings::{self, Settings};
use newleaf::{bundle, demo, detect, feeds, icons, managers, platform, selfupdate, theme};
use slint::{Color, Image, ModelRc, Rgba8Pixel, SharedPixelBuffer, VecModel};
use std::cell::RefCell;
use std::rc::Rc;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{mpsc, Arc};

slint::include_modules!();

enum Event {
    ScanDone { apps: Vec<InstalledApp>, managers: Vec<PackageManager>, outdated: Vec<ManagerPackage>, note: String },
    AppsFound(Vec<InstalledApp>),
    DiscoverDone { results: Vec<ManagerPackage>, note: String },
    OpDone { ok: bool, msg: String, history: Option<HistoryEntry> },
    Progress(f32, String),
    SelfUpdate { text: String, ready: bool, asset: Option<(selfupdate::Release, selfupdate::ReleaseAsset)> },
}
struct State {
    settings: Settings, apps: Vec<InstalledApp>, managers: Vec<PackageManager>,
    outdated: Vec<ManagerPackage>, discover: Vec<ManagerPackage>, history: Vec<HistoryEntry>,
    cancel: Arc<AtomicBool>, demo_mode: bool,
    pending_self: Option<(selfupdate::Release, selfupdate::ReleaseAsset)>,
    toast_until: i64,
}
fn col(c: (u8, u8, u8)) -> Color { Color::from_rgb_u8(c.0, c.1, c.2) }
fn apply_theme(ui: &AppWindow, st: &State) {
    let dark = match st.settings.appearance.as_str() {
        "Dark" => true, "Light" => false, _ => platform::system_dark() };
    let p = theme::palette(dark, &st.settings.style);
    let t = ui.global::<Theme>();
    t.set_bg(col(p.bg)); t.set_surface(col(p.surface)); t.set_surface2(col(p.surface2));
    t.set_border(col(p.border)); t.set_text(col(p.text)); t.set_muted(col(p.muted));
    t.set_accent(col(p.accent)); t.set_on_accent(col(p.on_accent)); t.set_good(col(p.good));
    t.set_warn(col(p.warn)); t.set_bad(col(p.bad)); t.set_frame(col(p.frame));
    t.set_titlebar(col(p.titlebar)); t.set_sidebar(col(p.sidebar));
    t.set_toggle_off(col(p.toggle_off)); t.set_input(col(p.input)); t.set_dark(dark);
    let anim = st.settings.animations && !platform::reduced_motion();
    t.set_anim(if anim { 160 } else { 0 });
    let rows: Vec<StyleRow> = theme::STYLES.iter().map(|s| {
        let sp = theme::palette(dark, s.name);
        StyleRow { name: s.name.into(), is_new: s.is_new, selected: st.settings.style == s.name,
            c1: col(sp.accent), c2: col(sp.frame), c3: col(sp.surface2) }
    }).collect();
    ui.set_styles(ModelRc::new(VecModel::from(rows)));
}
fn app_row(a: &InstalledApp) -> AppRow {
    let (icon, has) = match icons::load_icon(a) {
        Some(px) => { let buf = SharedPixelBuffer::<Rgba8Pixel>::clone_from_slice(&px.rgba, px.width, px.height);
            (Image::from_rgba8(buf), true) }
        None => (Image::default(), false),
    };
    AppRow { id: a.id.clone().into(), name: a.name.clone().into(), publisher: a.publisher.clone().into(),
        category: a.category.clone().into(), cur: a.installed_version.clone().into(),
        latest: a.latest_version.clone().into(),
        state: if a.is_ignored { "Ignored".into() } else { a.state.label().into() },
        note: a.feed_note.clone().into(), source: a.source.clone().into(),
        ignored: a.is_ignored, actionable: a.actionable(), has_update: a.has_update(),
        glyph: a.glyph().into(), icon, has_icon: has }
}
fn refresh(ui: &AppWindow, st: &State) {
    let mut overview: Vec<InstalledApp> = st.apps.clone();
    sort_apps(&mut overview, SortMode::from_i32(st.settings.sort_mode));
    ui.set_overview_apps(ModelRc::new(VecModel::from(overview.iter().map(app_row).collect::<Vec<_>>())));
    let q = ui.get_my_query().to_string(); let f = ui.get_my_filter().to_string();
    let mine: Vec<AppRow> = filter_apps(&st.apps, &q, &f).iter().map(|a| app_row(a)).collect();
    ui.set_my_apps(ModelRc::new(VecModel::from(mine)));
    let mrows: Vec<ManagerRow> = st.managers.iter().map(|m| ManagerRow {
        id: m.id.clone().into(), name: m.name.clone().into(), desc: m.description.clone().into(),
        state: m.state.label().into(), version: m.version.clone().into(), enabled: m.enabled,
        count: if m.package_count >= 0 { format!("{} packages", m.package_count) } else { String::new() }.into(),
        error: m.error.clone().into() }).collect();
    ui.set_managers(ModelRc::new(VecModel::from(mrows)));
    let pname = |id: &str| st.managers.iter().find(|m| m.id == id).map(|m| m.name.clone()).unwrap_or_else(|| id.into());
    let prow = |p: &ManagerPackage| PkgRow { manager: p.manager_id.clone().into(),
        manager_name: pname(&p.manager_id).into(), id: p.id.clone().into(), name: p.name.clone().into(),
        cur: p.installed_version.clone().into(), latest: p.latest_version.clone().into(), desc: p.description.clone().into() };
    ui.set_outdated_pkgs(ModelRc::new(VecModel::from(st.outdated.iter().map(prow).collect::<Vec<_>>())));
    ui.set_discover_results(ModelRc::new(VecModel::from(st.discover.iter().map(prow).collect::<Vec<_>>())));
    let hrows: Vec<HistoryRow> = st.history.iter().map(|h| HistoryRow {
        when: format_relative(h.when).into(), app: h.app_name.clone().into(),
        from_v: h.from_version.clone().into(), to_v: h.to_version.clone().into(),
        success: h.success, note: h.note.clone().into() }).collect();
    ui.set_history(ModelRc::new(VecModel::from(hrows)));
    let updates = st.apps.iter().filter(|a| a.has_update() && !a.is_ignored).count() + st.outdated.len();
    let unknown = st.apps.iter().filter(|a| a.state == UpdateState::Unknown).count();
    ui.set_updates_badge(if updates > 0 { updates.to_string().into() } else { "".into() });
    ui.set_summary_line(if st.apps.is_empty() { "No scan yet".into() }
        else if updates > 0 { format!("{updates} update{} available", if updates == 1 { "" } else { "s" }).into() }
        else { "Everything checked is up to date".into() });
    let last = st.apps.iter().map(|a| a.last_checked).max().unwrap_or(0);
    ui.set_last_checked(if last > 0 { format!("Last checked {} · {unknown} unknown", format_relative(last)).into() }
        else { "Press Check for updates to scan".into() });
}
fn toast(ui: &AppWindow, st: &mut State, msg: &str) {
    if !st.settings.notifications { return; }
    ui.set_toast(msg.into());
    st.toast_until = now_unix() + if st.settings.notify_sticky { 3600 } else { 6 };
}
fn save_settings(ui: &AppWindow, st: &State) {
    match st.settings.save() { Ok(()) => ui.set_saved_text("Saved ✓".into()),
        Err(e) => { ui.set_saved_text("".into()); ui.set_error_title("Settings could not be saved".into());
            ui.set_error_body(e.into()); } }
}
fn push_history(st: &mut State, e: HistoryEntry) {
    st.history.insert(0, e); settings::save_history(&st.history);
}
fn run_scan(tx: mpsc::Sender<Event>, settings: Settings) {
    std::thread::spawn(move || {
        let _ = tx.send(Event::Progress(0.15, "Scanning installed apps…".into()));
        let mut apps = detect::detect_apps();
        let _ = tx.send(Event::Progress(0.4, format!("Found {} apps · checking official feeds…", apps.len())));
        feeds::apply_feeds(&mut apps, settings.include_prerelease, &settings.ignored_apps);
        let _ = tx.send(Event::AppsFound(apps.clone()));
        let mut mgrs = managers::catalog();
        for m in &mut mgrs { m.enabled = settings.manager_enabled(&m.id); }
        let mut outdated = vec![]; let mut failures = vec![];
        let total = mgrs.len().max(1);
        for (i, m) in mgrs.iter_mut().enumerate() {
            let _ = tx.send(Event::Progress(0.45 + 0.5 * (i as f32 / total as f32), format!("Checking {}…", m.name)));
            managers::probe(m);
            if m.enabled && m.state == ManagerState::Ready && m.supports_outdated {
                match managers::outdated(m) {
                    Ok(mut pkgs) => { m.package_count = pkgs.len() as i64;
                        pkgs.retain(|p| p.latest_version.is_empty() || is_newer(&p.installed_version, &p.latest_version));
                        outdated.extend(pkgs); }
                    Err(e) => { m.state = ManagerState::Failed; m.error = e; failures.push(m.name.clone()); }
                }
            }
        }
        let note = if failures.is_empty() { String::new() }
            else { format!("{} manager check failed: {}", failures.len(), failures.join(", ")) };
        let _ = tx.send(Event::ScanDone { apps, managers: mgrs, outdated, note });
    });
}
fn main() {
    if let Err(e) = run() {
        newleaf::log_line(&format!("startup failed: {e}"));
        let ui = AppWindow::new().expect("window");
        let st = State { settings: Settings::default(), apps: vec![], managers: vec![], outdated: vec![],
            discover: vec![], history: vec![], cancel: Arc::new(AtomicBool::new(false)),
            demo_mode: false, pending_self: None, toast_until: 0 };
        apply_theme(&ui, &st);
        ui.set_error_title("NewLeaf could not start".into());
        ui.set_error_body(format!("{e}\n\nDetails were saved to newleaf.log in the NewLeaf settings folder.").into());
        let _ = ui.run();
    }
}
fn run() -> Result<(), Box<dyn std::error::Error>> {
    let demo_mode = std::env::var("NEWLEAF_DEMO").map(|v| v == "1").unwrap_or(false);
    let mut settings = Settings::load();
    if let Ok(a) = std::env::var("NEWLEAF_APPEARANCE") { settings.appearance = a; }
    if let Ok(s) = std::env::var("NEWLEAF_STYLE") { settings.style = s; }
    let mut st = State { settings, apps: vec![], managers: managers::catalog(), outdated: vec![],
        discover: vec![], history: settings::load_history(), cancel: Arc::new(AtomicBool::new(false)),
        demo_mode, pending_self: None, toast_until: 0 };
    for m in &mut st.managers { m.enabled = st.settings.manager_enabled(&m.id);
        if !m.enabled { m.state = ManagerState::Disabled; } }
    if demo_mode {
        st.apps = demo::demo_apps(); st.managers = demo::demo_managers();
        st.outdated = demo::demo_outdated(); st.discover = demo::demo_discover();
        st.history = demo::demo_history();
    }
    let ui = AppWindow::new()?;
    ui.window().set_size(slint::LogicalSize::new(1180.0, 760.0));
    ui.set_appearance(st.settings.appearance.clone().into());
    ui.set_style_name(st.settings.style.clone().into());
    ui.set_s_auto_check(st.settings.auto_check);
    ui.set_s_interval(match st.settings.check_interval_hours { 6 => "6 hours", 12 => "12 hours", 168 => "Weekly", _ => "Daily" }.into());
    ui.set_s_auto_install(st.settings.auto_install);
    ui.set_s_prerelease(st.settings.include_prerelease);
    ui.set_s_animations(st.settings.animations);
    ui.set_s_tray(st.settings.minimize_to_tray);
    ui.set_s_launch_login(st.settings.launch_at_login);
    ui.set_s_notifications(st.settings.notifications);
    ui.set_s_notify_summary(st.settings.notify_summary);
    ui.set_s_notify_updates(st.settings.notify_updates);
    ui.set_s_notify_silent(st.settings.notify_silent_running);
    ui.set_s_notify_failure(st.settings.notify_failure);
    ui.set_s_notify_success(st.settings.notify_success);
    ui.set_s_notify_sticky(st.settings.notify_sticky);
    ui.set_sort_label(SortMode::from_i32(st.settings.sort_mode).label().into());
    ui.set_bundle_path(settings::config_dir().join("newleaf-bundle.json").to_string_lossy().into_owned().into());
    if let Ok(t) = std::env::var("NEWLEAF_TAB") { ui.set_tab(t.parse().unwrap_or(0)); }
    if std::env::var("NEWLEAF_SETTINGS").map(|v| v == "1").unwrap_or(false) { ui.set_settings_open(true); }
    if let Ok(q) = std::env::var("NEWLEAF_DISCOVER_QUERY") { ui.set_discover_query(q.into()); }
    let state = Rc::new(RefCell::new(st));
    apply_theme(&ui, &state.borrow());
    refresh(&ui, &state.borrow());
    let (tx, rx) = mpsc::channel::<Event>();
    let tx = Rc::new(tx);
    let timer = slint::Timer::default();
    {
        let ui_w = ui.as_weak(); let state_c = state.clone();
        timer.start(slint::TimerMode::Repeated, std::time::Duration::from_millis(90), move || {
            let Some(ui) = ui_w.upgrade() else { return };
            while let Ok(ev) = rx.try_recv() {
                let mut st = state_c.borrow_mut();
                match ev {
                    Event::Progress(p, text) => { ui.set_show_progress(true); ui.set_progress(p);
                        ui.set_busy_text(text.into()); }
                    Event::ScanDone { apps, managers: mgrs, outdated, note } => {
                        st.apps = apps; st.managers = mgrs; st.outdated = outdated;
                        st.settings.last_auto_check = now_unix();
                        let _ = st.settings.save();
                        ui.set_busy(false); ui.set_show_progress(false); ui.set_can_cancel(false);
                        refresh(&ui, &st);
                        let updates = st.apps.iter().filter(|a| a.has_update() && !a.is_ignored).count() + st.outdated.len();
                        if st.settings.notify_summary {
                            let msg = if updates > 0 { format!("{updates} update{} available", if updates == 1 { "" } else { "s" }) }
                                else { "Check finished — everything checked is up to date".into() };
                            if updates == 0 || st.settings.notify_updates { toast(&ui, &mut st, &msg); }
                            if updates > 0 && st.settings.notifications { platform::desktop_notify("NewLeaf", &msg); }
                        }
                        if !note.is_empty() && st.settings.notify_failure { toast(&ui, &mut st, &note); }
                    }
                    Event::AppsFound(apps) => { st.apps = apps; refresh(&ui, &st); }
                    Event::DiscoverDone { results, note } => {
                        st.discover = results; ui.set_discover_busy(false);
                        ui.set_discover_note(note.into()); refresh(&ui, &st);
                    }
                    Event::OpDone { ok, msg, history } => {
                        ui.set_busy(false); ui.set_show_progress(false); ui.set_can_cancel(false);
                        if let Some(h) = history { push_history(&mut st, h); }
                        refresh(&ui, &st);
                        if (ok && st.settings.notify_success) || (!ok && st.settings.notify_failure) {
                            toast(&ui, &mut st, &msg);
                        }
                        if !ok { newleaf::log_line(&msg); }
                    }
                    Event::SelfUpdate { text, ready, asset } => {
                        ui.set_self_update_text(text.into()); ui.set_self_update_ready(ready);
                        if asset.is_some() { st.pending_self = asset; }
                        ui.set_show_progress(false);
                    }
                }
            }
            {
                let st = state_c.borrow();
                if st.toast_until > 0 && now_unix() > st.toast_until && !ui.get_toast().is_empty() {
                    ui.set_toast("".into());
                }
            }
            #[cfg(windows)] poll_tray(&ui);
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone(); let tx_c = tx.clone();
        ui.on_check_updates(move || {
            let Some(ui) = ui_w.upgrade() else { return };
            let st = state_c.borrow();
            if st.demo_mode {
                ui.set_busy(true); ui.set_show_progress(true); ui.set_progress(0.35);
                ui.set_busy_text("Checking official feeds…".into());
                let tx2 = (*tx_c).clone();
                std::thread::spawn(move || { std::thread::sleep(std::time::Duration::from_millis(900));
                    let _ = tx2.send(Event::Progress(0.8, "Checking package managers…".into()));
                    std::thread::sleep(std::time::Duration::from_millis(700));
                    let _ = tx2.send(Event::ScanDone { apps: demo::demo_apps(),
                        managers: demo::demo_managers(), outdated: demo::demo_outdated(), note: String::new() }); });
                return;
            }
            st.cancel.store(false, Ordering::SeqCst);
            ui.set_busy(true); ui.set_show_progress(true); ui.set_progress(0.05);
            ui.set_busy_text("Scanning installed apps…".into());
            run_scan((*tx_c).clone(), st.settings.clone());
        });
    }
    {
        let state_c = state.clone();
        ui.on_cancel_operation(move || { state_c.borrow().cancel.store(true, Ordering::SeqCst); });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone(); let tx_c = tx.clone();
        ui.on_get_update(move |id| {
            let Some(ui) = ui_w.upgrade() else { return };
            let mut st = state_c.borrow_mut();
            let Some(app) = st.apps.iter().find(|a| a.id == id.as_str()).cloned() else { return };
            if st.settings.auto_install && !app.installer_url.is_empty() {
                ui.set_busy(true); ui.set_show_progress(true);
                ui.set_busy_text(format!("Downloading {} installer…", app.name).into());
                let tx2 = (*tx_c).clone();
                std::thread::spawn(move || {
                    let txp = tx2.clone(); let name = app.name.clone();
                    let res = selfupdate::download(&app.installer_url, move |p| {
                        let _ = txp.send(Event::Progress(p, format!("Downloading {name} installer…"))); });
                    match res {
                        Ok(bytes) => {
                            let ext = if cfg!(windows) { "exe" } else if cfg!(target_os = "macos") { "dmg" } else { "tar.bz2" };
                            let file = std::env::temp_dir().join(format!("newleaf-{}-installer.{ext}", app.name.replace(' ', "-")));
                            let ok = std::fs::write(&file, &bytes).is_ok() && open::that(&file).is_ok();
                            let _ = tx2.send(Event::OpDone { ok,
                                msg: if ok { format!("{} installer launched — finish it there, then check again", app.name) }
                                     else { format!("Could not launch the {} installer", app.name) },
                                history: Some(HistoryEntry { when: now_unix(), app_id: app.id.clone(),
                                    app_name: app.name.clone(), from_version: app.installed_version.clone(),
                                    to_version: app.latest_version.clone(), success: ok,
                                    note: "Downloaded official installer and launched it".into() }) });
                        }
                        Err(e) => { let _ = tx2.send(Event::OpDone { ok: false,
                            msg: format!("Download failed: {e}"),
                            history: Some(HistoryEntry { when: now_unix(), app_id: app.id.clone(),
                                app_name: app.name.clone(), from_version: app.installed_version.clone(),
                                to_version: app.latest_version.clone(), success: false,
                                note: format!("Installer download failed: {e}") }) }); }
                    }
                });
            } else if !app.update_url.is_empty() {
                let ok = open::that(&app.update_url).is_ok();
                push_history(&mut st, HistoryEntry { when: now_unix(), app_id: app.id.clone(),
                    app_name: app.name.clone(), from_version: app.installed_version.clone(),
                    to_version: app.latest_version.clone(), success: ok,
                    note: "Opened official download page".into() });
                refresh(&ui, &st);
                toast(&ui, &mut st, &format!("Opened the official {} download page", app.name));
            } else {
                toast(&ui, &mut st, "No official download page known for this app");
            }
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone();
        ui.on_toggle_ignore(move |id| {
            let Some(ui) = ui_w.upgrade() else { return };
            let mut st = state_c.borrow_mut();
            if st.settings.ignored_apps.iter().any(|i| i == id.as_str()) {
                st.settings.ignored_apps.retain(|i| i != id.as_str());
            } else { st.settings.ignored_apps.push(id.to_string()); }
            let ignored = st.settings.ignored_apps.clone();
            for a in &mut st.apps { a.is_ignored = ignored.iter().any(|i| i == &a.id);
                if a.is_ignored { a.state = UpdateState::Ignored; } }
            save_settings(&ui, &st); refresh(&ui, &st);
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone();
        ui.on_sort_changed(move |idx| {
            let Some(ui) = ui_w.upgrade() else { return };
            let mut st = state_c.borrow_mut();
            st.settings.sort_mode = idx; save_settings(&ui, &st); refresh(&ui, &st);
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone();
        ui.on_my_search(move |_q, _f| {
            let Some(ui) = ui_w.upgrade() else { return };
            refresh(&ui, &state_c.borrow());
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone(); let tx_c = tx.clone();
        ui.on_discover_search(move |query| {
            let Some(ui) = ui_w.upgrade() else { return };
            let st = state_c.borrow();
            if query.trim().is_empty() { ui.set_discover_note("Type a package name to search.".into()); return; }
            if st.demo_mode { ui.set_discover_busy(true);
                let tx2 = (*tx_c).clone();
                std::thread::spawn(move || { std::thread::sleep(std::time::Duration::from_millis(600));
                    let _ = tx2.send(Event::DiscoverDone { results: demo::demo_discover(),
                        note: "Demo results (screenshot harness)".into() }); });
                return; }
            ui.set_discover_busy(true); ui.set_discover_note("".into());
            let mgrs: Vec<PackageManager> = st.managers.iter().filter(|m| m.enabled).cloned().collect();
            let tx2 = (*tx_c).clone(); let q = query.to_string();
            std::thread::spawn(move || {
                let mut results = vec![]; let mut notes = vec![];
                for mut m in mgrs { managers::probe(&mut m);
                    if m.state != ManagerState::Ready { continue; }
                    match managers::search(&m, &q) { Ok(mut r) => results.append(&mut r),
                        Err(e) => notes.push(e) } }
                let note = if results.is_empty() { format!("No packages found for “{q}”. {}", notes.join(" ")) }
                    else { format!("{} result{} across enabled managers", results.len(), if results.len() == 1 { "" } else { "s" }) };
                let _ = tx2.send(Event::DiscoverDone { results, note });
            });
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone(); let tx_c = tx.clone();
        ui.on_pkg_action(move |manager_id, package_id, upgrade| {
            let Some(ui) = ui_w.upgrade() else { return };
            let st = state_c.borrow();
            let Some(m) = st.managers.iter().find(|m| m.id == manager_id.as_str()).cloned() else { return };
            if st.demo_mode { drop(st);
                let mut st = state_c.borrow_mut();
                push_history(&mut st, HistoryEntry { when: now_unix(), app_id: format!("{manager_id}:{package_id}"),
                    app_name: format!("{package_id} ({})", m.name), from_version: String::new(),
                    to_version: String::new(), success: true, note: "Demo install (screenshot harness)".into() });
                refresh(&ui, &st); toast(&ui, &mut st, &format!("{package_id} done (demo)")); return; }
            ui.set_busy(true); ui.set_show_progress(true); ui.set_progress(0.5);
            ui.set_busy_text(format!("{} {} with {}…", if upgrade { "Updating" } else { "Installing" }, package_id, m.name).into());
            let tx2 = (*tx_c).clone(); let pid = package_id.to_string();
            std::thread::spawn(move || {
                let mut mm = m.clone(); managers::probe(&mut mm);
                match managers::run_install(&mm, &pid, upgrade) {
                    Ok(msg) => { let _ = tx2.send(Event::OpDone { ok: true, msg,
                        history: Some(HistoryEntry { when: now_unix(), app_id: format!("{}:{pid}", mm.id),
                            app_name: format!("{pid} ({})", mm.name), from_version: String::new(),
                            to_version: String::new(), success: true,
                            note: if upgrade { "Updated".into() } else { "Installed".into() } }) }); }
                    Err(e) => { let _ = tx2.send(Event::OpDone { ok: false, msg: e.clone(),
                        history: Some(HistoryEntry { when: now_unix(), app_id: format!("{}:{pid}", mm.id),
                            app_name: format!("{pid} ({})", mm.name), from_version: String::new(),
                            to_version: String::new(), success: false, note: e }) }); }
                }
            });
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone(); let tx_c = tx.clone();
        ui.on_update_all(move || {
            let Some(ui) = ui_w.upgrade() else { return };
            let st = state_c.borrow_mut();
            st.cancel.store(false, Ordering::SeqCst);
            let cancel = st.cancel.clone();
            let pkgs = st.outdated.clone(); let mgrs = st.managers.clone();
            if pkgs.is_empty() { return; }
            ui.set_busy(true); ui.set_show_progress(true); ui.set_can_cancel(true);
            ui.set_busy_text(format!("Updating {} packages…", pkgs.len()).into());
            let tx2 = (*tx_c).clone();
            std::thread::spawn(move || {
                let (mut done, mut failed) = (0, 0);
                for (i, p) in pkgs.iter().enumerate() {
                    if cancel.load(Ordering::SeqCst) {
                        let _ = tx2.send(Event::OpDone { ok: false,
                            msg: format!("Update all cancelled — {done} done, {} left", pkgs.len() - i),
                            history: None }); return; }
                    let _ = tx2.send(Event::Progress(i as f32 / pkgs.len() as f32,
                        format!("Updating {} ({}/{})…", p.name, i + 1, pkgs.len())));
                    if let Some(m) = mgrs.iter().find(|m| m.id == p.manager_id) {
                        match managers::run_install(m, &p.id, true) { Ok(_) => done += 1, Err(_) => failed += 1 }
                    }
                }
                let _ = tx2.send(Event::OpDone { ok: failed == 0,
                    msg: format!("Update all finished: {done} updated, {failed} failed"),
                    history: Some(HistoryEntry { when: now_unix(), app_id: "update-all".into(),
                        app_name: "Update all".into(), from_version: String::new(), to_version: String::new(),
                        success: failed == 0, note: format!("{done} updated, {failed} failed") }) });
            });
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone();
        ui.on_manager_toggle(move |id, on| {
            let Some(ui) = ui_w.upgrade() else { return };
            let mut st = state_c.borrow_mut();
            st.settings.set_manager_enabled(id.as_str(), on);
            if let Some(m) = st.managers.iter_mut().find(|m| m.id == id.as_str()) {
                m.enabled = on; m.state = if on { ManagerState::Checking } else { ManagerState::Disabled }; }
            save_settings(&ui, &st); refresh(&ui, &st);
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone(); let tx_c = tx.clone();
        ui.on_manager_check(move |id| {
            let Some(ui) = ui_w.upgrade() else { return };
            let st = state_c.borrow();
            let Some(m) = st.managers.iter().find(|m| m.id == id.as_str()).cloned() else { return };
            ui.set_busy(true); ui.set_show_progress(true); ui.set_progress(0.5);
            ui.set_busy_text(format!("Checking {}…", m.name).into());
            let tx2 = (*tx_c).clone();
            std::thread::spawn(move || {
                let mut mm = m.clone(); managers::probe(&mut mm);
                let (ok, msg) = if mm.state == ManagerState::Ready {
                    match managers::outdated(&mm) { Ok(p) => (true, format!("{}: {} outdated package{}", mm.name, p.len(), if p.len() == 1 { "" } else { "s" })),
                        Err(e) => (false, format!("{} check failed: {e}", mm.name)) }
                } else { (false, format!("{}: {}", mm.name, mm.state.label())) };
                let _ = tx2.send(Event::OpDone { ok, msg, history: None });
            });
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone();
        ui.on_bundle_export(move |path| {
            let Some(ui) = ui_w.upgrade() else { return };
            let mut st = state_c.borrow_mut();
            let mut pkgs = st.outdated.clone();
            pkgs.extend(st.discover.iter().filter(|p| !p.installed_version.is_empty()).cloned());
            if pkgs.is_empty() { toast(&ui, &mut st, "Nothing to export yet — run a check first"); return; }
            match std::fs::write(path.as_str(), bundle::export_bundle(&pkgs)) {
                Ok(()) => toast(&ui, &mut st, &format!("Bundle exported: {} packages", pkgs.len())),
                Err(e) => { ui.set_error_title("Bundle export failed".into()); ui.set_error_body(e.to_string().into()); }
            }
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone(); let tx_c = tx.clone();
        ui.on_bundle_import(move |path| {
            let Some(ui) = ui_w.upgrade() else { return };
            let st = state_c.borrow();
            match std::fs::read_to_string(path.as_str()).map_err(|e| e.to_string())
                .and_then(|t| bundle::import_bundle(&t)) {
                Ok(pkgs) => {
                    ui.set_busy(true); ui.set_show_progress(true); ui.set_can_cancel(true);
                    ui.set_busy_text(format!("Importing {} packages…", pkgs.len()).into());
                    let mgrs = st.managers.clone(); let cancel = st.cancel.clone();
                    cancel.store(false, Ordering::SeqCst);
                    let tx2 = (*tx_c).clone();
                    std::thread::spawn(move || {
                        let (mut done, mut failed) = (0, 0);
                        for p in &pkgs {
                            if cancel.load(Ordering::SeqCst) { break; }
                            match mgrs.iter().find(|m| m.id == p.manager_id) {
                                Some(m) if m.enabled => match managers::run_install(m, &p.id, false) {
                                    Ok(_) => done += 1, Err(_) => failed += 1 },
                                _ => failed += 1,
                            }
                        }
                        let _ = tx2.send(Event::OpDone { ok: failed == 0,
                            msg: format!("Bundle import: {done} installed, {failed} failed/skipped"),
                            history: Some(HistoryEntry { when: now_unix(), app_id: "bundle".into(),
                                app_name: "Bundle import".into(), from_version: String::new(),
                                to_version: String::new(), success: failed == 0,
                                note: format!("{done} installed, {failed} failed/skipped") }) });
                    });
                }
                Err(e) => { ui.set_error_title("Bundle import failed".into()); ui.set_error_body(e.into()); }
            }
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone();
        ui.on_clear_history(move || {
            let Some(ui) = ui_w.upgrade() else { return };
            let mut st = state_c.borrow_mut();
            st.history.clear(); settings::save_history(&st.history); refresh(&ui, &st);
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone();
        ui.on_appearance_changed(move |mode| {
            let Some(ui) = ui_w.upgrade() else { return };
            let mut st = state_c.borrow_mut();
            st.settings.appearance = mode.to_string();
            apply_theme(&ui, &st); save_settings(&ui, &st);
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone();
        ui.on_style_changed(move |name| {
            let Some(ui) = ui_w.upgrade() else { return };
            let mut st = state_c.borrow_mut();
            st.settings.style = name.to_string();
            ui.set_style_name(name);
            apply_theme(&ui, &st); save_settings(&ui, &st);
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone();
        ui.on_setting_changed(move |key, value| {
            let Some(ui) = ui_w.upgrade() else { return };
            let mut st = state_c.borrow_mut();
            let on = value.as_str() == "1";
            match key.as_str() {
                "auto_check" => st.settings.auto_check = on,
                "interval" => st.settings.check_interval_hours = match value.as_str() {
                    "6 hours" => 6, "12 hours" => 12, "Weekly" => 168, _ => 24 },
                "auto_install" => st.settings.auto_install = on,
                "prerelease" => st.settings.include_prerelease = on,
                "animations" => { st.settings.animations = on; apply_theme(&ui, &st); }
                "tray" => { st.settings.minimize_to_tray = on;
                    #[cfg(windows)] sync_tray(on); }
                "launch_login" => { st.settings.launch_at_login = on;
                    if let Err(e) = platform::set_launch_at_login(on) {
                        ui.set_error_title("Launch at login failed".into()); ui.set_error_body(e.into()); } }
                "notifications" => st.settings.notifications = on,
                "notify_summary" => st.settings.notify_summary = on,
                "notify_updates" => st.settings.notify_updates = on,
                "notify_silent" => st.settings.notify_silent_running = on,
                "notify_failure" => st.settings.notify_failure = on,
                "notify_success" => st.settings.notify_success = on,
                "notify_sticky" => st.settings.notify_sticky = on,
                _ => {}
            }
            save_settings(&ui, &st);
        });
    }
    {
        let ui_w = ui.as_weak();
        ui.on_settings_search(move |q| {
            let Some(ui) = ui_w.upgrade() else { return };
            let q = q.to_lowercase();
            let show = |keys: &str| q.is_empty() || keys.contains(q.as_str());
            ui.set_show_appearance(show("appearance dark light device style theme color animations"));
            ui.set_show_updates(show("updates automatic check interval install pre-release beta channel"));
            ui.set_show_managers_sec(show("package managers sources winget scoop brew"));
            ui.set_show_notifications(show("notifications toast desktop summary failure success sticky silent"));
            ui.set_show_behavior(show("behavior tray minimize launch login startup"));
            ui.set_show_about(show("about version update github newleaf"));
        });
    }
    {
        let tx_c = tx.clone(); let ui_w = ui.as_weak();
        ui.on_self_update_check(move || {
            let Some(ui) = ui_w.upgrade() else { return };
            ui.set_self_update_text("Checking GitHub for the latest NewLeaf…".into());
            let tx2 = (*tx_c).clone();
            std::thread::spawn(move || {
                match selfupdate::check_latest() {
                    Ok(rel) if selfupdate::update_available(newleaf::VERSION, &rel) => {
                        match selfupdate::current_asset(&rel).cloned() {
                            Some(asset) => { let _ = tx2.send(Event::SelfUpdate {
                                text: format!("NewLeaf {} is available ({}, {}). Install replaces this copy and restarts.",
                                    rel.version, asset.name, format_bytes(asset.size)),
                                ready: true, asset: Some((rel, asset)) }); }
                            None => { let _ = tx2.send(Event::SelfUpdate {
                                text: format!("NewLeaf {} is available, but no download matches this platform. Open GitHub to get it.", rel.version),
                                ready: false, asset: None }); }
                        }
                    }
                    Ok(rel) => { let _ = tx2.send(Event::SelfUpdate {
                        text: format!("NewLeaf {} — you are up to date (latest is {}).", newleaf::VERSION, rel.version),
                        ready: false, asset: None }); }
                    Err(e) => { let _ = tx2.send(Event::SelfUpdate {
                        text: format!("Update check failed: {e}"), ready: false, asset: None }); }
                }
            });
        });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone(); let tx_c = tx.clone();
        ui.on_self_update_install(move || {
            let Some(ui) = ui_w.upgrade() else { return };
            let st = state_c.borrow();
            let Some((_rel, asset)) = st.pending_self.clone() else { return };
            ui.set_show_progress(true); ui.set_progress(0.0);
            ui.set_self_update_text(format!("Downloading {}…", asset.name).into());
            let tx2 = (*tx_c).clone();
            std::thread::spawn(move || {
                let txp = tx2.clone(); let name = asset.name.clone();
                let res = selfupdate::download(&asset.url, move |p| {
                    let _ = txp.send(Event::Progress(p, format!("Downloading {name}…"))); });
                match res.and_then(|bytes| selfupdate::verify(&bytes, &asset).map(|_| bytes)) {
                    Ok(bytes) => {
                        let _ = tx2.send(Event::SelfUpdate { text: "Installing and restarting…".into(),
                            ready: false, asset: None });
                        if let Err(e) = selfupdate::install_and_relaunch(&bytes, &asset.name) {
                            let _ = tx2.send(Event::SelfUpdate {
                                text: format!("Update failed — your working version was kept. {e}"),
                                ready: true, asset: None });
                        }
                    }
                    Err(e) => { let _ = tx2.send(Event::SelfUpdate {
                        text: format!("Update download failed — your working version was kept. {e}"),
                        ready: true, asset: None }); }
                }
            });
        });
    }
    ui.on_open_url(|url| { let _ = open::that(url.as_str()); });
    {
        let ui_w = ui.as_weak();
        ui.on_drag_window(move || { if let Some(ui) = ui_w.upgrade() { drag_window(&ui); } });
    }
    {
        let ui_w = ui.as_weak();
        ui.on_resize_window(move |dir| { if let Some(ui) = ui_w.upgrade() { resize_window(&ui, dir.as_str()); } });
    }
    {
        let ui_w = ui.as_weak(); let state_c = state.clone();
        ui.on_minimize_window(move || {
            let Some(ui) = ui_w.upgrade() else { return };
            let tray = state_c.borrow().settings.minimize_to_tray;
            #[cfg(windows)] if tray { ui.window().hide().ok(); sync_tray(true); return; }
            let _ = tray;
            ui.window().set_minimized(true);
        });
    }
    {
        let ui_w = ui.as_weak();
        ui.on_maximize_window(move || {
            if let Some(ui) = ui_w.upgrade() {
                let m = ui.window().is_maximized();
                ui.window().set_maximized(!m);
            }
        });
    }
    {
        let ui_w = ui.as_weak();
        ui.on_close_window(move || { if let Some(ui) = ui_w.upgrade() { ui.window().hide().ok(); } });
    }
    #[cfg(windows)] sync_tray(state.borrow().settings.minimize_to_tray);
    if !demo_mode && state.borrow().settings.auto_check_due(now_unix()) {
        ui.set_busy(true); ui.set_show_progress(true); ui.set_progress(0.05);
        ui.set_busy_text("Automatic check…".into());
        run_scan((*tx).clone(), state.borrow().settings.clone());
    }
    // Harness: scripted demo sequence for the showcase video (NEWLEAF_SCRIPT=1)
    if std::env::var("NEWLEAF_SCRIPT").map(|v| v == "1").unwrap_or(false) {
        let ui_w = ui.as_weak();
        std::thread::spawn(move || {
            let steps: Vec<(u64, Box<dyn Fn(&AppWindow) + Send>)> = vec![
                (1200, Box::new(|ui: &AppWindow| ui.invoke_check_updates())),
                (4200, Box::new(|ui: &AppWindow| ui.set_tab(1))),
                (5600, Box::new(|ui: &AppWindow| { ui.set_my_query("fire".into());
                    ui.invoke_my_search("fire".into(), "All".into()); })),
                (7200, Box::new(|ui: &AppWindow| { ui.set_my_query("".into());
                    ui.invoke_my_search("".into(), "All".into()); ui.set_tab(2);
                    ui.set_discover_query("firefox".into()); ui.invoke_discover_search("firefox".into()); })),
                (9200, Box::new(|ui: &AppWindow| ui.set_tab(3))),
                (10800, Box::new(|ui: &AppWindow| ui.set_tab(4))),
                (12200, Box::new(|ui: &AppWindow| { ui.set_tab(0); ui.set_settings_open(true); })),
                (14000, Box::new(|ui: &AppWindow| { ui.set_appearance("Light".into());
                    ui.invoke_appearance_changed("Light".into()); })),
                (15800, Box::new(|ui: &AppWindow| { ui.set_appearance("Dark".into());
                    ui.invoke_appearance_changed("Dark".into());
                    ui.invoke_style_changed("Crimson".into()); })),
                (17800, Box::new(|ui: &AppWindow| { ui.invoke_style_changed("".into());
                    ui.set_settings_open(false); })),
            ];
            let start = std::time::Instant::now();
            for (at, f) in steps {
                let wait = at.saturating_sub(start.elapsed().as_millis() as u64);
                std::thread::sleep(std::time::Duration::from_millis(wait));
                let f = std::sync::Mutex::new(Some(f));
                let _ = slint::invoke_from_event_loop(move || {
                    // ui handle captured via thread-local weak set below
                    SCRIPT_UI.with(|c| { if let Some(w) = c.borrow().as_ref() {
                        if let Some(ui) = w.upgrade() {
                            if let Some(f) = f.lock().unwrap().take() { f(&ui); } } } });
                });
            }
            let _ = ui_w;
        });
        SCRIPT_UI.with(|c| *c.borrow_mut() = Some(ui.as_weak()));
    }
    ui.run()?;
    Ok(())
}
thread_local! { static SCRIPT_UI: RefCell<Option<slint::Weak<AppWindow>>> = const { RefCell::new(None) }; }
fn drag_window(ui: &AppWindow) {
    use slint::winit_030::WinitWindowAccessor;
    ui.window().with_winit_window(|w| { let _ = w.drag_window(); });
}
fn resize_window(ui: &AppWindow, dir: &str) {
    use slint::winit_030::{winit::window::ResizeDirection, WinitWindowAccessor};
    let d = match dir { "left" => ResizeDirection::West, "right" => ResizeDirection::East,
        _ => ResizeDirection::South };
    ui.window().with_winit_window(|w| { let _ = w.drag_resize_window(d); });
}
#[cfg(windows)]
mod tray {
    use std::sync::Mutex;
    use tray_icon::menu::{Menu, MenuEvent, MenuItem};
    use tray_icon::{Icon, TrayIcon, TrayIconBuilder};
    thread_local! { static TRAY: std::cell::RefCell<Option<TrayIcon>> = const { std::cell::RefCell::new(None) }; }
    pub static ACTION: Mutex<Option<String>> = Mutex::new(None);
    pub fn sync(on: bool) {
        TRAY.with(|cell| {
        let mut guard = cell.borrow_mut();
        if on && guard.is_none() {
            let menu = Menu::new();
            let open = MenuItem::with_id("open", "Open NewLeaf", true, None);
            let check = MenuItem::with_id("check", "Check for updates", true, None);
            let quit = MenuItem::with_id("quit", "Quit", true, None);
            let _ = menu.append_items(&[&open, &check, &quit]);
            let mut rgba = vec![0u8; 32 * 32 * 4];
            for i in 0..32 * 32 { rgba[i*4] = 34; rgba[i*4+1] = 197; rgba[i*4+2] = 94; rgba[i*4+3] = 255; }
            if let Ok(icon) = Icon::from_rgba(rgba, 32, 32) {
                if let Ok(t) = TrayIconBuilder::new().with_menu(Box::new(menu))
                    .with_tooltip("NewLeaf").with_icon(icon).build() { *guard = Some(t); }
            }
            std::thread::spawn(|| {
                while let Ok(ev) = MenuEvent::receiver().recv() {
                    *ACTION.lock().unwrap() = Some(ev.id().as_ref().to_string());
                }
            });
        } else if !on { *guard = None; }
        });
    }
    pub fn take_action() -> Option<String> { ACTION.lock().unwrap().take() }
}
#[cfg(windows)] fn sync_tray(on: bool) { tray::sync(on); }
#[cfg(windows)]
fn poll_tray(ui: &AppWindow) {
    match tray::take_action().as_deref() {
        Some("open") => { ui.window().show().ok(); }
        Some("check") => { ui.window().show().ok(); ui.invoke_check_updates(); }
        Some("quit") => { std::process::exit(0); }
        _ => {}
    }
}
