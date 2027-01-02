//! The katalogos mod index: the list of mods the launcher can install, and
//! the install itself (docs in the katalogos repository).
//!
//! The index is one JSON file; each mod in it has a release with `mod.json`
//! (what the list shows) and `mod.bw` (the package). An install downloads
//! both, checks the package against `mod.json` (size, SHA-256, the package
//! limits) and unpacks it into the profile's mods, with a small
//! `katalogos.json` beside the manifest that says which mod and version it
//! is, so the list can show what is installed and what has an update.

use std::collections::BTreeMap;
use std::fs;
use std::io::Read;
use std::path::Path;
use std::time::Duration;

use katalogos::{release_url, verify, Index, IconRef, ModJson, FORMAT, ICON_FILE, PACKAGE};
use serde::{Deserialize, Serialize};

use crate::mods;

/// The index the launcher reads when the settings name none.
pub const DEFAULT_INDEX: &str = "https://raw.githubusercontent.com/Project-Holon/katalogos/main/index.json";
/// The file an installed mod's folder carries.
pub const INSTALLED: &str = "katalogos.json";
/// The largest mod.json the launcher reads.
const MAX_JSON: u64 = 1 << 20;
/// The largest icon.png (the packer's own limit).
const MAX_ICON: u64 = 64 * 1024;

/// A mod's icon as the page draws it: a game item's or a species' picture,
/// drawn from the player's own ROM, or the mod's own PNG.
#[derive(Debug, Clone, Serialize, Default, PartialEq, Eq)]
#[serde(rename_all = "camelCase")]
pub struct UiIcon {
    #[serde(skip_serializing_if = "Option::is_none")]
    pub item: Option<u16>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub species: Option<u16>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub png: Option<Vec<u8>>,
}

impl UiIcon {
    /// From a manifest's icon, the file read from the mod's folder.
    pub fn from_manifest(icon: &eidos_mod::manifest::Icon, dir: &Path) -> Option<UiIcon> {
        use eidos_mod::manifest::Icon;
        match icon {
            Icon::Item(n) => Some(UiIcon { item: Some(*n), ..Default::default() }),
            Icon::Species(n) => Some(UiIcon { species: Some(*n), ..Default::default() }),
            Icon::File(f) => {
                let bytes = fs::read(dir.join(f)).ok()?;
                eidos_mod::manifest::check_icon_png(&bytes).ok()?;
                Some(UiIcon { png: Some(bytes), ..Default::default() })
            }
        }
    }
}

/// One mod of the index, as the Mods page shows it.
#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct CatalogMod {
    pub id: String,
    pub name: String,
    pub version: String,
    pub author: String,
    pub description: String,
    /// The name and the description in other languages (`fr`, `de`, `it`,
    /// `es`), from the mod's `name.<lang>` and `description.<lang>` lines;
    /// the Mods page picks the selected profile's.
    pub names: BTreeMap<String, String>,
    pub descriptions: BTreeMap<String, String>,
    /// The Official badge: a mod of the index repository unless the index
    /// marks it `unofficial`, another repository's mod only when the index
    /// marks it `official` ([`Mark`]).
    pub official: bool,
    pub multiplayer: bool,
    pub has_code: bool,
    pub games: Vec<String>,
    pub tags: Vec<String>,
    pub size: u64,
    pub icon: Option<UiIcon>,
    /// The index entry's position, to install it again by.
    pub index: usize,
}

/// A mod of the index that could not be read.
#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct CatalogError {
    pub entry: String,
    pub error: String,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct Catalog {
    pub mods: Vec<CatalogMod>,
    pub errors: Vec<CatalogError>,
}

/// The games of a mod this launcher knows; empty for a mod made only for
/// games of a later one, which is then left out of the list.
fn known_games(games: Vec<String>) -> Vec<String> {
    games.into_iter().filter(|g| crate::game::GAMES.iter().any(|k| k.id() == g)).collect()
}

/// What an installed mod's `katalogos.json` holds.
#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq)]
pub struct Installed {
    pub id: String,
    pub version: String,
}

fn agent() -> ureq::Agent {
    ureq::AgentBuilder::new().timeout(Duration::from_secs(30)).build()
}

