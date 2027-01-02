//! The eidos launcher's shell: profiles, versions, mods, Play and invite
//! links. The pages are in the front end; this file holds the state and the
//! commands the pages call.
//!
//! TODO (later, docs/distribution.md "Joining a game with other versions or
//! mods"): "Get and join" for an invite link. It needs the host's version
//! and mod list in the invite, and the mods index. Today an invite link only
//! launches the chosen profile with the join argument.

mod catalog;
mod datamove;
mod game;
mod gamedata;
mod ghdownload;
mod launch;
mod layout;
mod mods;
mod oldsaves;
#[cfg(desktop)]
mod pad;
mod profile;
mod remote;
mod rom;
mod save_edit;
mod save_layout;
mod saves;
mod sequel;
mod settings;
mod shortcut;
mod speech;
mod logoedge;
mod titleart;
mod versions;

use std::collections::{BTreeMap, HashMap};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};

use serde::Serialize;
use tauri::{Emitter, Manager, State};
use tauri_plugin_deep_link::DeepLinkExt;
use tauri_plugin_dialog::DialogExt;

use game::Game;
use layout::Layout;
use settings::Settings;

struct App {
    layout: Layout,
    settings: Mutex<Settings>,
    /// Profile name to process id, for the games that run now.
    running: Arc<Mutex<HashMap<String, u32>>>,
    /// An invite link that arrived before the page asked for it.
    pending_join: Mutex<Option<String>>,
    /// The save open in the editor, and its profile.
    editor: Mutex<Option<(String, save_edit::Session)>>,
}

impl App {
    fn settings(&self) -> Settings {
        self.settings.lock().unwrap().clone()
    }

    fn is_running(&self, name: &str) -> bool {
        self.running.lock().unwrap().contains_key(name)
    }

    fn refuse_if_running(&self, name: &str) -> Result<(), String> {
        if self.is_running(name) {
            Err(format!("{name} is running. Close the game first."))
        } else {
            Ok(())
        }
    }
}

type R<T> = Result<T, String>;

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
struct Overview {
    profiles: Vec<profile::Profile>,
    installed: Vec<String>,
    local_build: Option<String>,
    local_ok: bool,
    running: Vec<String>,
    /// The games each installed version, and "local", has a program for.
    plays: BTreeMap<String, Vec<Game>>,
    launcher_version: &'static str,
    root: String,
}

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
struct SettingsView {
    repo: String,
    token_set: bool,
    index_url: String,
    local_build: Option<String>,
}

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
struct Remote {
    tag: String,
    id: Option<String>,
    name: String,
    prerelease: bool,
    published: Option<String>,
    size: Option<u64>,
    /// The release notes (Markdown), when the release list gave them.
    notes: Option<String>,
    /// The release has a file for this platform and a SHA256SUMS file.
    available: bool,
    installed: bool,
}

#[tauri::command]
fn overview(app: State<App>) -> R<Overview> {
    let s = app.settings();
    for p in profile::list(&app.layout).map_err(|e| e.to_string())? {
        fit_profile(&app, &p.name);
    }
    let profiles = profile::list(&app.layout).map_err(|e| e.to_string())?;
    let local_ok = s
        .local_build
        .as_deref()
        .is_some_and(|d| versions::find_exe(d).is_some());
    let mut running: Vec<String> = app.running.lock().unwrap().keys().cloned().collect();
    running.sort();
    let installed = versions::installed(&app.layout);
    let mut plays: BTreeMap<String, Vec<Game>> =
        installed.iter().map(|id| (id.clone(), versions::plays(id))).collect();
    if local_ok {
        plays.insert(versions::LOCAL.into(), versions::plays(versions::LOCAL));
    }
    Ok(Overview {
        profiles,
        installed,
        plays,
        local_build: s.local_build.map(|p| p.to_string_lossy().into_owned()),
        local_ok,
        running,
        launcher_version: env!("CARGO_PKG_VERSION"),
        root: app.layout.root.to_string_lossy().into_owned(),
    })
}

#[tauri::command]
fn create_profile(app: State<App>, name: String, game: String) -> R<profile::Profile> {
    let made = profile::create(&app.layout, &name, &game)?;
    fit_profile(&app, &made.name);
    profile::get(&app.layout, &made.name)
}

/// A profile whose game and language have no ROM plays the one the library
/// has, when there is only one to play (rom::fit): a library of Italian
/// Black alone makes every profile Italian Black, with nothing to choose.
fn fit_profile(app: &App, name: &str) {
    let Ok(p) = profile::get(&app.layout, name) else {
        return;
    };
    if app.running.lock().unwrap().contains_key(name) {
        return;
    }
    if let Some((game, language)) = rom::fit_in(&app.settings().roms, &p.game, &p.language, profile::is_game_profile(name)) {
        let _ = profile::set_game(&app.layout, name, game);
        let _ = profile::set_language(&app.layout, name, language);
    }
}

#[tauri::command]
fn rename_profile(app: State<App>, from: String, to: String) -> R<()> {
    app.refuse_if_running(&from)?;
    profile::rename(&app.layout, &from, &to)
}

#[tauri::command]
fn duplicate_profile(app: State<App>, name: String) -> R<profile::Profile> {
    app.refuse_if_running(&name)?;
    profile::duplicate(&app.layout, &name)
}

#[tauri::command]
fn delete_profile(app: State<App>, name: String) -> R<()> {
    app.refuse_if_running(&name)?;
    profile::delete(&app.layout, &name)
}

#[tauri::command]
fn set_profile_version(app: State<App>, name: String, version: String) -> R<()> {
    profile::set_version(&app.layout, &name, &version)
}

#[tauri::command]
fn set_profile_game(app: State<App>, name: String, game: String) -> R<()> {
    app.refuse_if_running(&name)?;
    profile::set_game(&app.layout, &name, &game)
}

#[tauri::command]
fn set_profile_layout(app: State<App>, name: String, layout: String) -> R<()> {
    profile::set_layout(&app.layout, &name, &layout)
}

/// Puts a shortcut that starts the profile's game on the desktop; its path.
#[tauri::command(async)]
fn create_shortcut(app: State<App>, handle: tauri::AppHandle, name: String) -> R<String> {
    profile::get(&app.layout, &name)?;
    let desktop = handle.path().desktop_dir().map_err(|_| "The desktop folder cannot be found.")?;
    // an AppImage runs from a place that is gone later: the image itself
    let launcher = std::env::var_os("APPIMAGE")
        .map(PathBuf::from)
        .map_or_else(std::env::current_exe, Ok)
        .map_err(|e| format!("The launcher's own file cannot be found: {e}"))?;
    shortcut::create(&desktop, &launcher, &name).map(|p| p.to_string_lossy().into_owned())
}

#[tauri::command]
fn set_profile_language(app: State<App>, name: String, language: String) -> R<()> {
    app.refuse_if_running(&name)?;
    profile::set_language(&app.layout, &name, &language)
}

#[tauri::command]
fn set_profile_data_root(app: State<App>, name: String, path: String) -> R<()> {
    app.refuse_if_running(&name)?;
    profile::set_data_root(&app.layout, &name, &path)
}

/// Moves the profile's game data folder; the answer says what happened.
#[tauri::command]
async fn move_profile_data(app: State<'_, App>, name: String, to: String) -> R<String> {
    app.refuse_if_running(&name)?;
    let layout = app.layout.clone();
    tauri::async_runtime::spawn_blocking(move || datamove::move_profile_data(&layout, &name, &to))
        .await
        .map_err(|e| e.to_string())?
}

