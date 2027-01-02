//! The launcher's own settings: `launcher/settings.json` in the user folder.

use std::fs;
use std::io;
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use crate::rom;

pub const DEFAULT_REPO: &str = "Project-Holon/eidos";

/// A repository as GitHub names it, `owner/name`; a pasted address of its page
/// is cut down to that.
pub fn repo_name(text: &str) -> Result<String, String> {
    let t = text.trim().trim_end_matches('/');
    let t = ["https://github.com/", "http://github.com/", "github.com/"]
        .iter()
        .find_map(|p| t.strip_prefix(p))
        .unwrap_or(t);
    let t = t.strip_suffix(".git").unwrap_or(t);
    let part = |p: &str| {
        !p.is_empty()
            && !p.chars().all(|c| c == '.')
            && p.chars().all(|c| c.is_ascii_alphanumeric() || matches!(c, '-' | '_' | '.'))
    };
    match t.split_once('/') {
        Some((owner, name)) if part(owner) && part(name) => Ok(t.to_string()),
        _ => Err("Release repository: enter it as owner/name.".to_string()),
    }
}

/// The address of a mod index; empty for the launcher's own.
pub fn index_address(text: &str) -> Result<String, String> {
    let t = text.trim();
    let host = t.strip_prefix("https://").or_else(|| t.strip_prefix("http://"));
    if t.is_empty() || host.is_some_and(|h| !h.is_empty() && !h.starts_with('/') && !h.contains(char::is_whitespace)) {
        return Ok(t.to_string());
    }
    Err("Mod index URL: enter an address that starts with https://.".to_string())
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
#[serde(default)]
pub struct Settings {
    /// The GitHub repository the eidos releases come from.
    pub repo: String,
    /// A GitHub token, only for a private repository.
    pub token: String,
    /// The address of the mods index (an `index.json`). Empty: none.
    pub index_url: String,
    /// A folder holding a build of eidos, offered as the version "Local build".
    pub local_build: Option<PathBuf>,
    /// The player's ROMs, in the order they were added (src/rom.rs).
    pub roms: Vec<rom::Entry>,
    /// Whether the launcher updates itself when it starts.  Kept here, not
    /// in the web view's storage, so every build of the launcher reads the
    /// same choice.
    pub auto_update: bool,
    /// Whether test builds (GitHub pre-releases) are listed with the
    /// releases.  Off: the launcher never shows or offers them.
    pub pre_releases: bool,
    /// Whether the game speaks through the player's screen reader, in every
    /// profile (src/speech.rs).
    pub speech: bool,
    /// The player has used that switch.
    pub speech_chosen: bool,
    /// The line on the Play page that leads there was put away.
    pub speech_hint_done: bool,
    /// Whether a save on the Home page can be edited (save_edit.rs).
    pub save_editor: bool,
    /// The Black and White ROMs of launchers before the library: read once
    /// into `roms` (`take_old_roms`), then no longer written.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rom_black: Option<PathBuf>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rom_white: Option<PathBuf>,
}

impl Default for Settings {
    fn default() -> Self {
        Settings {
            repo: DEFAULT_REPO.to_string(),
            token: String::new(),
            index_url: String::new(),
            local_build: None,
            roms: Vec::new(),
            auto_update: true,
            pre_releases: false,
            speech: false,
            speech_chosen: false,
            speech_hint_done: false,
            save_editor: false,
            rom_black: None,
            rom_white: None,
        }
    }
}

impl Settings {
    pub fn load(path: &Path) -> Self {
        fs::read_to_string(path)
            .ok()
            .and_then(|t| serde_json::from_str(&t).ok())
            .unwrap_or_default()
    }

    pub fn save(&self, path: &Path) -> io::Result<()> {
        if let Some(dir) = path.parent() {
            fs::create_dir_all(dir)?;
        }
        let text = serde_json::to_string_pretty(self).map_err(io::Error::other)?;
        let tmp = path.with_extension("tmp");
        fs::write(&tmp, text + "\n")?;
        fs::rename(tmp, path)
    }

    /// The two ROMs an older launcher kept, once, for the library.
    pub fn take_old_roms(&mut self) -> Vec<PathBuf> {
        [self.rom_black.take(), self.rom_white.take()].into_iter().flatten().collect()
    }

    pub fn token(&self) -> Option<&str> {
        Some(self.token.as_str()).filter(|t| !t.is_empty())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn advanced_fields() {
        for ok in ["a/b", " Project-Holon/eidos ", "https://github.com/Project-Holon/eidos/", "github.com/x/y.z.git"] {
            assert!(repo_name(ok).is_ok(), "{ok}");
        }
        assert_eq!(repo_name("https://github.com/Project-Holon/eidos.git").unwrap(), "Project-Holon/eidos");
        for bad in ["", "eidos", "not a repo", "a/b/c", "/b", "a/", "../x", "https://example.com/a/b"] {
            assert!(repo_name(bad).is_err(), "{bad}");
        }
        for ok in ["", "  ", "https://x/i.json", "http://127.0.0.1:8000/i.json"] {
            assert!(index_address(ok).is_ok(), "{ok}");
        }
        for bad in ["ftp://x", "https://", "x/i.json", "https:///i.json", "https://a b"] {
            assert!(index_address(bad).is_err(), "{bad}");
        }
    }

    #[test]
    fn round_trip_and_defaults() {
        let t = tempfile::tempdir().unwrap();
        let p = t.path().join("launcher/settings.json");
        assert_eq!(Settings::load(&p), Settings::default());
        assert!(!Settings::default().speech);
        let s = Settings {
            speech: true,
            token: "abc".into(),
            local_build: Some(PathBuf::from("/x")),
            ..Settings::default()
        };
        s.save(&p).unwrap();
        assert_eq!(Settings::load(&p), s);
        assert_eq!(s.token(), Some("abc"));
        assert_eq!(Settings::default().token(), None);
        fs::write(&p, "{ not json").unwrap();
        assert_eq!(Settings::load(&p), Settings::default());
    }
}
