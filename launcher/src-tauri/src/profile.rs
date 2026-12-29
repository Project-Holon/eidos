//! Profiles: one folder each under `profiles/`, holding `profile.json`,
//! `mods/`, `saves/` and `settings.ini`. The folder is the whole profile.

use std::fs;
use std::io;
use std::path::Path;

use serde::{Deserialize, Serialize};

use crate::game::{Game, GAMES};
use crate::layout::Layout;
use crate::rom;

/// The Black profile's name (`Game::name`).
pub const BLACK: &str = "Black";
#[cfg(test)]
pub const WHITE: &str = "White";
/// What the Black profile was called before the games had one each.
const OLD_DEFAULT: &str = "Default";

/// The game whose own profile is `name`: every launcher has one profile per
/// game, which keeps its name, its game and its place and cannot be deleted.
pub fn own_game(name: &str) -> Option<Game> {
    GAMES.into_iter().find(|g| g.name() == name)
}

pub fn is_game_profile(name: &str) -> bool {
    own_game(name).is_some()
}

/// The version value that follows the newest installed version.
pub const LATEST: &str = "latest";
const FILE: &str = "profile.json";
const NAME_MAX: usize = 40;

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
#[serde(default)]
pub struct ProfileFile {
    /// `latest`, `local`, or an installed version id.
    pub version: String,
    /// The game data folder passed to eidos; empty means its default place.
    #[serde(skip_serializing_if = "String::is_empty")]
    pub data_root: String,
    /// The language the profile plays in ("fr", "ja-kana", ...); empty:
    /// English.  A save is made in one language, so it is the profile's.
    #[serde(skip_serializing_if = "String::is_empty")]
    pub language: String,
    /// The game (`Game::id`); empty: Black.
    #[serde(skip_serializing_if = "String::is_empty")]
    pub game: String,
    /// How Play starts it: "one" (Remaster) or "classic"; empty: Remaster.
    #[serde(skip_serializing_if = "String::is_empty")]
    pub layout: String,
}

impl Default for ProfileFile {
    fn default() -> Self {
        ProfileFile {
            version: LATEST.to_string(),
            data_root: String::new(),
            language: String::new(),
            game: String::new(),
            layout: String::new(),
        }
    }
}

/// The languages a profile can play in.
pub const LANGUAGES: &[&str] = &["en", "fr", "de", "it", "es", "ja-kana", "ja-kanji"];

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct Profile {
    pub name: String,
    pub version: String,
    pub data_root: String,
    pub language: String,
    pub game: String,
    pub layout: String,
    /// One of the games' own profiles.
    pub own: bool,
}

fn profile(name: String, f: ProfileFile) -> Profile {
    Profile {
        own: is_game_profile(&name),
        name,
        version: f.version,
        data_root: f.data_root,
        language: f.language,
        game: f.game,
        layout: f.layout,
    }
}

/// Checks a profile name: it becomes a folder name on every platform.
pub fn validate_name(name: &str) -> Result<String, String> {
    let name = name.trim();
    if name.is_empty() {
        return Err("The name is empty.".into());
    }
    if name.chars().count() > NAME_MAX {
        return Err(format!("The name is longer than {NAME_MAX} characters."));
    }
    if name
        .chars()
        .any(|c| c.is_control() || "\\/:*?\"<>|".contains(c))
    {
        return Err("The name has a character a folder name cannot have.".into());
    }
    if name.starts_with('.') || name.ends_with('.') {
        return Err("The name cannot start or end with a dot.".into());
    }
    let stem = name.split('.').next().unwrap_or("").to_ascii_uppercase();
    let reserved = ["CON", "PRN", "AUX", "NUL"];
    let numbered = |p: &str| {
        stem.strip_prefix(p)
            .is_some_and(|n| n.len() == 1 && n.as_bytes()[0].is_ascii_digit())
    };
    if reserved.contains(&stem.as_str()) || numbered("COM") || numbered("LPT") {
        return Err("The system reserves that name.".into());
    }
    Ok(name.to_string())
}

fn exists_ci(layout: &Layout, name: &str) -> bool {
    list_names(layout)
        .iter()
        .any(|n| n.eq_ignore_ascii_case(name))
}