/// The releases of the eidos repository, with what this platform can install.
#[tauri::command]
async fn list_remote(app: State<'_, App>) -> R<Vec<Remote>> {
    let s = app.settings();
    // test builds only when the player asked for them (Settings > Updates)
    let s2_pre = s.pre_releases;
    let installed = versions::installed(&app.layout);
    let pattern = versions::asset_pattern(std::env::consts::OS);
    let layout = app.layout.clone();
    let list = tauri::async_runtime::spawn_blocking(move || {
        remote::list(&layout, &s.repo, s.token())
    })
    .await
    .map_err(|e| e.to_string())??;
    Ok(list
        .iter()
        .filter(|r| s2_pre || !r.prerelease)
        .map(|r| {
            let asset = releases::pick_asset(r, pattern);
            let sums = releases::pick_asset(r, "SHA256SUMS");
            let id = versions::version_id(&r.tag_name);
            Remote {
                tag: r.tag_name.clone(),
                installed: id.as_ref().is_some_and(|i| installed.contains(i)),
                available: asset.is_some() && sums.is_some() && id.is_some(),
                id,
                name: r.name.clone().filter(|n| !n.is_empty()).unwrap_or_else(|| r.tag_name.clone()),
                prerelease: r.prerelease,
                published: r.published_at.clone(),
                // 0: a release known from the feed only, size unknown
                size: asset.map(|a| a.size).filter(|&n| n > 0),
                notes: r.body.clone().filter(|b| !b.trim().is_empty()),
            }
        })
        .collect())
}

fn install_blocking(
    layout: &Layout,
    s: &Settings,
    tag: &str,
    stage: &dyn Fn(&str),
) -> R<()> {
    let id = versions::version_id(tag).ok_or("That version name cannot be installed.")?;
    let dest = layout.version(&id);
    if dest.exists() {
        return Err(format!("Version {id} is already installed."));
    }
    stage("Looking up the release");
    let list = remote::list(layout, &s.repo, s.token())?;
    let release = list
        .iter()
        .find(|r| r.tag_name == tag)
        .ok_or("The release is not in the list.")?;
    let asset = releases::pick_asset(release, versions::asset_pattern(std::env::consts::OS))
        .ok_or("The release has no file for this system.")?;
    let sums_asset = releases::pick_asset(release, "SHA256SUMS")
        .ok_or("The release has no SHA256SUMS file, so the download cannot be checked.")?;

    let tmp = layout.launcher().join("downloads").join(&id);
    let _ = std::fs::remove_dir_all(&tmp);
    std::fs::create_dir_all(&tmp).map_err(|e| e.to_string())?;
    let result = (|| -> R<()> {
        stage("Downloading the checksums");
        let sums_path = tmp.join("SHA256SUMS");
        ghdownload::download(sums_asset, s.token(), &sums_path, None)?;
        let sums = std::fs::read_to_string(&sums_path).map_err(|e| e.to_string())?;
        let want = releases::checksum_for(&sums, &asset.name)
            .ok_or_else(|| format!("SHA256SUMS has no entry for {}.", asset.name))?;
        stage("Downloading eidos");
        let file = tmp.join(&asset.name);
        ghdownload::download(asset, s.token(), &file, Some(&want))?;
        stage("Unpacking");
        if asset.name.to_lowercase().ends_with(".zip") {
            versions::unzip(&file, &dest).map_err(|e| e.to_string())
        } else {
            std::fs::create_dir_all(&dest).map_err(|e| e.to_string())?;
            let target = dest.join("eidos.AppImage");
            std::fs::copy(&file, &target).map_err(|e| e.to_string())?;
            #[cfg(unix)]
            {
                use std::os::unix::fs::PermissionsExt;
                std::fs::set_permissions(&target, std::fs::Permissions::from_mode(0o755))
                    .map_err(|e| e.to_string())?;
            }
            Ok(())
        }
    })();
    let _ = std::fs::remove_dir_all(&tmp);
    result?;
    if versions::find_exe(&dest).is_none() {
        let _ = std::fs::remove_dir_all(&dest);
        return Err("The download has no eidos program in it.".into());
    }
    Ok(())
}

#[tauri::command]
async fn install_version(app: State<'_, App>, handle: tauri::AppHandle, tag: String) -> R<()> {
    let layout = app.layout.clone();
    let s = app.settings();
    let done = handle.clone();
    tauri::async_runtime::spawn_blocking(move || {
        let t = tag.clone();
        let emit = move |stage: &str| {
            let _ = handle.emit("install-progress", (t.clone(), stage.to_string()));
        };
        install_blocking(&layout, &s, &tag, &emit)
    })
    .await
    .map_err(|e| e.to_string())??;
    // a game that can import old saves or put saves in order may be here
    // now: the page does both again (App.svelte, saveChores)
    let _ = done.emit("version-installed", ());
    Ok(())
}

#[tauri::command]
fn remove_version(app: State<App>, id: String) -> R<()> {
    if versions::version_id(&id).as_deref() != Some(id.as_str()) {
        return Err("That is not a version name.".into());
    }
    let used: Vec<String> = profile::list(&app.layout)
        .map_err(|e| e.to_string())?
        .into_iter()
        .filter(|p| p.version == id)
        .map(|p| p.name)
        .collect();
    if let Some(name) = used.first() {
        return Err(format!("The profile {name} uses version {id}. Change it first."));
    }
    let dir = app.layout.version(&id);
    if !dir.is_dir() {
        return Err(format!("Version {id} is not installed."));
    }
    std::fs::remove_dir_all(dir).map_err(|e| e.to_string())
}

/// What `play` started: the version it ran.
#[derive(Serialize)]
struct Started {
    version: String,
}

// (off the main thread: another game's data may have to be made first)
#[tauri::command(async)]
fn play(
    app: State<App>,
    handle: tauri::AppHandle,
    name: String,
    join: Option<String>,
    layout: Option<String>,
) -> R<Started> {
    start(&app, handle, &name, join, layout, false)
}