fn get(agent: &ureq::Agent, url: &str, max: u64) -> Result<Vec<u8>, String> {
    // a release file the download service fails to serve comes from the API
    // (crate::ghdownload: only on a server error, within the hour's limit)
    let resp = crate::ghdownload::get(agent, url)?;
    let mut buf = Vec::new();
    resp.into_reader()
        .take(max + 1)
        .read_to_end(&mut buf)
        .map_err(|e| format!("{url}: {e}"))?;
    if buf.len() as u64 > max {
        return Err(format!("{url}: larger than {max} bytes"));
    }
    Ok(buf)
}

fn index_url(setting: &str) -> &str {
    if setting.trim().is_empty() {
        DEFAULT_INDEX
    } else {
        setting.trim()
    }
}

/// The entries' badge marks (katalogos README, "The index"): a mod of the
/// index repository (`mod`) is official unless marked `"unofficial": true`;
/// another repository's mod (`repo`) is not, unless marked
/// `"official": true`.  Read beside the katalogos crate's `Index`, which
/// this launcher pins at an older tag.
#[derive(Deserialize, Default)]
struct Marks {
    #[serde(default)]
    mods: Vec<Mark>,
}

#[derive(Deserialize, Default, Clone)]
struct Mark {
    #[serde(default)]
    unofficial: bool,
    #[serde(default)]
    official: bool,
    /// The mod's tags as the index has them, in place of its mod.json's:
    /// they change without a new version of the mod.
    #[serde(default)]
    tags: Vec<String>,
}

impl Mark {
    /// The badge of an entry: `repo_entry` for a `repo` line, `hosted` what
    /// its mod.json says (official: kept in the index repository).
    fn badge(&self, repo_entry: bool, hosted: bool) -> bool {
        if repo_entry {
            self.official
        } else {
            hosted && !self.unofficial
        }
    }
}

/// The index, and each entry's marks.
fn read_index(agent: &ureq::Agent, url: &str) -> Result<(Index, Vec<Mark>), String> {
    let bytes = get(agent, url, MAX_JSON)?;
    let idx: Index = serde_json::from_slice(&bytes)
        .map_err(|e| format!("The mod index does not read: {e}"))?;
    if idx.format != FORMAT {
        return Err(format!(
            "The mod index is format {}; this launcher reads format {FORMAT}. Update the launcher.",
            idx.format
        ));
    }
    // (an index whose marks do not read keeps every badge as mod.json says)
    let marks = serde_json::from_slice::<Marks>(&bytes).unwrap_or_default();
    let marks = (0..idx.mods.len())
        .map(|i| marks.mods.get(i).cloned().unwrap_or_default())
        .collect();
    Ok((idx, marks))
}

/// Where a release file's copy is kept: a name made from its address.
fn kept_path(cache: &Path, url: &str) -> std::path::PathBuf {
    use sha2::Digest;
    let key: String = sha2::Sha256::digest(url.as_bytes()).iter().take(16).map(|b| format!("{b:02x}")).collect();
    cache.join(key)
}

fn keep(cache: &Path, path: &Path, bytes: &[u8]) {
    if fs::create_dir_all(cache).is_ok() {
        let tmp = path.with_extension("part");
        if fs::write(&tmp, bytes).is_ok() {
            let _ = fs::rename(&tmp, path);
        }
    }
}

/// A release file of a mod, kept on disk by its address.
///
/// `pinned`: the address names its release (the index gives the mod's
/// version).  A release's files never change once its tag is out (a new
/// version is a new tag, so a new address), so a kept copy is the file: it
/// is read from disk and GitHub is not asked again until the index names
/// another release.
///
/// Not pinned: the address is the mod's newest release
/// (`releases/latest/download`), which names another file after the mod's
/// next release.  GitHub is asked every time, and the kept copy is only
/// what the list shows when GitHub does not answer.
///
/// Either way the list keeps showing while GitHub's downloads fail.
fn get_kept(agent: &ureq::Agent, cache: &Path, url: &str, max: u64, pinned: bool) -> Result<Vec<u8>, String> {
    let path = kept_path(cache, url);
    let kept = || fs::read(&path).ok().filter(|b| b.len() as u64 <= max);
    if pinned {
        if let Some(bytes) = kept() {
            return Ok(bytes);
        }
    }
    match get(agent, url, max) {
        Ok(bytes) => {
            keep(cache, &path, &bytes);
            Ok(bytes)
        }
        Err(e) => kept().ok_or(e),
    }
}

