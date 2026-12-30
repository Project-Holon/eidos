//! The games eidos plays: one table for the launcher (the pages have the same
//! one, src/lib/games.ts). Black and White are one program; Black 2 and
//! White 2 are a program each.

use serde::Serialize;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum Game {
    Black,
    White,
    Black2,
    White2,
}

/// In the order the pages show them.
pub const GAMES: [Game; 4] = [Game::Black, Game::White, Game::Black2, Game::White2];

impl Game {
    /// The name in profile.json and in the pages.
    pub fn id(self) -> &'static str {
        match self {
            Game::Black => "black",
            Game::White => "white",
            Game::Black2 => "black2",
            Game::White2 => "white2",
        }
    }

    /// The reverse of `id`; an empty name is Black (profiles older than the
    /// games).
    pub fn parse(id: &str) -> Option<Game> {
        if id.is_empty() {
            return Some(Game::Black);
        }
        GAMES.into_iter().find(|g| g.id() == id)
    }

    /// "Black 2": what comes after "Pokemon", and the name of the game's own
    /// profile.
    pub fn name(self) -> &'static str {
        match self {
            Game::Black => "Black",
            Game::White => "White",
            Game::Black2 => "Black 2",
            Game::White2 => "White 2",
        }
    }

    /// The first three letters of the cartridge's game code; the fourth is
    /// the language.
    pub fn prefix(self) -> &'static str {
        match self {
            Game::Black => "IRB",
            Game::White => "IRA",
            Game::Black2 => "IRE",
            Game::White2 => "IRD",
        }
    }

    /// The game's number in a save and in a Pokemon's record.
    pub fn version(self) -> u8 {
        match self {
            Game::Black => 21,
            Game::White => 20,
            Game::Black2 => 23,
            Game::White2 => 22,
        }
    }

    pub fn from_code(code: &str) -> Option<Game> {
        GAMES.into_iter().find(|g| code.len() == 4 && code.starts_with(g.prefix()))
    }

    /// The size of the cartridge; a trimmed dump is padded with 0xFF to it.
    pub fn cartridge(self) -> u64 {
        match self {
            Game::Black | Game::White => 256 << 20,
            Game::Black2 | Game::White2 => 512 << 20,
        }
    }

    /// The languages eidos plays the game in: the last letter of the game
    /// code and the name in profile.json.
    pub fn languages(self) -> &'static [(char, &'static str)] {
        match self {
            Game::Black | Game::White => {
                &[('O', "en"), ('F', "fr"), ('D', "de"), ('I', "it"), ('S', "es")]
            }
            Game::Black2 | Game::White2 => &[('O', "en")],
        }
    }

    /// The program that plays it, the best name first (without `.exe`).
    pub fn programs(self) -> &'static [&'static str] {
        match self {
            Game::Black | Game::White => &["eidos", "eidos.AppImage", "eidos_boot"],
            Game::Black2 => &["eidos_black2", "eidos_bw2"],
            Game::White2 => &["eidos_white2"],
        }
    }

    /// Black 2 or White 2: another save layout, another program.
    pub fn sequel(self) -> bool {
        matches!(self, Game::Black2 | Game::White2)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn names_go_both_ways() {
        for g in GAMES {
            assert_eq!(Game::parse(g.id()), Some(g));
            assert_eq!(Game::from_code(&format!("{}O", g.prefix())), Some(g));
            assert_eq!(serde_json::to_string(&g).unwrap(), format!("\"{}\"", g.id()));
            assert!(g.languages().contains(&('O', "en")));
        }
        assert_eq!(Game::parse(""), Some(Game::Black));
        assert_eq!(Game::parse("red"), None);
        assert_eq!(Game::from_code("ADAE"), None);
        assert_eq!(Game::from_code("IRB"), None);
    }
}