/// Starts a profile's game. `layout`: "one" or "classic", else the profile's
/// own choice. `alone`: the launcher has no window (a desktop shortcut) and
/// ends with the game.
fn start(
    app: &App,
    handle: tauri::AppHandle,
    name: &str,
    join: Option<String>,
    layout: Option<String>,
    alone: bool,
) -> R<Started> {
    app.refuse_if_running(name)?;
    fit_profile(app, name);
    let p = profile::get(&app.layout, name)?;
    let game = Game::parse(&p.game).ok_or("That game is not known.")?;
    let s = app.settings();
    let v = versions::resolve_game(&app.layout, s.local_build.as_deref(), &p.version, game)?;
    let join = match join {
        Some(_) if game.sequel() => {
            return Err(format!("Pokémon {} has no Multiplayer to join.", game.name()));
        }
        Some(code) => Some(
            launch::parse_invite(&launch::invite_url(&code)).ok_or("That join code is not valid.")?,
        ),
        None => None,
    };
    let layout = match layout.as_deref().or(Some(p.layout.as_str())).filter(|l| !l.is_empty()) {
        None => launch::Layout::One,
        Some(text) => launch::Layout::parse(text).ok_or("That screen layout is not known.")?,
    };
    // the profile's game and language: their ROM to the game, and their own
    // game data folder (English Black keeps the default one)
    let code = rom::code_for(&p.game, &p.language)
        .ok_or_else(|| format!("eidos does not play Pokémon {} in that language.", game.name()))?;
    let chosen = rom::with_code(&s.roms, &code).ok_or_else(|| {
        let have: Vec<String> = rom::playable(&s.roms).iter().map(|e| rom::describe(&e.code)).collect();
        if have.is_empty() {
            format!("This profile plays {}, and there is no ROM yet. Add one in Settings, ROMs.", rom::describe(&code))
        } else {
            format!(
                "This profile plays {}, and your ROMs are {}. Change the profile's language, or add that ROM in Settings, ROMs.",
                rom::describe(&code),
                have.join("; ")
            )
        }
    })?;
    let home = game_home();
    if let Some(home) = &home {
        // Black 2 and White 2 have a folder of their own in the game's
        let home = if game.sequel() { home.join("bw2") } else { home.clone() };
        let _ = rom::remember(&home, Some(&chosen.path));
    }
    let mut data_root = p.data_root.clone();
    if data_root.is_empty() {
        if let Some(own) = home.as_ref().and_then(|h| datamove::own_folder(h, &code)) {
            data_root = own.to_string_lossy().into_owned();
        }
    }
    let dir = app.layout.profile(name);
    if let Some(home) = &home {
        make_borrowed(&v.exe, home, &s.roms, game, &mods::list_in(&dir, &p.language))?;
    }
    // speech: once the switch was used, said to the game each time, on or off, so
    // what lies beside the program or stands in a profile's settings does not
    // decide it.  Who never touched it starts the game as before.
    let speech = (s.speech || s.speech_chosen) && speech::knows(&v.id);
    let speech = speech.then_some(s.speech);
    let prism = speech.filter(|&on| on).and_then(|_| speech::library(&app.layout, &v.exe));
    let mut args = launch::eidos_args(&dir, &data_root, join.as_deref(), layout, speech);
    if game.sequel() {
        // (the ROM or the data folder says which game it is)
        args.extend(launch::rom_args(&data_root, &chosen.path));
    }
    let log = app.layout.launcher().join("last-start.txt");
    let mut child = launch::spawn(&v.exe, &args, prism.as_deref(), Some(&log))
        .map_err(|e| format!("Could not start eidos: {e}"))?;
    let began = std::time::Instant::now();
    app.running.lock().unwrap().insert(name.to_string(), child.id());
    let running = app.running.clone();
    let name = name.to_string();
    std::thread::spawn(move || {
        let ended = child.wait();
        running.lock().unwrap().remove(&name);
        let _ = handle.emit("running-changed", ());
        let failed = ended.ok().and_then(|s| launch::start_failure(s, began.elapsed(), Some(&log)));
        let shown = handle.get_webview_window("main").is_some_and(|w| w.is_visible().unwrap_or(false));
        if alone && !shown {
            match failed {
                Some(text) => tell_and_exit(&handle, text),
                None => handle.exit(0),
            }
        } else if let Some(text) = failed {
            let _ = handle.emit("start-failed", text);
        }
    });
    Ok(Started { version: v.id })
}

/// A mod that is on may take files from another of the player's games. eidos
/// reads them from that game's data folder, which is made at the game's first
/// start: made here when the player has the ROM and has not played it yet.
fn make_borrowed(exe: &Path, home: &Path, roms: &[rom::Entry], game: Game, list: &[mods::ModInfo]) -> R<()> {
    for group in list.iter().filter(|m| m.enabled && m.games.iter().any(|g| g == game.id())).flat_map(|m| &m.uses) {
        if group.iter().any(|g| g == game.id()) {
            continue;
        }
        let theirs: Vec<&rom::Entry> = rom::playable(roms)
            .into_iter()
            .filter(|e| Game::from_code(&e.code).is_some_and(|g| group.iter().any(|k| k == g.id())))
            .collect();
        let made = |e: &&rom::Entry| {
            let home = if Game::from_code(&e.code).is_some_and(Game::sequel) { home.join("bw2") } else { home.to_path_buf() };
            let dir = datamove::own_folder(&home, &e.code).unwrap_or_else(|| home.join("extract"));
            dir.join("eidos_manifest.json").is_file()
        };
        if let (false, Some(e)) = (theirs.iter().any(made), theirs.first()) {
            let out = launch::command(exe)
                .args(["--no-window", "--rom"])
                .arg(&e.path)
                .output()
                .map_err(|e| format!("Could not start eidos: {e}"))?;
            if !out.status.success() {
                return Err(format!(
                    "A mod uses files of {}, and eidos could not read them from that ROM. Check it in Settings, ROMs, or turn the mod off.",
                    rom::describe(&e.code)
                ));
            }
        }
    }
    Ok(())
}

/// What went wrong with a start from a shortcut, in the system's own box:
/// there is no window to say it in.
fn tell_and_exit(handle: &tauri::AppHandle, text: String) {
    let h = handle.clone();
    handle
        .dialog()
        .message(text)
        .title("eidos")
        .kind(tauri_plugin_dialog::MessageDialogKind::Error)
        .show(move |_| h.exit(1));
}

fn show_window(handle: &tauri::AppHandle) {
    if let Some(w) = handle.get_webview_window("main") {
        let _ = w.unminimize();
        let _ = w.show();
        let _ = w.set_focus();
    }
}

fn profile_dir(app: &App, name: &str) -> R<PathBuf> {
    profile::get(&app.layout, name)?;
    Ok(app.layout.profile(name))
}

/// The newest game the launcher can start that knows the import, if the
/// user folder holds old saves that wait for it.
fn old_saves_importer(app: &App) -> Option<versions::Resolved> {
    if !oldsaves::pending(&app.layout.root) {
        return None;
    }
    let s = app.settings();
    let v = versions::resolve(&app.layout, s.local_build.as_deref(), profile::LATEST).ok()?;
    oldsaves::can_import(&v.id).then_some(v)
}

/// Whether the saves a plain eidos kept before the game profiles wait to be
/// imported, and a game that can import them is installed.
#[tauri::command]
fn old_saves_pending(app: State<App>) -> bool {
    old_saves_importer(&app).is_some()
}

/// Imports them (the game's own rules, `eidos --import-old-saves`) and
/// returns the game's line about it.  Off the main thread: the window stays
/// alive and shows that it is at work.
#[tauri::command(async)]
fn import_old_saves(app: State<App>) -> R<String> {
    match old_saves_importer(&app) {
        Some(v) => oldsaves::import(&v.exe),
        None => Ok(String::new()),
    }
}

/// Puts each profile's saves folder in order (the game's own rules,
/// `eidos --tidy-saves`), with the newest game that knows how; a profile
/// whose game is running is left for later.  Returns the game's line for
/// each folder it changed.  Off the main thread.
#[tauri::command(async)]
fn tidy_saves(app: State<App>) -> R<Vec<String>> {
    let s = app.settings();
    let Ok(v) = versions::resolve(&app.layout, s.local_build.as_deref(), profile::LATEST) else {
        return Ok(Vec::new());
    };
    if !oldsaves::can_tidy(&v.id) {
        return Ok(Vec::new());
    }
    let mut notes = Vec::new();
    for p in profile::list(&app.layout).map_err(|e| e.to_string())? {
        // (the tidy step knows Black's and White's saves: it would set the
        // others aside as unreadable)
        if app.is_running(&p.name) || !Game::parse(&p.game).is_some_and(|g| !g.sequel()) {
            continue;
        }
        let note = oldsaves::tidy(&v.exe, &app.layout.profile(&p.name).join("saves"))?;
        if !note.is_empty() {
            notes.push(note);
        }
    }
    Ok(notes)
}

#[tauri::command]
fn mods_list(app: State<App>, profile: String) -> R<Vec<mods::ModInfo>> {
    let p = profile::get(&app.layout, &profile)?;
    let roms = app.settings().roms;
    let have: Vec<&str> = rom::playable(&roms).iter().filter_map(|e| Game::from_code(&e.code)).map(Game::id).collect();
    let mut list = mods::list_in(&app.layout.profile(&profile), &p.language);
    for m in &mut list {
        m.lacks = mods::lacks(&m.uses, &p.game, &have);
    }
    Ok(list)
}

#[tauri::command]
fn mod_help(app: State<App>, profile: String, folder: String) -> R<String> {
    mods::help(&profile_dir(&app, &profile)?, &folder)
}

