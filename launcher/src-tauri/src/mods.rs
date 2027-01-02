//! A profile's mods: the folders in `mods/`. A disabled mod waits in
//! `mods-disabled/` beside it, so eidos never sees it.

use std::fs;
use std::path::{Path, PathBuf};

use eidos_mod::manifest::{Manifest, MANIFEST};
use eidos_mod::package;
use serde::Serialize;

use crate::game::Game;
use crate::profile::copy_dir;

const ON: &str = "mods";
const OFF: &str = "mods-disabled";
/// A mod's own help page, shown on the Help page.
const HELP: &str = "help.md";
/// The most of it that is read.
const HELP_MAX: u64 = 256 * 1024;

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ModInfo {
    /// The folder name; it identifies the mod in the profile.
    pub folder: String,
    pub name: String,
    pub order: i32,
    pub enabled: bool,
    pub has_manifest: bool,
    /// The katalogos mod it was installed as, and its version.
    pub catalog_id: Option<String>,
    pub version: Option<String>,
    pub icon: Option<crate::catalog::UiIcon>,
    /// The games the mod works on: `black`, `white` or both. Empty when its
    /// `game` line names neither. eidos does not load a mod made for the
    /// other game.
    pub games: Vec<String>,
    /// The oldest eidos the mod works on (its `eidos` line, `0.2.8`), "" for
    /// none. An older eidos (0.2.8 on) does not load it.
    pub eidos: String,
    /// The games it takes files from (its `uses` line), a group for each word:
    /// any game of a group will do.
    pub uses: Vec<Vec<String>>,
    /// The games of the first such group the player has no ROM of; empty when
    /// nothing is missing. eidos does not load the mod without one.
    pub lacks: Vec<String>,
    /// The mod brings a help page (`help.md`).
    pub help: bool,
    /// It adds Pokemon or moves: a save that holds them needs it.
    pub adds: bool,
}

/// A manifest's `eidos` line, as eidos reads it (sdk/vfs.c): three numbers
/// `X.Y.Z`; anything else, or no line, is "" (no minimum). The last line counts.
fn eidos_of(manifest: &str) -> String {
    let mut out = String::new();
    for line in manifest.lines() {
        let line = line.split('#').next().unwrap_or("");
        let Some((key, value)) = line.split_once('=') else {
            continue;
        };
        if key.trim() != "eidos" {
            continue;
        }
        let v = value.trim();
        let parts: Vec<&str> = v.split('.').collect();
        out = if parts.len() == 3 && parts.iter().all(|p| !p.is_empty() && p.bytes().all(|b| b.is_ascii_digit())) {
            v.to_string()
        } else {
            String::new()
        };
    }
    out
}

/// One game of a manifest's `game` or `games` line: its name in any case, or
/// a game code by its third letter alone (IRBO, IRBF: Black; IRAO: White), so
/// a mod made with one language's cartridge works on the others.
fn game_named(v: &str) -> Option<&'static str> {
    let code = v.as_bytes();
    let letter = if code.len() == 4 && v.starts_with("ir") { code[2] } else { 0 };
    match v {
        _ if v == "black" || letter == b'b' => Some("black"),
        _ if v == "white" || letter == b'a' => Some("white"),
        _ if v == "black2" || letter == b'e' => Some("black2"),
        _ if v == "white2" || letter == b'd' => Some("white2"),
        _ => None,
    }
}

/// The games a manifest names, as eidos reads it (sdk/vfs.c, read_manifest).
/// Its `games` line is a list with blanks or commas between, and a name
/// nobody knows is passed over. The older `game` line has one, and counts
/// when there is no `games` line. Neither line or an empty `game`: Black and
/// White. The last line of a kind counts.
fn games_of(manifest: &str) -> Vec<String> {
    let mut one = vec!["black".to_string(), "white".to_string()];
    let mut list = None;
    for line in manifest.lines() {
        let line = line.split('#').next().unwrap_or("");
        let Some((key, value)) = line.split_once('=') else {
            continue;
        };
        let v = value.trim().to_ascii_lowercase();
        match key.trim() {
            "game" if v.is_empty() => one = vec!["black".to_string(), "white".to_string()],
            "game" => one = game_named(&v).map(str::to_string).into_iter().collect(),
            "games" if !v.is_empty() => {
                let mut games: Vec<String> = Vec::new();
                for g in v.split(|c: char| c == ',' || c.is_whitespace()).filter_map(game_named) {
                    if !games.iter().any(|k| k == g) {
                        games.push(g.to_string());
                    }
                }
                list = Some(games);
            }
            _ => {}
        }
    }
    list.unwrap_or(one)
}