fn list_names(layout: &Layout) -> Vec<String> {
    let Ok(rd) = fs::read_dir(layout.profiles()) else {
        return Vec::new();
    };
    rd.flatten()
        .filter(|e| e.file_type().is_ok_and(|t| t.is_dir()))
        .map(|e| e.file_name().to_string_lossy().into_owned())
        .collect()
}

fn write_file(dir: &Path, file: &ProfileFile) -> io::Result<()> {
    fs::create_dir_all(dir)?;
    let text = serde_json::to_string_pretty(file).map_err(io::Error::other)?;
    fs::write(dir.join(FILE), text + "\n")
}

fn read_file(dir: &Path) -> ProfileFile {
    fs::read_to_string(dir.join(FILE))
        .ok()
        .and_then(|t| serde_json::from_str(&t).ok())
        .unwrap_or_default()
}

/// A name nobody has: `name`, else `name 2`, `name 3` and on.
fn free_name(layout: &Layout, name: &str) -> String {
    (1..)
        .map(|n| if n == 1 { name.to_string() } else { format!("{name} {n}") })
        .find(|c| !exists_ci(layout, c))
        .unwrap()
}

/// Makes the games' own profiles when they are missing.  The old Default
/// profile becomes Black, with its saves, mods and settings.  A profile the
/// player called "Black 2" before that name was the game's plays another
/// game: it keeps everything under a new name.
pub fn ensure_default(layout: &Layout) -> io::Result<()> {
    let old = layout.profile(OLD_DEFAULT);
    let black = layout.profile(BLACK);
    if old.join(FILE).exists() && !black.exists() {
        fs::rename(&old, &black)?;
    }
    for g in GAMES {
        // Black is written as no game (the default), as set_game does.
        let (name, game) = (g.name(), if g == Game::Black { "" } else { g.id() });
        let dir = layout.profile(name);
        if g.sequel() && dir.is_dir() && read_file(&dir).game != game {
            fs::rename(&dir, layout.profile(&free_name(layout, &format!("{name} profile"))))?;
        }
        let exists = dir.join(FILE).exists();
        let mut file = if exists { read_file(&dir) } else { ProfileFile::default() };
        let have = if file.game == "black" { "" } else { file.game.as_str() };
        if have != game || !exists {
            file.game = game.to_string();
            write_file(&dir, &file)?;
        }
        for sub in ["mods", "saves"] {
            fs::create_dir_all(dir.join(sub))?;
        }
    }
    Ok(())
}

/// A name to sort by: "Run 2" before "Run 10".
fn by_number(name: &str) -> String {
    let mut out = String::new();
    let mut digits = String::new();
    for c in name.to_lowercase().chars().chain(['\0']) {
        if c.is_ascii_digit() {
            digits.push(c);
            continue;
        }
        if !digits.is_empty() {
            out.push_str(&format!("{digits:0>40}"));
            digits.clear();
        }
        out.push(c);
    }
    out
}

/// Every profile, the games' own first, the rest by name.
pub fn list(layout: &Layout) -> io::Result<Vec<Profile>> {
    ensure_default(layout)?;
    let mut names = list_names(layout);
    names.sort_by_key(|n| (GAMES.iter().position(|g| g.name() == n).unwrap_or(GAMES.len()), by_number(n)));
    Ok(names
        .into_iter()
        .map(|name| {
            let f = read_file(&layout.profile(&name));
            profile(name, f)
        })
        .collect())
}

pub fn get(layout: &Layout, name: &str) -> Result<Profile, String> {
    list(layout)
        .map_err(|e| e.to_string())?
        .into_iter()
        .find(|p| p.name == name)
        .ok_or_else(|| format!("There is no profile named {name}."))
}

pub fn create(layout: &Layout, name: &str, game: &str) -> Result<Profile, String> {
    let name = validate_name(name)?;
    let game = Game::parse(game).ok_or("That game is not known.")?;
    ensure_default(layout).map_err(|e| e.to_string())?;
    if exists_ci(layout, &name) {
        return Err(format!("A profile named {name} exists."));
    }
    let file = ProfileFile {
        game: if game == Game::Black { String::new() } else { game.id().to_string() },
        ..ProfileFile::default()
    };
    let dir = layout.profile(&name);
    write_file(&dir, &file).map_err(|e| e.to_string())?;
    for sub in ["mods", "saves"] {
        fs::create_dir_all(dir.join(sub)).map_err(|e| e.to_string())?;
    }
    Ok(profile(name, file))
}