#[tauri::command]
fn mods_set_enabled(app: State<App>, profile: String, folder: String, enabled: bool) -> R<()> {
    app.refuse_if_running(&profile)?;
    mods::set_enabled(&profile_dir(&app, &profile)?, &folder, enabled)
}

#[tauri::command]
fn mods_remove(app: State<App>, profile: String, folder: String) -> R<()> {
    app.refuse_if_running(&profile)?;
    mods::remove(&profile_dir(&app, &profile)?, &folder)
}

#[tauri::command]
fn mods_inspect(path: String) -> R<mods::PackageInfo> {
    mods::inspect_package(&PathBuf::from(path))
}

#[tauri::command]
fn mods_add(app: State<App>, profile: String, path: String) -> R<String> {
    app.refuse_if_running(&profile)?;
    let dir = profile_dir(&app, &profile)?;
    let src = PathBuf::from(path);
    if src.is_dir() {
        mods::add_folder(&dir, &src)
    } else {
        mods::add_package(&dir, &src)
    }
}

/// The mods of the katalogos index (or the index the settings name).  Runs
/// off the main thread: it downloads one small file per mod.
#[tauri::command]
async fn catalog_list(app: State<'_, App>) -> R<catalog::Catalog> {
    let url = app.settings().index_url;
    let cache = app.layout.launcher().join("katalogos-cache");
    tauri::async_runtime::spawn_blocking(move || catalog::list(&url, &cache))
        .await
        .map_err(|e| e.to_string())?
}

/// Installs or updates the index's mod at `index` in a profile.
#[tauri::command]
async fn catalog_install(app: State<'_, App>, profile: String, index: usize) -> R<String> {
    app.refuse_if_running(&profile)?;
    let dir = profile_dir(&app, &profile)?;
    let url = app.settings().index_url;
    tauri::async_runtime::spawn_blocking(move || catalog::install(&dir, &url, index))
        .await
        .map_err(|e| e.to_string())?
}

/// Opens the user folder, or a profile's folder, mods folder or saves folder.
/// An error names the folder, so the player can go there by hand.
#[tauri::command]
async fn open_folder(app: State<'_, App>, what: String, profile: Option<String>) -> R<()> {
    let path = match (what.as_str(), profile) {
        ("root", _) => app.layout.root.clone(),
        ("profile", Some(p)) => profile_dir(&app, &p)?,
        ("mods", Some(p)) => profile_dir(&app, &p)?.join("mods"),
        ("saves", Some(p)) => profile_dir(&app, &p)?.join("saves"),
        _ => return Err("Unknown folder.".into()),
    };
    std::fs::create_dir_all(&path).map_err(|e| e.to_string())?;
    let opener = match std::env::consts::OS {
        "windows" => "explorer",
        "macos" => "open",
        _ => "xdg-open",
    };
    tauri::async_runtime::spawn_blocking(move || {
        launch::open_with(opener, &path)
            .map_err(|why| format!("Could not open {}: {why}", path.display()))
    })
    .await
    .map_err(|e| e.to_string())?
}

fn view(s: &Settings) -> SettingsView {
    SettingsView {
        repo: s.repo.clone(),
        token_set: s.token().is_some(),
        index_url: s.index_url.clone(),
        local_build: s
            .local_build
            .as_ref()
            .map(|p| p.to_string_lossy().into_owned()),
    }
}

/// The game's own folder, where its `config.txt` is.
fn game_home() -> Option<PathBuf> {
    datamove::game_home(std::env::consts::OS, &|k| std::env::var(k).ok())
}

/// The library as the page shows it.
fn rom_views(app: &App, s: &Settings) -> Vec<rom::View> {
    let played: Vec<String> = profile::list(&app.layout)
        .unwrap_or_default()
        .iter()
        .filter_map(|p| rom::code_for(&p.game, &p.language))
        .collect();
    rom::views(&s.roms, &played)
}

/// Saves the library and gives the game its ROM (or none).
fn save_roms(app: &App, s: &Settings) -> R<()> {
    s.save(&app.layout.settings_file())
        .map_err(|e| format!("Could not save the settings: {e}"))?;
    if let Some(home) = game_home() {
        rom::remember(&home, rom::for_game(&s.roms).map(|e| e.path.as_path()))
            .map_err(|e| format!("Could not give the ROM to the game: {e}"))?;
    }
    Ok(())
}

/// The Pokemon on a game's box, its front battle sprite drawn from a ROM of
/// that game in the library, as PNG. None when the library holds no ROM of
/// that game: the page then shows the eidos dragon. Nothing is stored; the
/// picture comes from the player's ROM.
#[tauri::command]
async fn cover_art(app: State<'_, App>, game: String) -> R<Option<Vec<u8>>> {
    let game = Game::parse(&game).ok_or("That game is not known.")?;
    Ok(from_rom(&app, game, |rom| match game {
        Game::Black => nds::sprite::battle_front(rom, nds::sprite::RESHIRAM),
        Game::White => nds::sprite::battle_front(rom, nds::sprite::ZEKROM),
        Game::Black2 => nds::sprite::battle_front(rom, sequel::BLACK_KYUREM),
        Game::White2 => nds::sprite::battle_front(rom, sequel::WHITE_KYUREM),
    })
    .map(|i| nds::image::encode_png(&i)))
}

/// The game's logo from its ROM's title screen, as PNG.
#[tauri::command]
async fn logo_art(app: State<'_, App>, game: String) -> R<Option<Vec<u8>>> {
    let game = Game::parse(&game).ok_or("That game is not known.")?;
    Ok(from_rom(&app, game, titleart::logo).map(|i| nds::image::encode_png(&tight_crop(&logoedge::clean(&i).unwrap_or(i)))))
}

/// The game's title scene as PNG, drawn once from the ROM by the installed
/// eidos (titleart.rs). Empty: none yet.
#[tauri::command]
async fn title_art(app: State<'_, App>, game: String) -> R<tauri::ipc::Response> {
    let game = Game::parse(&game).ok_or("That game is not known.")?;
    let s = app.settings();
    let Some(e) = rom::playable(&s.roms).into_iter().find(|e| Game::from_code(&e.code) == Some(game)).cloned() else {
        return Ok(tauri::ipc::Response::new(Vec::new()));
    };
    let layout = app.layout.clone();
    let png = tauri::async_runtime::spawn_blocking(move || {
        titleart::kept(&layout, &e.code).or_else(|| {
            [profile::LATEST, versions::LOCAL]
                .into_iter()
                .filter_map(|id| versions::resolve_game(&layout, s.local_build.as_deref(), id, game).ok())
                .find_map(|v| titleart::draw(&layout, &v, game, &e.code, &e.path))
        })
    })
    .await
    .map_err(|e| e.to_string())?;
    Ok(tauri::ipc::Response::new(png.unwrap_or_default()))
}

/// A picture from the first ROM of a game that gives one.
fn from_rom(app: &App, game: Game, draw: impl Fn(&nds::rom::Rom) -> Result<nds::image::Rgba, String>) -> Option<nds::image::Rgba> {
    roms_of(app, game, None).iter().filter_map(|p| nds::rom::Rom::open(p).ok()).find_map(|r| draw(&r).ok())
}

/// The library's ROMs of a game, the one in the wanted language first. Any
/// file that opens will do: the pictures and names drawn from it are not the
/// game eidos plays.
fn roms_of(app: &App, game: Game, language: Option<char>) -> Vec<PathBuf> {
    let mut list: Vec<rom::Entry> = app
        .settings()
        .roms
        .into_iter()
        .filter(|e| Game::from_code(&e.code) == Some(game) && e.path.is_file())
        .collect();
    list.sort_by_key(|e| Some(e.code.chars().nth(3).unwrap_or(' ')) != language);
    list.into_iter().map(|e| e.path).collect()
}