/// The games a manifest's `uses` line takes files from, as eidos reads it
/// (sdk/vfs_borrow.c): `bw` and `bw2` for either game of a pair, or a game.
fn uses_of(manifest: &str) -> Vec<Vec<String>> {
    let mut uses = Vec::new();
    for line in manifest.lines() {
        let line = line.split('#').next().unwrap_or("");
        let Some((key, value)) = line.split_once('=') else {
            continue;
        };
        if key.trim() != "uses" {
            continue;
        }
        let v = value.to_ascii_lowercase();
        uses = v
            .split(|c: char| c == ',' || c.is_whitespace())
            .filter_map(|w| match w {
                "bw" => Some(vec!["black".to_string(), "white".to_string()]),
                "bw2" => Some(vec!["black2".to_string(), "white2".to_string()]),
                _ => game_named(w).map(|g| vec![g.to_string()]),
            })
            .collect();
    }
    uses
}

/// What the mod lacks when the player plays `game` and has ROMs of `have`.
pub fn lacks(uses: &[Vec<String>], game: &str, have: &[&str]) -> Vec<String> {
    uses.iter()
        .find(|group| !group.iter().any(|g| g == game || have.contains(&g.as_str())))
        .cloned()
        .unwrap_or_default()
}

/// What a `.bw` package holds, for the confirmation before adding it.
#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct PackageInfo {
    pub name: String,
    pub files: usize,
    pub bytes: u64,
}

/// The game's language as a mod's files name it (eidos sdk/mod_strings.c,
/// bw_mod_lang_code), for a profile's language: "fr", "de", "it" or "es";
/// anything else is "en" (eidos plays a Japanese cartridge's text as
/// English for now).
pub fn lang_code(language: &str) -> &'static str {
    match language {
        "fr" => "fr",
        "de" => "de",
        "it" => "it",
        "es" => "es",
        _ => "en",
    }
}

/// A manifest's `<key>.<lang>` line (`name.fr`), as eidos reads it
/// (sdk/mod_manifest.c): the last one that is not empty counts; None for
/// none.
fn local_of(manifest: &str, key: &str, lang: &str) -> Option<String> {
    let want = format!("{key}.{lang}");
    let mut out = None;
    for line in manifest.lines() {
        let line = line.split('#').next().unwrap_or("");
        let Some((k, v)) = line.split_once('=') else {
            continue;
        };
        if k.trim() == want && !v.trim().is_empty() {
            out = Some(v.trim().to_string());
        }
    }
    out
}

fn read_info(dir: &Path, enabled: bool, lang: &str) -> ModInfo {
    let folder = dir
        .file_name()
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_default();
    let text = fs::read_to_string(dir.join(MANIFEST)).ok();
    let m = Manifest::parse(text.as_deref().unwrap_or(""), &folder);
    let installed = crate::catalog::installed(dir);
    ModInfo {
        folder,
        name: local_of(text.as_deref().unwrap_or(""), "name", lang).unwrap_or(m.name),
        order: m.order,
        enabled,
        has_manifest: text.is_some(),
        icon: m.icon.as_ref().and_then(|i| crate::catalog::UiIcon::from_manifest(i, dir)),
        catalog_id: installed.as_ref().map(|i| i.id.clone()),
        version: installed.map(|i| i.version).or_else(|| (!m.version.is_empty()).then(|| m.version.clone())),
        games: games_of(text.as_deref().unwrap_or("")),
        eidos: eidos_of(text.as_deref().unwrap_or("")),
        uses: uses_of(text.as_deref().unwrap_or("")),
        lacks: Vec::new(),
        help: dir.join(HELP).is_file(),
        adds: [Game::Black, Game::Black2].into_iter().any(|g| crate::gamedata::Added::of(dir, g).any()),
    }
}