/// The mods of the index, with their mod.json read (`cache`: where release
/// files are kept, [`get_kept`]).  A mod that cannot be read is listed
/// among the errors and the others still show.
pub fn list(index_setting: &str, cache: &Path) -> Result<Catalog, String> {
    let agent = agent();
    let (idx, marks) = read_index(&agent, index_url(index_setting))?;
    let mut out = Catalog { mods: Vec::new(), errors: Vec::new() };
    for (i, e) in idx.mods.iter().enumerate() {
        let url = release_url(e, "mod.json");
        let pinned = e.version.is_some();
        let r = if url.is_empty() {
            Err("the entry names no mod".to_string())
        } else {
            get_kept(&agent, cache, &url, MAX_JSON, pinned).and_then(|b| {
                serde_json::from_slice::<ModJson>(&b).map_err(|err| format!("mod.json: {err}"))
            })
        };
        match r {
            Ok(j) if j.id.to_lowercase() == e.label().to_lowercase() => out.mods.push(CatalogMod {
                icon: match &j.icon {
                    Some(IconRef::Item(n)) => Some(UiIcon { item: Some(*n), ..Default::default() }),
                    Some(IconRef::Species(n)) => Some(UiIcon { species: Some(*n), ..Default::default() }),
                    // a mod's own picture comes beside its mod.json
                    Some(IconRef::File(_)) => get_kept(&agent, cache, &release_url(e, ICON_FILE), MAX_ICON, pinned)
                        .ok()
                        .filter(|b| eidos_mod::manifest::check_icon_png(b).is_ok())
                        .map(|b| UiIcon { png: Some(b), ..Default::default() }),
                    None => None,
                },
                id: j.id,
                name: j.name,
                version: j.version,
                author: j.author,
                description: j.description,
                names: j.names,
                descriptions: j.descriptions,
                official: marks[i].badge(e.repo.is_some() && e.official.is_none(), j.official),
                multiplayer: j.multiplayer.is_some(),
                has_code: j.has_code,
                games: known_games(j.games),
                tags: if marks[i].tags.is_empty() { j.tags } else { marks[i].tags.clone() },
                size: j.package.size,
                index: i,
            }),
            Ok(j) => out.errors.push(CatalogError {
                entry: e.label(),
                error: format!("its mod.json is another mod's ({})", j.id),
            }),
            Err(err) => out.errors.push(CatalogError { entry: e.label(), error: err }),
        }
    }
    out.mods.retain(|m| !m.games.is_empty());
    // official mods first, then by name
    out.mods.sort_by_key(|m| (!m.official, m.name.to_lowercase()));
    Ok(out)
}

/// What a profile's mod folder says it was installed as.
pub fn installed(dir: &Path) -> Option<Installed> {
    let text = fs::read_to_string(dir.join(INSTALLED)).ok()?;
    serde_json::from_str(&text).ok()
}

/// Installs (or updates) the index's mod at `index` into the profile.
/// Returns the mod's folder.
pub fn install(profile_dir: &Path, index_setting: &str, index: usize) -> Result<String, String> {
    let agent = agent();
    let (idx, _) = read_index(&agent, index_url(index_setting))?;
    let e = idx.mods.get(index).ok_or("That mod is no longer in the index.")?;
    let j: ModJson = serde_json::from_slice(&get(&agent, &release_url(e, "mod.json"), MAX_JSON)?)
        .map_err(|err| format!("mod.json: {err}"))?;
    if j.id.to_lowercase() != e.label().to_lowercase() {
        return Err(format!("The index's mod {} points at another mod ({}).", e.label(), j.id));
    }
    let bytes = get(&agent, &release_url(e, PACKAGE), eidos_mod::package::MAX_TOTAL)?;
    let icon = match &j.icon {
        Some(IconRef::File(_)) => Some(get(&agent, &release_url(e, ICON_FILE), MAX_ICON)?),
        _ => None,
    };
    let tmp = tempdir_in(profile_dir)?;
    let r = (|| {
        verify(&j, &bytes, icon.as_deref(), &tmp)
            .map_err(|err| format!("The download does not match its mod.json: {err}"))?;
        let bw = tmp.join(PACKAGE);
        fs::write(&bw, &bytes).map_err(|err| err.to_string())?;
        let info = Installed { id: j.id.clone(), version: j.version.clone() };
        mods::install_package(profile_dir, &bw, &j.name, &info)
    })();
    let _ = fs::remove_dir_all(&tmp);
    r
}