/// The game code letter of a save's language (MyStatus language).
fn language_letter(language: u8) -> Option<char> {
    Some(match language {
        1 => 'J',
        2 => 'O',
        3 => 'F',
        4 => 'I',
        5 => 'D',
        7 => 'S',
        8 => 'K',
        _ => return None,
    })
}

/// Place names per ROM file, read once.
static PLACES: Mutex<Option<HashMap<PathBuf, Arc<Vec<String>>>>> = Mutex::new(None);

fn place_names(path: &Path, game: Game) -> Option<Arc<Vec<String>>> {
    if let Some(n) = PLACES
        .lock()
        .unwrap()
        .get_or_insert_with(HashMap::new)
        .get(path)
    {
        return Some(n.clone());
    }
    let rom = nds::rom::Rom::open(path).ok()?;
    let read = if game.sequel() { sequel::place_names } else { nds::place::place_names };
    let names = Arc::new(read(&rom).ok()?);
    PLACES
        .lock()
        .unwrap()
        .get_or_insert_with(HashMap::new)
        .insert(path.to_path_buf(), names.clone());
    Some(names)
}

/// A profile's saves, read from its save files; each place named from a
/// ROM of the save's game in the library.
#[tauri::command]
async fn saves(app: State<'_, App>, profile: String) -> R<Vec<saves::SaveView>> {
    let home = profile_dir(&app, &profile)?;
    let dir = home.join("saves");
    let mut list = saves::list(&dir);
    let plays = profile::get(&app.layout, &profile)?.game;
    let layers = gamedata::layers(&home, &dir, &plays);
    let off: Vec<_> = mods::list_in(&home, "")
        .into_iter()
        .map(|m| (m.name, home.join(if m.enabled { "mods" } else { "mods-disabled" }).join(m.folder)))
        .filter(|(_, root)| !layers.iter().any(|l| l.root == *root))
        .collect();
    for s in &mut list {
        let game = Game::parse(s.game).unwrap_or(Game::Black);
        let bytes = std::fs::read(saves::slot_path(&dir, s.slot)).unwrap_or_default();
        s.needs = gamedata::needs(bytes, &layers, &off, game);
        let place = roms_of(&app, game, language_letter(s.language))
            .iter()
            .find_map(|p| place_names(p, game))
            .and_then(|n| n.get(s.zone as usize).cloned());
        s.place = place.unwrap_or_default();
    }
    Ok(list)
}

/// Makes a save the one the game opens on (slot.txt, as eidos's title menu
/// writes it).
#[tauri::command]
fn set_current_save(app: State<App>, profile: String, slot: u32) -> R<()> {
    app.refuse_if_running(&profile)?;
    saves::set_current(&profile_dir(&app, &profile)?.join("saves"), slot)
}

/// Copies a save file into the profile's first free slot; the slot.
#[tauri::command]
fn import_save(app: State<App>, profile: String, path: String) -> R<u32> {
    app.refuse_if_running(&profile)?;
    let p = profile::get(&app.layout, &profile)?;
    let game = Game::parse(&p.game).ok_or("That game is not known.")?;
    saves::import(&app.layout.profile(&profile).join("saves"), Path::new(path.trim()), game)
}

/// Copies a save out of the profile.
#[tauri::command]
fn export_save(app: State<App>, profile: String, slot: u32, path: String) -> R<()> {
    saves::export(&profile_dir(&app, &profile)?.join("saves"), slot, Path::new(path.trim()))
}

/// Whether saves can be edited (Settings, off until turned on).
#[tauri::command]
fn get_save_editor(app: State<App>) -> bool {
    app.settings().save_editor
}

#[tauri::command]
fn set_save_editor(app: State<App>, on: bool) -> R<()> {
    let mut s = app.settings.lock().unwrap();
    s.save_editor = on;
    s.save(&app.layout.settings_file())
        .map_err(|e| format!("Could not save the settings: {e}"))
}

#[derive(Serialize)]
struct EditOpen {
    view: save_edit::View,
    lists: gamedata::Lists,
}

/// The game data a profile plays with: its ROM and its enabled mods.
fn game_data(app: &App, p: &profile::Profile) -> R<gamedata::GameData> {
    let game = Game::parse(&p.game).ok_or("That game is not known.")?;
    let code = rom::code_for(&p.game, &p.language).ok_or("eidos does not play that language.")?;
    let roms = app.settings().roms;
    let entry = rom::with_code(&roms, &code).ok_or_else(|| {
        format!("The save editor requires a ROM of {}. Add one in Settings > ROMs.", rom::describe(&code))
    })?;
    let dir = app.layout.profile(&p.name);
    let layers = gamedata::layers(&dir, &dir.join("saves"), game.id());
    gamedata::GameData::open(&entry.path, layers, mods::lang_code(&p.language))
}

/// Opens a save in the editor (save_edit.rs). Nothing is written until
/// `edit_save`. `clock` is the player's time zone, in minutes ahead of UTC.
#[tauri::command]
async fn edit_open(app: State<'_, App>, profile: String, slot: u32, clock: i32) -> R<EditOpen> {
    if !app.settings().save_editor {
        return Err("The save editor is disabled. Enable it in Settings.".into());
    }
    app.refuse_if_running(&profile)?;
    let p = profile::get(&app.layout, &profile)?;
    let saves = app.layout.profile(&profile).join("saves");
    if !saves::list(&saves).iter().any(|s| s.slot == slot) {
        return Err(format!("Slot {slot} has no save."));
    }
    let data = Arc::new(game_data(&app, &p)?);
    let mut session = save_edit::Session::open(&saves, &saves::slot_path(&saves, slot), data)?;
    session.set_clock(clock);
    let out = EditOpen { view: session.view(), lists: session.data.lists() };
    *app.editor.lock().unwrap() = Some((profile, session));
    Ok(out)
}

/// Runs something on the open save.
fn with_editor<T>(app: &App, f: impl FnOnce(&mut save_edit::Session) -> R<T>) -> R<T> {
    let mut e = app.editor.lock().unwrap();
    f(&mut e.as_mut().ok_or("No save is open in the editor.")?.1)
}

/// Makes one change in memory and returns the save as it is then.
#[tauri::command]
async fn edit_change(app: State<'_, App>, change: save_edit::Change) -> R<save_edit::View> {
    with_editor(&app, |s| {
        s.change(&change)?;
        Ok(s.view())
    })
}

#[tauri::command]
async fn edit_mon(app: State<'_, App>, at: save_edit::Place) -> R<Option<save_edit::MonView>> {
    with_editor(&app, |s| s.mon_view(at))
}

#[tauri::command]
async fn edit_dex(app: State<'_, App>) -> R<save_edit::DexView> {
    with_editor(&app, |s| Ok(s.dex()))
}

#[tauri::command]
async fn edit_dex_detail(app: State<'_, App>, species: u16) -> R<save_edit::DexDetail> {
    with_editor(&app, |s| s.dex_detail(species))
}

/// Writes the edits: a backup first, then the save. The game must not run
/// with the profile.
#[tauri::command]
async fn edit_save(app: State<'_, App>) -> R<save_edit::View> {
    let profile = app.editor.lock().unwrap().as_ref().map(|e| e.0.clone());
    app.refuse_if_running(&profile.unwrap_or_default())?;
    with_editor(&app, |s| {
        s.save()?;
        Ok(s.view())
    })
}

/// Closes the save; edits not saved are gone (the page asks first).
#[tauri::command]
fn edit_close(app: State<App>) {
    *app.editor.lock().unwrap() = None;
}