pub fn set_version(layout: &Layout, name: &str, version: &str) -> Result<(), String> {
    get(layout, name)?;
    let dir = layout.profile(name);
    let file = ProfileFile {
        version: version.to_string(),
        ..read_file(&dir)
    };
    write_file(&dir, &file).map_err(|e| e.to_string())
}

/// Sets how Play starts the profile: "one" (Remaster) or "classic".
pub fn set_layout(layout: &Layout, name: &str, how: &str) -> Result<(), String> {
    get(layout, name)?;
    if how != "one" && how != "classic" {
        return Err("That screen layout is not known.".into());
    }
    let dir = layout.profile(name);
    let file = ProfileFile { layout: how.to_string(), ..read_file(&dir) };
    write_file(&dir, &file).map_err(|e| e.to_string())
}

/// Sets the game a profile plays (`Game::id`). A profile with saves of
/// another save layout keeps its game: neither program could read them.
pub fn set_game(layout: &Layout, name: &str, game: &str) -> Result<(), String> {
    get(layout, name)?;
    let game = Game::parse(game).ok_or("That game is not known.")?;
    if own_game(name).is_some_and(|g| g != game) {
        return Err(format!("The {name} profile plays Pokémon {name}."));
    }
    let dir = layout.profile(name);
    let old = Game::parse(&read_file(&dir).game).unwrap_or(Game::Black);
    if old.sequel() != game.sequel() && crate::saves::any(&dir.join("saves")) {
        return Err(format!("{name} has saves of Pokémon {}. Make a new profile for Pokémon {}.", old.name(), game.name()));
    }
    let file = ProfileFile {
        game: if game == Game::Black { String::new() } else { game.id().to_string() },
        ..read_file(&dir)
    };
    write_file(&dir, &file).map_err(|e| e.to_string())
}

/// Sets the language a profile plays in.
pub fn set_language(layout: &Layout, name: &str, language: &str) -> Result<(), String> {
    let p = get(layout, name)?;
    if !LANGUAGES.contains(&language) {
        return Err("That language is not known.".into());
    }
    if rom::code_for(&p.game, language).is_none() {
        return Err("eidos does not play that game in that language.".into());
    }
    let dir = layout.profile(name);
    let file = ProfileFile {
        language: if language == "en" { String::new() } else { language.to_string() },
        ..read_file(&dir)
    };
    write_file(&dir, &file).map_err(|e| e.to_string())
}

/// Sets the game data folder of a profile; empty goes back to the default.
/// The folder may not exist yet: eidos sets it up on its first run.
pub fn set_data_root(layout: &Layout, name: &str, path: &str) -> Result<(), String> {
    get(layout, name)?;
    let path = path.trim();
    if !path.is_empty() {
        let p = Path::new(path);
        if !p.is_absolute() {
            return Err("The folder must be a full path.".into());
        }
        if p.is_file() {
            return Err("That path is a file, not a folder.".into());
        }
    }
    let dir = layout.profile(name);
    let file = ProfileFile {
        data_root: path.to_string(),
        ..read_file(&dir)
    };
    write_file(&dir, &file).map_err(|e| e.to_string())
}

pub fn rename(layout: &Layout, from: &str, to: &str) -> Result<(), String> {
    if is_game_profile(from) {
        return Err(format!("The {from} profile keeps its name."));
    }
    get(layout, from)?;
    let to = validate_name(to)?;
    if !to.eq_ignore_ascii_case(from) && exists_ci(layout, &to) {
        return Err(format!("A profile named {to} exists."));
    }
    fs::rename(layout.profile(from), layout.profile(&to)).map_err(|e| e.to_string())
}

/// Copies a folder tree. Links are neither followed nor copied.
pub fn copy_dir(from: &Path, to: &Path) -> io::Result<()> {
    fs::create_dir_all(to)?;
    for entry in fs::read_dir(from)? {
        let entry = entry?;
        let kind = entry.file_type()?;
        let dest = to.join(entry.file_name());
        if kind.is_dir() {
            copy_dir(&entry.path(), &dest)?;
        } else if kind.is_file() {
            fs::copy(entry.path(), dest)?;
        }
    }
    Ok(())
}