fn subdirs(dir: &Path) -> Vec<PathBuf> {
    let Ok(rd) = fs::read_dir(dir) else {
        return Vec::new();
    };
    rd.flatten()
        .filter(|e| e.file_type().is_ok_and(|t| t.is_dir()))
        .map(|e| e.path())
        .collect()
}

/// Every mod of the profile, enabled ones first, then by name.
#[cfg(test)]
pub fn list(profile_dir: &Path) -> Vec<ModInfo> {
    list_in(profile_dir, "")
}

/// Every mod of the profile, each named in the profile's language (its
/// manifest's `name.<lang>`, else `name`), enabled ones first, then by name.
pub fn list_in(profile_dir: &Path, language: &str) -> Vec<ModInfo> {
    let lang = lang_code(language);
    let mut out: Vec<ModInfo> = subdirs(&profile_dir.join(ON))
        .iter()
        .map(|d| read_info(d, true, lang))
        .chain(
            subdirs(&profile_dir.join(OFF))
                .iter()
                .map(|d| read_info(d, false, lang)),
        )
        .collect();
    out.sort_by_key(|m| (!m.enabled, m.name.to_lowercase()));
    out
}

/// A mod folder name must be one plain path component.
fn check_folder(folder: &str) -> Result<(), String> {
    let ok = !folder.is_empty()
        && folder != "."
        && folder != ".."
        && !folder.contains(['/', '\\', ':'])
        && !folder.chars().any(|c| c.is_control());
    ok.then_some(()).ok_or_else(|| "That is not a mod folder name.".to_string())
}

/// A mod's help page, Markdown.
pub fn help(profile_dir: &Path, folder: &str) -> Result<String, String> {
    use std::io::Read;
    check_folder(folder)?;
    let file = [ON, OFF]
        .iter()
        .map(|d| profile_dir.join(d).join(folder).join(HELP))
        .find(|f| f.is_file())
        .ok_or("The mod has no help page.")?;
    let mut bytes = Vec::new();
    fs::File::open(&file)
        .and_then(|f| f.take(HELP_MAX).read_to_end(&mut bytes))
        .map_err(|e| format!("Could not read {}: {e}", file.display()))?;
    Ok(String::from_utf8_lossy(&bytes).into_owned())
}

pub fn set_enabled(profile_dir: &Path, folder: &str, enabled: bool) -> Result<(), String> {
    check_folder(folder)?;
    let (from, to) = if enabled { (OFF, ON) } else { (ON, OFF) };
    let src = profile_dir.join(from).join(folder);
    if !src.is_dir() {
        return Err(format!("The mod {folder} is not {}.", if enabled { "disabled" } else { "enabled" }));
    }
    let dst = profile_dir.join(to).join(folder);
    if dst.exists() {
        return Err(format!("A mod folder named {folder} is already there."));
    }
    fs::create_dir_all(profile_dir.join(to)).map_err(|e| e.to_string())?;
    fs::rename(src, dst).map_err(|e| e.to_string())
}

pub fn remove(profile_dir: &Path, folder: &str) -> Result<(), String> {
    check_folder(folder)?;
    for sub in [ON, OFF] {
        let dir = profile_dir.join(sub).join(folder);
        if dir.is_dir() {
            return fs::remove_dir_all(dir).map_err(|e| e.to_string());
        }
    }
    Err(format!("There is no mod named {folder}."))
}

fn taken(profile_dir: &Path, folder: &str) -> bool {
    [ON, OFF]
        .iter()
        .any(|s| profile_dir.join(s).join(folder).exists())
}

/// A folder name made from a mod's name.
fn folder_name(name: &str) -> String {
    let s: String = name
        .trim()
        .chars()
        .map(|c| if c.is_control() || "\\/:*?\"<>|".contains(c) { '_' } else { c })
        .collect();
    let s = s.trim_matches(['.', ' ']).to_string();
    if s.is_empty() {
        "mod".into()
    } else {
        s.chars().take(60).collect()
    }
}