/// A picture of the open save's game data: `icon` and `front` of a species,
/// `item` of an item. None when the ROM and the mods have none.
#[tauri::command]
async fn edit_art(
    app: State<'_, App>,
    kind: String,
    id: u16,
    form: u8,
    female: bool,
    shiny: bool,
    egg: bool,
) -> R<Option<Vec<u8>>> {
    let data = with_editor(&app, |s| Ok(s.data.clone()))?;
    let img = match kind.as_str() {
        "icon" => data.icon(id, form, female, egg),
        "front" => data.front(id, form, female, shiny, egg).map(|i| square_crop(&i)),
        _ => data.item_icon(id).map(|i| centre(&i)),
    };
    Ok(img.filter(|i| i.width > 0).map(|i| nds::image::encode_png(&i)))
}

/// A species' battle sprite from a ROM of the game, cut to the square
/// around the Pokemon so it fills the card's frame. None without a ROM.
#[tauri::command]
async fn species_art(app: State<'_, App>, species: u16, game: String) -> R<Option<Vec<u8>>> {
    let game = Game::parse(&game).ok_or("That game is not known.")?;
    Ok(from_rom(&app, game, |rom| nds::sprite::battle_front(rom, species))
        .map(|i| nds::image::encode_png(&square_crop(&i))))
}

/// An item's bag icon from any ROM in the library (a mod's icon). None
/// without a ROM.
#[tauri::command]
async fn item_art(app: State<'_, App>, item: u16) -> R<Option<Vec<u8>>> {
    Ok(game::GAMES
        .into_iter()
        .find_map(|g| from_rom(&app, g, |rom| nds::item::item_icon(rom, item)))
        .map(|i| nds::image::encode_png(&centre(&i))))
}

#[derive(Serialize)]
struct BadgeArt {
    /// The eight badges, in award order, as PNG.
    badges: Vec<Vec<u8>>,
    /// The empty slot of each badge, as PNG.
    outlines: Vec<Vec<u8>>,
}

/// The badges and their empty slots from the badge case of a ROM of the
/// game. None without one.
#[tauri::command]
async fn badge_art(app: State<'_, App>, game: String) -> R<Option<BadgeArt>> {
    let game = Game::parse(&game).ok_or("That game is not known.")?;
    let read = if game.sequel() { sequel::badge_art } else { nds::badges::badge_art };
    let png = |v: &[nds::image::Rgba]| v.iter().map(nds::image::encode_png).collect();
    Ok(roms_of(&app, game, None)
        .iter()
        .filter_map(|p| nds::rom::Rom::open(p).ok())
        .find_map(|rom| read(&rom).ok())
        .map(|art| BadgeArt { badges: png(&art.badges), outlines: png(&art.outlines) }))
}

/// The player's trainer picture from a ROM of the game, cut to the figure.
/// None without one.
#[tauri::command]
async fn player_art(app: State<'_, App>, game: String, female: bool) -> R<Option<Vec<u8>>> {
    let game = Game::parse(&game).ok_or("That game is not known.")?;
    Ok(from_rom(&app, game, |rom| {
        if game.sequel() {
            sequel::trainer_front(rom, if female { sequel::ROSA } else { sequel::NATE })
        } else {
            nds::sprite::trainer_front(rom, if female { nds::sprite::PLAYER_FEMALE } else { nds::sprite::PLAYER_MALE })
        }
    })
    .map(|i| nds::image::encode_png(&tight_crop(&i))))
}

/// The picture cut to its opaque pixels (the whole picture when empty).
fn tight_crop(img: &nds::image::Rgba) -> nds::image::Rgba {
    let (w, h) = (img.width, img.height);
    let opaque = |x: usize, y: usize| img.pixels[(y * w + x) * 4 + 3] > 0;
    let (mut x0, mut y0, mut x1, mut y1) = (w, h, 0, 0);
    for y in 0..h {
        for x in 0..w {
            if opaque(x, y) {
                x0 = x0.min(x);
                y0 = y0.min(y);
                x1 = x1.max(x + 1);
                y1 = y1.max(y + 1);
            }
        }
    }
    if x1 <= x0 {
        return img.clone();
    }
    let cw = x1 - x0;
    let mut out = nds::image::Rgba::new(cw, y1 - y0);
    for y in y0..y1 {
        let s = (y * w + x0) * 4;
        let d = (y - y0) * cw * 4;
        out.pixels[d..d + cw * 4].copy_from_slice(&img.pixels[s..s + cw * 4]);
    }
    out
}

/// The smallest square around the picture's opaque pixels, the picture
/// centred in it (at least 8x8; the whole picture when it is empty).
fn square_crop(img: &nds::image::Rgba) -> nds::image::Rgba {
    let w = img.width;
    let Some((x0, y0, x1, y1)) = opaque_box(img) else {
        return img.clone();
    };
    let side = (x1 - x0).max(y1 - y0).max(8);
    let mut out = nds::image::Rgba::new(side, side);
    let (dx, dy) = ((side - (x1 - x0)) / 2, (side - (y1 - y0)) / 2);
    for y in y0..y1 {
        for x in x0..x1 {
            let s = (y * w + x) * 4;
            let d = ((y - y0 + dy) * side + (x - x0 + dx)) * 4;
            out.pixels[d..d + 4].copy_from_slice(&img.pixels[s..s + 4]);
        }
    }
    out
}

/// The box around a picture's opaque pixels (x0, y0, x1, y1, ends
/// exclusive); None when it has none.
fn opaque_box(img: &nds::image::Rgba) -> Option<(usize, usize, usize, usize)> {
    let (w, h) = (img.width, img.height);
    let (mut x0, mut y0, mut x1, mut y1) = (w, h, 0, 0);
    for y in 0..h {
        for x in 0..w {
            if img.pixels[(y * w + x) * 4 + 3] > 0 {
                x0 = x0.min(x);
                y0 = y0.min(y);
                x1 = x1.max(x + 1);
                y1 = y1.max(y + 1);
            }
        }
    }
    (x1 > x0).then_some((x0, y0, x1, y1))
}

/// The picture moved to the middle of its own canvas, the size kept: the
/// bag icons are drawn off centre in their 32x32 cells, and cropping them
/// instead would show small items as large as big ones.
fn centre(img: &nds::image::Rgba) -> nds::image::Rgba {
    let (w, h) = (img.width, img.height);
    let Some((x0, y0, x1, y1)) = opaque_box(img) else {
        return img.clone();
    };
    let (dx, dy) = ((w - (x1 - x0)) / 2, (h - (y1 - y0)) / 2);
    let mut out = nds::image::Rgba::new(w, h);
    for y in y0..y1 {
        for x in x0..x1 {
            let s = (y * w + x) * 4;
            let d = ((y - y0 + dy) * w + (x - x0 + dx)) * 4;
            out.pixels[d..d + 4].copy_from_slice(&img.pixels[s..s + 4]);
        }
    }
    out
}

/// The library, each file read again if it changed since.
#[tauri::command]
async fn rom_library(app: State<'_, App>) -> R<Vec<rom::View>> {
    let old = app.settings().roms;
    let fresh: Vec<rom::Entry> =
        old.iter().map(|e| rom::refresh(e).unwrap_or_else(|| e.clone())).collect();
    let mut s = app.settings.lock().unwrap();
    if fresh != old && s.roms == old {
        s.roms = fresh;
        save_roms(&app, &s)?;
    }
    Ok(rom_views(&app, &s))
}

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
struct RomsAdded {
    library: Vec<rom::View>,
    added: u32,
    /// Files not added, each "name: why".
    refused: Vec<String>,
}