fn tempdir_in(profile_dir: &Path) -> Result<std::path::PathBuf, String> {
    let d = profile_dir.join(".katalogos-download");
    let _ = fs::remove_dir_all(&d);
    fs::create_dir_all(&d).map_err(|e| e.to_string())?;
    Ok(d)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn default_index() {
        assert_eq!(index_url(""), DEFAULT_INDEX);
        assert_eq!(index_url("  https://x/i.json "), "https://x/i.json");
    }

    #[test]
    fn a_later_games_name_is_left_out() {
        let k = |g: &[&str]| known_games(g.iter().map(|s| s.to_string()).collect());
        assert_eq!(k(&["black", "black2", "red"]), vec!["black", "black2"]);
        assert!(k(&["red", "blue"]).is_empty());
    }

    /// A mod for all four games is checked and installed, as `install` does with what it downloaded.
    #[test]
    fn a_mod_for_all_four_games_installs() {
        let t = tempfile::tempdir().unwrap();
        let (m, out, profile) = (t.path().join("mod"), t.path().join("out"), t.path().join("profile"));
        fs::create_dir_all(m.join("rules")).unwrap();
        fs::create_dir_all(&profile).unwrap();
        fs::write(
            m.join("eidos_mod.txt"),
            "name = Four\ndescription = A sample rule.\ngames = black white black2 white2\nrule = battle.faint rules/a.rule\n",
        )
        .unwrap();
        fs::write(
            m.join("rules/a.rule"),
            "language 1\nrule a on battle.faint\n    when event.side == 0\n    do message \"Fainted.\"\n",
        )
        .unwrap();
        let j = katalogos::pack(&m, &katalogos::Origin::Repo("a/b".into()), "1.0.0", &out).unwrap();
        assert_eq!(j.games, vec!["black", "white", "black2", "white2"]);
        // (through its text, as it comes from the release)
        let j: ModJson = serde_json::from_str(&serde_json::to_string(&j).unwrap()).unwrap();
        let bw = out.join(PACKAGE);
        verify(&j, &fs::read(&bw).unwrap(), None, t.path()).unwrap();
        let info = Installed { id: j.id.clone(), version: j.version.clone() };
        mods::install_package(&profile, &bw, &j.name, &info).unwrap();
    }

    /// The Official badge: an index mod unless marked unofficial, another
    /// repository's mod only when marked official.
    #[test]
    fn badge_marks() {
        let m: Marks = serde_json::from_str(
            r#"{"format":1,"mods":[
                {"mod":"a","version":"1.0.0"},
                {"mod":"b","version":"1.0.0","unofficial":true},
                {"repo":"x/y"},
                {"repo":"x/z","official":true},
                {"mod":"c","version":"1.0.0","official":true,"unofficial":true}]}"#,
        )
        .unwrap();
        assert!(m.mods[0].badge(false, true));
        assert!(!m.mods[1].badge(false, true));
        assert!(!m.mods[2].badge(true, false));
        assert!(m.mods[3].badge(true, false));
        assert!(!m.mods[4].badge(false, true));
        // an index mod whose mod.json is not the index's own has no badge
        assert!(!m.mods[0].badge(false, false));
    }

    /// A kept copy is the file for a pinned address; for the newest
    /// release it is only what shows when the server does not answer.
    #[test]
    fn kept_copies() {
        let t = tempfile::tempdir().unwrap();
        let agent = ureq::AgentBuilder::new().timeout(Duration::from_millis(300)).build();
        // (nothing listens on this port: every request fails at once)
        let url = "http://127.0.0.1:9/owner/mod/releases/latest/download/mod.json";
        assert!(get_kept(&agent, t.path(), url, 100, true).is_err());
        assert!(get_kept(&agent, t.path(), url, 100, false).is_err());
        keep(t.path(), &kept_path(t.path(), url), b"kept");
        // pinned: the copy, with no request; not pinned: the copy, after the request failed
        assert_eq!(get_kept(&agent, t.path(), url, 100, true).unwrap(), b"kept");
        assert_eq!(get_kept(&agent, t.path(), url, 100, false).unwrap(), b"kept");
        // a copy past the limit is not the file
        assert!(get_kept(&agent, t.path(), url, 3, true).is_err());
        assert!(get_kept(&agent, t.path(), url, 3, false).is_err());
    }

    #[test]
    fn installed_file() {
        let t = tempfile::tempdir().unwrap();
        assert!(installed(t.path()).is_none());
        let i = Installed { id: "katalogos/nuzlocke".into(), version: "1.0.0".into() };
        fs::write(t.path().join(INSTALLED), serde_json::to_string(&i).unwrap()).unwrap();
        assert_eq!(installed(t.path()), Some(i));
    }
}