/// Why a package is refused; a file that is no package has one plain sentence.
fn refusal(e: impl ToString) -> String {
    let e = e.to_string();
    if e.contains("not a .bw package") {
        return "Not a mod file (.bw).".into();
    }
    e
}

/// Reads a `.bw` file with the package limits, without unpacking.
pub fn inspect_package(bw: &Path) -> Result<PackageInfo, String> {
    let info = package::inspect(bw).map_err(refusal)?;
    Ok(PackageInfo {
        name: info.manifest.name,
        files: info.files.len(),
        bytes: info.files.iter().map(|f| f.size).sum(),
    })
}

/// Unpacks a `.bw` into the profile's `mods/`. The folder is named after the
/// package's file name.
pub fn add_package(profile_dir: &Path, bw: &Path) -> Result<String, String> {
    package::inspect(bw).map_err(refusal)?;
    let stem = bw
        .file_stem()
        .map(|s| s.to_string_lossy().into_owned())
        .unwrap_or_default();
    let folder = folder_name(&stem);
    if taken(profile_dir, &folder) {
        return Err(format!("A mod named {folder} is already installed."));
    }
    let dest = profile_dir.join(ON).join(&folder);
    if let Err(e) = package::unpack(bw, &dest) {
        let _ = fs::remove_dir_all(&dest);
        return Err(e.to_string());
    }
    Ok(folder)
}

/// The folder that holds the katalogos mod `id` in this profile, on or off.
fn catalog_folder(profile_dir: &Path, id: &str) -> Option<(PathBuf, bool)> {
    for (sub, on) in [(ON, true), (OFF, false)] {
        for d in subdirs(&profile_dir.join(sub)) {
            if crate::catalog::installed(&d).is_some_and(|i| i.id == id) {
                return Some((d, on));
            }
        }
    }
    None
}

/// Unpacks a katalogos mod's package into the profile, with its
/// `katalogos.json`.  An installed copy of the same mod is replaced in place
/// (an update), and keeps its on or off switch.
pub fn install_package(
    profile_dir: &Path,
    bw: &Path,
    name: &str,
    info: &crate::catalog::Installed,
) -> Result<String, String> {
    package::inspect(bw).map_err(|e| e.to_string())?;
    let (dest, folder) = match catalog_folder(profile_dir, &info.id) {
        Some((dir, _)) => {
            let folder = dir.file_name().map(|s| s.to_string_lossy().into_owned()).unwrap_or_default();
            (dir, folder)
        }
        None => {
            let folder = folder_name(name);
            if taken(profile_dir, &folder) {
                return Err(format!("A mod named {folder} is already installed."));
            }
            (profile_dir.join(ON).join(&folder), folder)
        }
    };
    // unpack beside it first, so a failed update leaves the old copy
    let staging = dest.with_file_name(format!(".{folder}.new"));
    let _ = fs::remove_dir_all(&staging);
    if let Err(e) = package::unpack(bw, &staging) {
        let _ = fs::remove_dir_all(&staging);
        return Err(e.to_string());
    }
    let text = serde_json::to_string_pretty(info).map_err(|e| e.to_string())?;
    fs::write(staging.join(crate::catalog::INSTALLED), text).map_err(|e| e.to_string())?;
    if dest.exists() {
        fs::remove_dir_all(&dest).map_err(|e| e.to_string())?;
    }
    fs::rename(&staging, &dest).map_err(|e| e.to_string())?;
    Ok(folder)
}