/// Adds files, or the `.nds` files of folders, to the library.  A file
/// already in it, or the same dump at another place, is not added twice.
#[tauri::command]
async fn add_roms(app: State<'_, App>, paths: Vec<String>) -> R<RomsAdded> {
    let have = app.settings().roms;
    let mut new: Vec<rom::Entry> = Vec::new();
    let mut refused = Vec::new();
    for p in paths.iter().flat_map(|p| rom::files(Path::new(p.trim()))) {
        let name = p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
        if have.iter().chain(new.iter()).any(|e| e.path == p) {
            continue;
        }
        match rom::read(&p) {
            Ok(e) if have.iter().chain(new.iter()).any(|o| o.sha1 == e.sha1 && o.path.is_file()) => {
                refused.push(format!("{name}: the same dump is already in the list"))
            }
            Ok(e) => new.push(e),
            Err(why) => refused.push(format!("{name}: {why}")),
        }
    }
    let mut s = app.settings.lock().unwrap();
    let added = new.len() as u32;
    // a file found again where a missing one was takes its place
    for e in new {
        match s.roms.iter().position(|o| o.sha1 == e.sha1 && !o.path.is_file()) {
            Some(i) => s.roms[i] = e,
            None => s.roms.push(e),
        }
    }
    save_roms(&app, &s)?;
    Ok(RomsAdded { library: rom_views(&app, &s), added, refused })
}

/// Takes a file out of the library (the file itself stays).
#[tauri::command]
fn remove_rom(app: State<App>, path: String) -> R<Vec<rom::View>> {
    let mut s = app.settings.lock().unwrap();
    s.roms.retain(|e| e.path != Path::new(&path));
    save_roms(&app, &s)?;
    Ok(rom_views(&app, &s))
}

/// A missing file found at `to`: it takes the old one's place in the list.
#[tauri::command]
async fn locate_rom(app: State<'_, App>, path: String, to: String) -> R<Vec<rom::View>> {
    let e = rom::read(Path::new(to.trim()))?;
    let mut s = app.settings.lock().unwrap();
    match s.roms.iter().position(|o| o.path == Path::new(&path)) {
        Some(i) => s.roms[i] = e,
        None => s.roms.push(e),
    }
    save_roms(&app, &s)?;
    Ok(rom_views(&app, &s))
}

#[tauri::command]
fn get_settings(app: State<App>) -> SettingsView {
    view(&app.settings())
}

/// Saves the settings. `token` of None keeps the saved one; an empty string
/// clears it.
#[tauri::command]
fn save_settings(
    app: State<App>,
    repo: String,
    token: Option<String>,
    index_url: String,
    local_build: Option<String>,
) -> R<SettingsView> {
    let mut s = app.settings.lock().unwrap();
    // Only what changed is checked: a folder that is gone since does not keep
    // the other fields from being saved.  Nothing is saved after a mistake.
    let repo = match repo.trim() {
        "" => settings::DEFAULT_REPO.to_string(),
        same if same == s.repo => same.to_string(),
        new => settings::repo_name(new)?,
    };
    let index_url = match index_url.trim() {
        same if same == s.index_url => same.to_string(),
        new => settings::index_address(new)?,
    };
    let local_build = local_build
        .map(|p| p.trim().to_string())
        .filter(|p| !p.is_empty())
        .map(PathBuf::from);
    if let Some(dir) = local_build.as_deref().filter(|_| local_build != s.local_build) {
        if !dir.is_dir() {
            return Err(format!("Local build: there is no folder {}.", dir.display()));
        }
        if versions::find_exe(dir).is_none() {
            return Err(format!("Local build: there is no eidos in {}.", dir.display()));
        }
    }
    s.repo = repo;
    if let Some(t) = token {
        s.token = t.trim().to_string();
    }
    s.index_url = index_url;
    s.local_build = local_build;
    s.save(&app.layout.settings_file())
        .map_err(|e| format!("Could not save the settings: {e}"))?;
    Ok(view(&s))
}

/// Whether the launcher updates itself when it starts.
#[tauri::command]
fn get_auto_update(app: State<App>) -> bool {
    app.settings().auto_update
}

#[tauri::command]
fn get_pre_releases(app: State<App>) -> bool {
    app.settings().pre_releases
}

#[tauri::command]
fn set_pre_releases(app: State<App>, on: bool) -> R<()> {
    let mut s = app.settings.lock().unwrap();
    s.pre_releases = on;
    s.save(&app.layout.settings_file())
        .map_err(|e| format!("Could not save the settings: {e}"))
}

#[tauri::command]
fn set_auto_update(app: State<App>, on: bool) -> R<()> {
    let mut s = app.settings.lock().unwrap();
    s.auto_update = on;
    s.save(&app.layout.settings_file())
        .map_err(|e| format!("Could not save the settings: {e}"))
}

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
struct SpeechView {
    /// Settings shows the switch: a screen reader runs, or it was used before.
    shown: bool,
    /// The switch: the game speaks through the screen reader.
    on: bool,
    /// The speech library was found.
    library: bool,
    /// Its name on this system, and the folder to put it in.
    file: &'static str,
    folder: String,
}

#[tauri::command(async)]
fn get_speech(app: State<App>) -> SpeechView {
    let s = app.settings();
    // (the newest version's folder counts too: the game looks there itself)
    let (exe, inside) = versions::resolve(&app.layout, s.local_build.as_deref(), profile::LATEST)
        .map(|v| (v.exe, speech::inside(&v.id)))
        .unwrap_or_default();
    SpeechView {
        shown: s.speech || s.speech_chosen || speech::screen_reader(),
        on: s.speech,
        library: inside || speech::library(&app.layout, &exe).is_some(),
        file: speech::PRISM_FILE,
        folder: app.layout.root.to_string_lossy().into_owned(),
    }
}

#[tauri::command]
fn set_speech(app: State<App>, on: bool) -> R<()> {
    let mut s = app.settings.lock().unwrap();
    s.speech = on;
    s.speech_chosen = true;
    s.save(&app.layout.settings_file())
        .map_err(|e| format!("Could not save the settings: {e}"))
}

/// Whether the page moves the focus for a screen reader: the switch is on, or
/// one runs.
#[tauri::command(async)]
fn speech_wanted(app: State<App>) -> bool {
    app.settings().speech || speech::screen_reader()
}

/// Whether the Play page shows the line that leads to the speech switch: a
/// screen reader runs, the switch is off and the line was not put away.
#[tauri::command(async)]
fn speech_hint(app: State<App>) -> bool {
    let s = app.settings();
    !s.speech && !s.speech_hint_done && speech::screen_reader()
}

#[tauri::command]
fn dismiss_speech_hint(app: State<App>) -> R<()> {
    let mut s = app.settings.lock().unwrap();
    s.speech_hint_done = true;
    s.save(&app.layout.settings_file())
        .map_err(|e| format!("Could not save the settings: {e}"))
}

/// The invite code that arrived before the page was ready, once.
#[tauri::command]
fn take_pending_join(app: State<App>) -> Option<String> {
    app.pending_join.lock().unwrap().take()
}