/// Copies a profile with its mods, saves and settings.
pub fn duplicate(layout: &Layout, name: &str) -> Result<Profile, String> {
    get(layout, name)?;
    let mut n = 1;
    let target = loop {
        let candidate = if n == 1 {
            format!("{name} copy")
        } else {
            format!("{name} copy {n}")
        };
        if !exists_ci(layout, &candidate) {
            break candidate;
        }
        n += 1;
    };
    let target = validate_name(&target)?;
    copy_dir(&layout.profile(name), &layout.profile(&target)).map_err(|e| e.to_string())?;
    get(layout, &target)
}

pub fn delete(layout: &Layout, name: &str) -> Result<(), String> {
    if is_game_profile(name) {
        return Err(format!("The {name} profile cannot be deleted."));
    }
    get(layout, name)?;
    fs::remove_dir_all(layout.profile(name)).map_err(|e| e.to_string())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn layout() -> (tempfile::TempDir, Layout) {
        let t = tempfile::tempdir().unwrap();
        let l = Layout::new(t.path());
        (t, l)
    }

    #[test]
    fn default_always_exists_and_comes_first() {
        let (_t, l) = layout();
        let first = list(&l).unwrap();
        assert_eq!(first.iter().map(|p| p.name.as_str()).collect::<Vec<_>>(), ["Black", "White", "Black 2", "White 2"]);
        assert!(first.iter().all(|p| p.own));
        assert_eq!(first[3].game, "white2");
        assert_eq!(first[0].name, BLACK);
        assert_eq!(first[0].game, "");
        assert_eq!(first[1].name, WHITE);
        assert_eq!(first[1].game, "white");
        assert_eq!(first[0].version, LATEST);
        create(&l, "alpha", "").unwrap();
        create(&l, "Beta", "black2").unwrap();
        assert!(create(&l, "Gamma", "red").is_err());
        assert_eq!(get(&l, "Beta").unwrap().game, "black2");
        assert!(!get(&l, "Beta").unwrap().own);
        let names: Vec<_> = list(&l).unwrap().into_iter().map(|p| p.name).collect();
        assert_eq!(names, ["Black", "White", "Black 2", "White 2", "alpha", "Beta"]);
        // their game is theirs
        assert!(set_game(&l, WHITE, "black").is_err());
        assert!(set_game(&l, BLACK, "white").is_err());
        assert!(set_game(&l, "alpha", "white").is_ok());
        assert!(set_game(&l, "alpha", "white2").is_ok());
        assert_eq!(get(&l, "alpha").unwrap().game, "white2");
        set_layout(&l, "alpha", "classic").unwrap();
        assert_eq!(get(&l, "alpha").unwrap().layout, "classic");
        assert!(set_layout(&l, "alpha", "x").is_err());
        // with a save: only the game with the same save layout
        fs::write(l.profile("alpha").join("saves/pokeblack.sav"), b"x").unwrap();
        assert!(set_game(&l, "alpha", "black").is_err());
        assert!(set_game(&l, "alpha", "black2").is_ok());
    }

    #[test]
    fn a_players_own_black_2_keeps_its_saves() {
        let (_t, l) = layout();
        let old = l.profile("Black 2");
        write_file(&old, &ProfileFile::default()).unwrap();
        fs::create_dir_all(old.join("saves")).unwrap();
        fs::write(old.join("saves/pokeblack.sav"), b"x").unwrap();
        list(&l).unwrap();
        let names: Vec<_> = list(&l).unwrap().into_iter().map(|p| p.name).collect();
        assert_eq!(names, ["Black", "White", "Black 2", "White 2", "Black 2 profile"]);
        assert!(l.profile("Black 2 profile").join("saves/pokeblack.sav").is_file());
        assert_eq!(get(&l, "Black 2 profile").unwrap().game, "");
        assert!(!l.profile("Black 2").join("saves/pokeblack.sav").exists());
    }

    #[test]
    fn the_old_default_becomes_black() {
        let (_t, l) = layout();
        let old = l.profile("Default");
        write_file(&old, &ProfileFile { language: "it".into(), ..ProfileFile::default() }).unwrap();
        fs::create_dir_all(old.join("saves")).unwrap();
        fs::write(old.join("saves/pokeblack.sav"), b"x").unwrap();
        let names: Vec<_> = list(&l).unwrap().into_iter().map(|p| p.name).collect();
        assert_eq!(names, ["Black", "White", "Black 2", "White 2"]);
        assert!(l.profile(BLACK).join("saves/pokeblack.sav").is_file());
        assert_eq!(get(&l, BLACK).unwrap().language, "it");
        assert!(!old.exists());
    }

    #[test]
    fn create_makes_the_folders_and_refuses_duplicates() {
        let (_t, l) = layout();
        let p = create(&l, "  Friends ", "").unwrap();
        assert_eq!(p.name, "Friends");
        let dir = l.profile("Friends");
        assert!(dir.join("profile.json").is_file());
        assert!(dir.join("mods").is_dir() && dir.join("saves").is_dir());
        assert!(create(&l, "friends", "").is_err());
    }

    #[test]
    fn names_are_checked() {
        for bad in ["", "  ", "a/b", "a:b", ".hidden", "x.", "CON", "com1", "nul.txt"] {
            assert!(validate_name(bad).is_err(), "{bad}");
        }
        assert!(validate_name(&"x".repeat(41)).is_err());
        assert_eq!(validate_name(" My game ").unwrap(), "My game");
        assert!(validate_name("com10").is_ok());
    }

    #[test]
    fn rename_duplicate_delete() {
        let (_t, l) = layout();
        create(&l, "one", "").unwrap();
        fs::write(l.profile("one").join("saves/slot1.sav"), b"x").unwrap();
        rename(&l, "one", "two").unwrap();
        assert!(!l.profile("one").exists());
        assert!(rename(&l, "two", "Black").is_err());
        assert!(rename(&l, WHITE, "x").is_err());
        assert!(rename(&l, BLACK, "x").is_err());
        let copy = duplicate(&l, "two").unwrap();
        assert_eq!(copy.name, "two copy");
        assert!(l.profile("two copy").join("saves/slot1.sav").is_file());
        assert_eq!(duplicate(&l, "two").unwrap().name, "two copy 2");
        delete(&l, "two copy").unwrap();
        assert!(!l.profile("two copy").exists());
        assert!(delete(&l, BLACK).is_err());
        assert!(delete(&l, WHITE).is_err());
        assert!(delete(&l, "missing").is_err());
    }

    #[test]
    fn version_is_kept() {
        let (_t, l) = layout();
        create(&l, "p", "").unwrap();
        set_version(&l, "p", "0.9.0").unwrap();
        assert_eq!(get(&l, "p").unwrap().version, "0.9.0");
    }

    #[test]
    fn data_root_is_checked_kept_and_copied() {
        let (t, l) = layout();
        create(&l, "p", "").unwrap();
        assert_eq!(get(&l, "p").unwrap().data_root, "");
        let folder = t.path().join("game data");
        let text = folder.to_string_lossy().into_owned();
        set_data_root(&l, "p", &format!("  {text} ")).unwrap();
        assert_eq!(get(&l, "p").unwrap().data_root, text);
        set_version(&l, "p", "0.9.0").unwrap();
        assert_eq!(get(&l, "p").unwrap().data_root, text);
        assert_eq!(duplicate(&l, "p").unwrap().data_root, text);
        assert!(set_data_root(&l, "p", "relative/dir").is_err());
        let file = t.path().join("a.txt");
        fs::write(&file, b"x").unwrap();
        assert!(set_data_root(&l, "p", &file.to_string_lossy()).is_err());
        assert!(set_data_root(&l, "missing", &text).is_err());
        set_data_root(&l, "p", " ").unwrap();
        assert_eq!(get(&l, "p").unwrap().data_root, "");
        let json = fs::read_to_string(l.profile("p").join("profile.json")).unwrap();
        assert!(!json.contains("data_root"));
    }

    #[test]
    fn names_with_numbers_sort_by_number() {
        let mut v = ["Run 10", "run 2", "Run 1", "B", "a"];
        v.sort_by_key(|n| by_number(n));
        assert_eq!(v, ["a", "B", "Run 1", "run 2", "Run 10"]);
    }
}