/// Copies a mod folder into the profile's `mods/`.
pub fn add_folder(profile_dir: &Path, src: &Path) -> Result<String, String> {
    if !src.is_dir() {
        return Err("That is not a folder.".into());
    }
    let name = src
        .file_name()
        .map(|s| s.to_string_lossy().into_owned())
        .unwrap_or_default();
    let folder = folder_name(&name);
    if taken(profile_dir, &folder) {
        return Err(format!("A mod named {folder} is already installed."));
    }
    let dest = profile_dir.join(ON).join(&folder);
    if let Err(e) = copy_dir(src, &dest) {
        let _ = fs::remove_dir_all(&dest);
        return Err(e.to_string());
    }
    Ok(folder)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_mod_says_which_other_game_it_takes_from() {
        assert!(uses_of("name = x").is_empty());
        let bw2 = uses_of("uses = BW2  # its cities");
        assert_eq!(bw2, [["black2", "white2"]]);
        assert_eq!(lacks(&bw2, "black", &["black"]), ["black2", "white2"]);
        assert!(lacks(&bw2, "black", &["black", "white2"]).is_empty());
        assert!(lacks(&bw2, "white2", &["white2"]).is_empty());
        let two = uses_of("uses = bw, white2");
        assert_eq!(lacks(&two, "black2", &["black2", "white"]), ["white2"]);
        assert!(lacks(&[], "black", &[]).is_empty());
    }

    #[test]
    fn the_games_line_is_a_list_and_wins() {
        assert_eq!(games_of("games = black white black2 white2"), ["black", "white", "black2", "white2"]);
        assert_eq!(games_of("games = black2, White2, black2"), ["black2", "white2"]);
        assert_eq!(games_of("games = IREO\ngame = black"), ["black2"]);
        assert_eq!(games_of("game = white\n"), ["white"]);
        assert_eq!(games_of("games = black3 white2"), ["white2"]);
        assert!(games_of("games = black3").is_empty());
        assert_eq!(games_of("games =\n"), ["black", "white"]);
    }

    fn mod_dir(profile: &Path, sub: &str, folder: &str, name: Option<&str>) {
        let d = profile.join(sub).join(folder);
        fs::create_dir_all(&d).unwrap();
        if let Some(n) = name {
            fs::write(d.join(MANIFEST), format!("name = {n}\norder = 5\n")).unwrap();
        }
    }

    #[test]
    fn reads_the_eidos_a_mod_needs() {
        assert_eq!(eidos_of("name = A\n"), "");
        assert_eq!(eidos_of("eidos = 0.2.8\n"), "0.2.8");
        assert_eq!(eidos_of("eidos = 0.2.10   # the TM pocket\n"), "0.2.10");
        assert_eq!(eidos_of("eidos = 0.2\n"), "");
        assert_eq!(eidos_of("eidos = v0.2.8\n"), "");
        assert_eq!(eidos_of("eidos = 0.2.8\neidos = 0.2.9\n"), "0.2.9");
    }

    #[test]
    fn reads_the_name_in_the_profiles_language() {
        let t = "name = Words\nname.fr = Mots  # French\nname.de =\nname.it = Parole\n";
        assert_eq!(
            local_of(t, "name", lang_code("fr")).as_deref(),
            Some("Mots")
        );
        assert_eq!(local_of(t, "name", lang_code("de")), None);
        assert_eq!(local_of(t, "name", lang_code("")), None);
        assert_eq!(lang_code("ja-kana"), "en");
        let p = tempfile::tempdir().unwrap();
        let d = p.path().join(ON).join("words");
        fs::create_dir_all(&d).unwrap();
        fs::write(d.join(MANIFEST), t).unwrap();
        assert_eq!(list_in(p.path(), "it")[0].name, "Parole");
        assert_eq!(list_in(p.path(), "es")[0].name, "Words");
        assert_eq!(list_in(p.path(), "it")[0].folder, "words");
    }

    #[test]
    fn reads_the_game_a_mod_is_for() {
        let g = |t: &str| games_of(t).join(",");
        assert_eq!(g("name = A\n"), "black,white");
        assert_eq!(g("game = black\n"), "black");
        assert_eq!(g("game = White   # the other one\n"), "white");
        assert_eq!(g("game = IRBF\n"), "black");
        assert_eq!(g("game = IRAO\n"), "white");
        assert_eq!(g("game =\n"), "black,white");
        assert_eq!(g("game = banana\n"), "");
        assert_eq!(g("game = IREO\n"), "black2");
        assert_eq!(g("game = white2\n"), "white2");
        assert_eq!(g("game = IRXO\n"), "");
        assert_eq!(g("game = black\ngame = white\n"), "white");
    }

    #[test]
    fn lists_and_toggles() {
        let t = tempfile::tempdir().unwrap();
        let p = t.path();
        mod_dir(p, "mods", "zeta", Some("Zeta pack"));
        mod_dir(p, "mods", "plain", None);
        mod_dir(p, "mods-disabled", "off", Some("Off one"));
        let l = list(p);
        let names: Vec<_> = l.iter().map(|m| (m.name.as_str(), m.enabled)).collect();
        assert_eq!(names, [("plain", true), ("Zeta pack", true), ("Off one", false)]);
        assert_eq!(l[1].order, 5);
        assert!(!l[0].has_manifest);
        set_enabled(p, "off", true).unwrap();
        assert!(p.join("mods/off").is_dir());
        set_enabled(p, "zeta", false).unwrap();
        assert!(p.join("mods-disabled/zeta").is_dir());
        assert!(set_enabled(p, "zeta", false).is_err());
        assert!(set_enabled(p, "../x", true).is_err());
        remove(p, "zeta").unwrap();
        assert!(remove(p, "zeta").is_err());
        assert!(remove(p, "..").is_err());
    }

    #[test]
    fn adds_a_package_and_a_folder() {
        let t = tempfile::tempdir().unwrap();
        let src = t.path().join("My Mod");
        fs::create_dir_all(src.join("data")).unwrap();
        fs::write(src.join(MANIFEST), "name = Shown name\n").unwrap();
        fs::write(src.join("data/a.bin"), b"abc").unwrap();
        let bw = t.path().join("mymod.bw");
        package::pack(&src, &bw).unwrap();
        let info = inspect_package(&bw).unwrap();
        assert_eq!(info.name, "Shown name");
        assert_eq!(info.files, 2);

        let profile = t.path().join("profile");
        assert_eq!(add_package(&profile, &bw).unwrap(), "mymod");
        assert!(profile.join("mods/mymod/data/a.bin").is_file());
        assert!(add_package(&profile, &bw).is_err());
        assert_eq!(add_folder(&profile, &src).unwrap(), "My Mod");
        assert!(add_folder(&profile, &src).is_err());
        assert_eq!(list(&profile).len(), 2);

        let junk = t.path().join("junk.bw");
        fs::write(&junk, b"not a zip").unwrap();
        assert!(add_package(&profile, &junk).is_err());
        assert!(!profile.join("mods/junk").exists());
    }

    #[test]
    fn installs_and_updates_a_catalog_mod() {
        use crate::catalog::Installed;
        let t = tempfile::tempdir().unwrap();
        let src = t.path().join("src");
        fs::create_dir_all(&src).unwrap();
        fs::write(src.join(MANIFEST), "name = Nuzlocke\nversion = 1.0.0\n").unwrap();
        let bw = t.path().join("mod.bw");
        package::pack(&src, &bw).unwrap();
        let profile = t.path().join("profile");
        let v1 = Installed { id: "katalogos/nuzlocke".into(), version: "1.0.0".into() };
        assert_eq!(install_package(&profile, &bw, "Nuzlocke", &v1).unwrap(), "Nuzlocke");
        let l = list(&profile);
        assert_eq!(l[0].catalog_id.as_deref(), Some("katalogos/nuzlocke"));
        assert_eq!(l[0].version.as_deref(), Some("1.0.0"));
        // switched off, then updated: it stays off and in the same folder
        set_enabled(&profile, "Nuzlocke", false).unwrap();
        let v2 = Installed { id: "katalogos/nuzlocke".into(), version: "1.1.0".into() };
        assert_eq!(install_package(&profile, &bw, "Renamed", &v2).unwrap(), "Nuzlocke");
        let l = list(&profile);
        assert_eq!(l.len(), 1);
        assert!(!l[0].enabled);
        assert_eq!(l[0].version.as_deref(), Some("1.1.0"));
        // another mod with the same folder name is refused
        let other = Installed { id: "someone/nuzlocke".into(), version: "1.0.0".into() };
        assert!(install_package(&profile, &bw, "Nuzlocke", &other).is_err());
    }
}