/// Takes the invite links among some arguments or URLs: remembers the last
/// one, tells the page, and brings the window up.
fn handle_urls<'a>(handle: &tauri::AppHandle, urls: impl IntoIterator<Item = &'a str>) {
    let Some(code) = urls.into_iter().find_map(launch::parse_invite) else {
        return;
    };
    if let Some(app) = handle.try_state::<App>() {
        *app.pending_join.lock().unwrap() = Some(code.clone());
    }
    let _ = handle.emit("invite", code);
    show_window(handle);
}

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tauri::Builder::default()
        // First: a second start (an invite link click) reaches this one.
        .plugin(tauri_plugin_single_instance::init(|handle, argv, _cwd| {
            let wanted = shortcut::wanted(&argv);
            let Some(name) = wanted else {
                handle_urls(handle, argv.iter().map(String::as_str));
                show_window(handle);
                return;
            };
            if let Some(app) = handle.try_state::<App>() {
                match start(&app, handle.clone(), &name, None, None, false) {
                    Ok(_) => {
                        let _ = handle.emit("running-changed", ());
                    }
                    Err(why) => {
                        show_window(handle);
                        let _ = handle.emit("start-failed", why);
                    }
                }
            }
        }))
        .plugin(tauri_plugin_dialog::init())
        .plugin(tauri_plugin_deep_link::init())
        // The launcher's own updates (docs/launcher.md, "Updates").
        .plugin(tauri_plugin_updater::Builder::new().build())
        .plugin(tauri_plugin_process::init())
        .setup(|app| {
            let layout = Layout::system().ok_or("The user folder cannot be found.")?;
            let mut settings = Settings::load(&layout.settings_file());
            // the Black and White ROMs of an older launcher join the library
            let old = settings.take_old_roms();
            if !old.is_empty() {
                for p in old {
                    if let Ok(e) = rom::read(&p) {
                        settings.roms.push(e);
                    }
                }
                let _ = settings.save(&layout.settings_file());
            }
            profile::ensure_default(&layout)?;
            app.manage(App {
                layout,
                settings: Mutex::new(settings),
                running: Arc::new(Mutex::new(HashMap::new())),
                pending_join: Mutex::new(None),
                editor: Mutex::new(None),
            });
            // Game controllers move the page's focus (#31).
            #[cfg(desktop)]
            pad::start(app.handle().clone());
            // The first start through an invite link has it in its arguments.
            let args: Vec<String> = std::env::args().collect();
            handle_urls(app.handle(), args.iter().map(String::as_str));
            // The window is hidden until here (tauri.conf.json): a start from
            // a desktop shortcut runs the game alone.
            match shortcut::wanted(&args) {
                None => show_window(app.handle()),
                Some(name) => {
                    let handle = app.handle().clone();
                    let state = app.state::<App>();
                    if let Err(why) = start(&state, handle.clone(), &name, None, None, true) {
                        tell_and_exit(&handle, why);
                    }
                }
            }
            let handle = app.handle().clone();
            app.deep_link().on_open_url(move |event| {
                let urls: Vec<String> = event.urls().iter().map(|u| u.to_string()).collect();
                handle_urls(&handle, urls.iter().map(String::as_str));
            });
            // The installer registers eidos:// links; a build run in place
            // registers them itself.
            #[cfg(any(windows, target_os = "linux"))]
            if cfg!(debug_assertions) {
                let _ = app.deep_link().register_all();
            }
            Ok(())
        })
        .invoke_handler(tauri::generate_handler![
            overview,
            create_profile,
            set_profile_layout,
            create_shortcut,
            rename_profile,
            duplicate_profile,
            delete_profile,
            set_profile_version,
            set_profile_data_root,
            rom_library,
            cover_art,
            logo_art,
            title_art,
            saves,
            import_save,
            export_save,
            set_current_save,
            get_save_editor,
            set_save_editor,
            edit_open,
            edit_change,
            edit_mon,
            edit_dex,
            edit_dex_detail,
            edit_save,
            edit_close,
            edit_art,
            species_art,
            item_art,
            badge_art,
            player_art,
            get_auto_update,
            set_auto_update,
            get_pre_releases,
            set_pre_releases,
            get_speech,
            set_speech,
            speech_wanted,
            speech_hint,
            dismiss_speech_hint,
            set_profile_language,
            set_profile_game,
            add_roms,
            remove_rom,
            locate_rom,
            move_profile_data,
            list_remote,
            install_version,
            remove_version,
            play,
            mods_list,
            mod_help,
            mods_set_enabled,
            mods_remove,
            mods_inspect,
            mods_add,
            catalog_list,
            catalog_install,
            open_folder,
            get_settings,
            save_settings,
            take_pending_join,
            old_saves_pending,
            import_old_saves,
            tidy_saves,
        ])
        .run(tauri::generate_context!())
        .expect("the launcher could not start");
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn square_crop_centres_the_picture() {
        let mut img = nds::image::Rgba::new(96, 96);
        // a 10x4 block at (40, 50)
        for y in 50..54 {
            for x in 40..50 {
                img.pixels[(y * 96 + x) * 4 + 3] = 255;
            }
        }
        let out = square_crop(&img);
        assert_eq!((out.width, out.height), (10, 10));
        assert_eq!(out.pixels[(3 * 10) * 4 + 3], 255);
        assert_eq!(out.pixels[(2 * 10) * 4 + 3], 0);
        let empty = nds::image::Rgba::new(96, 96);
        assert_eq!(square_crop(&empty).width, 96);
    }

    #[test]
    fn centre_keeps_the_size_and_centres() {
        let mut img = nds::image::Rgba::new(32, 32);
        // a 4x2 block in the top left corner
        for y in 0..2 {
            for x in 0..4 {
                img.pixels[(y * 32 + x) * 4 + 3] = 255;
            }
        }
        let out = centre(&img);
        assert_eq!((out.width, out.height), (32, 32));
        assert_eq!(out.pixels[(15 * 32 + 14) * 4 + 3], 255);
        assert_eq!(out.pixels[(16 * 32 + 17) * 4 + 3], 255);
        assert_eq!(out.pixels[(14 * 32 + 14) * 4 + 3], 0);
        assert_eq!(out.pixels[3], 0);
    }

    /// Writes the official mods' item icons as item_art draws them, for the
    /// browser preview: NDS_ROM a Black or White ROM, EIDOS_MOCK_OUT the
    /// output folder (public/mock).
    #[test]
    fn preview_items() {
        let (Some(rom), Some(out)) = (std::env::var_os("NDS_ROM"), std::env::var_os("EIDOS_MOCK_OUT"))
        else {
            return;
        };
        let rom = nds::rom::Rom::open(Path::new(&rom)).unwrap();
        for item in [4u16, 216, 267, 280, 590, 428] {
            let img = nds::item::item_icon(&rom, item).unwrap();
            std::fs::write(
                PathBuf::from(&out).join(format!("item_{item}.png")),
                nds::image::encode_png(&centre(&img)),
            )
            .unwrap();
        }
    }

    /// Writes what the Home page shows for a real saves folder, for the
    /// browser preview (npm run dev): EIDOS_SAVES the folder, NDS_ROM a
    /// Black or White ROM, EIDOS_MOCK_OUT the output folder (public/mock).
    #[test]
    fn preview_data() {
        let (Some(saves_dir), Some(rom), Some(out)) = (
            std::env::var_os("EIDOS_SAVES"),
            std::env::var_os("NDS_ROM"),
            std::env::var_os("EIDOS_MOCK_OUT"),
        ) else {
            return;
        };
        let out = PathBuf::from(out);
        let rom = nds::rom::Rom::open(Path::new(&rom)).unwrap();
        let names = nds::place::place_names(&rom).unwrap();
        let mut list = saves::list(Path::new(&saves_dir));
        for s in &mut list {
            s.place = names.get(s.zone as usize).cloned().unwrap_or_default();
            for m in &s.party {
                let img = nds::sprite::battle_front(&rom, m.species).unwrap();
                std::fs::write(
                    out.join(format!("{}.png", m.species)),
                    nds::image::encode_png(&square_crop(&img)),
                )
                .unwrap();
            }
        }
        for (f, g) in [(0, nds::sprite::PLAYER_MALE), (1, nds::sprite::PLAYER_FEMALE)] {
            let img = nds::sprite::trainer_front(&rom, g).unwrap();
            std::fs::write(out.join(format!("player_{f}.png")), nds::image::encode_png(&tight_crop(&img))).unwrap();
        }
        std::fs::write(
            out.join("saves.json"),
            serde_json::to_string_pretty(&list).unwrap(),
        )
        .unwrap();
    }
}
