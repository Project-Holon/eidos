//! The game data the save editor needs, as the game would read it for a
//! profile: the profile's own ROM with its enabled mods over it. Names, base
//! stats, growth tables, item pockets and pictures all come from there, so
//! nothing of the game is in the launcher.
//!
//! The mod layer follows eidos (sdk/vfs.c, sdk/vfs_narc.c, sdk/vfs_msg.c,
//! docs/game-tables.md): the last mod with a whole file at an archive's path
//! gives the archive, and each later mod's folder at that path replaces or
//! adds members. A text bank's lines come from `<bank>.msg` and
//! `<bank>.<lang>.msg`. What a mod's code sets while the game runs cannot be
//! seen from here.
//!
//! Archives (a/x/y/z) and record fields, from aletheia (poke_personal.c,
//! waza_tool.c, file_util.c, event_id.c, poke_tool_ext.c, pokegra.c):
//!
//! ```text
//! a/0/1/6  stats records        a/0/1/7  growth tables
//! a/0/1/8  level-up moves       a/0/2/1  moves
//! a/0/2/4  items                a/0/2/5  item icons
//! a/0/0/2  text                 a/0/2/3  fonts
//! a/0/0/4  battle sprites       a/0/0/7  party icons
//! ```
//!
//! Black 2 and White 2 keep the same archives and record fields (epigonoi,
//! the same files); their text banks, limits and picture places are others
//! (`Numbers`, as eidos's games/bw2/game_numbers.h).

use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::fs;
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};

use nds::image::{render_cell, Rgba};
use nds::lz::decompress_if_compressed;
use nds::msg::{self, Bank};
use nds::narc::Narc;
use nds::ncer::Ncer;
use nds::ncgr::Ncgr;
use nds::nclr::Palette;
use nds::rom::Rom;
use serde::Serialize;

use crate::game::Game;

const TEXT: &str = "a/0/0/2";
const SPRITES: &str = "a/0/0/4";
const ICONS: &str = "a/0/0/7";
const STATS: &str = "a/0/1/6";
const GROWTH: &str = "a/0/1/7";
const LEVEL_UP: &str = "a/0/1/8";
const MOVES: &str = "a/0/2/1";
const FONTS: &str = "a/0/2/3";
const ITEMS: &str = "a/0/2/4";
const ITEM_ICONS: &str = "a/0/2/5";
const ZONES: &str = "a/0/1/2";

/// What differs between Black and White, and Black 2 and White 2.
struct Numbers {
    items: u16,
    moves: u16,
    /// The first id a mod's own species or form takes (sdk/dex_data.c).
    mod_slot: u16,
    /// The Pokedex's archive, and its records.
    dex: &'static str,
    dex_records: usize,
    /// The picture sets of the Egg and of the first form, and the first
    /// palette of the forms that only change colour.
    egg_set: usize,
    form_set: usize,
    form_palettes: usize,
    /// The first icon's member, the rows of the icon palette table for the
    /// Egg and for the first form, and how many rows it has.
    icon_first: usize,
    egg_row: usize,
    form_row: usize,
    icon_rows: usize,
    text: Banks,
}

/// Text banks (a/0/0/2).
struct Banks {
    items: usize,
    species: usize,
    moves: usize,
    abilities: usize,
    natures: usize,
    types: usize,
    forms: usize,
    trainers: usize,
    /// The place ids from 0, 30001, 40001 and 60001.
    places: [usize; 4],
}

static BLACK: Numbers = Numbers {
    items: 626,
    moves: 559,
    mod_slot: 715,
    dex: "a/0/9/8",
    dex_records: 727,
    egg_set: 650,
    form_set: 652,
    form_palettes: 0x37AD,
    icon_first: 7,
    egg_row: 650,
    form_row: 652,
    icon_rows: 715,
    text: Banks {
        items: 54,
        species: 70,
        moves: 203,
        abilities: 182,
        natures: 24,
        types: 199,
        forms: 244,
        trainers: 11,
        places: [89, 92, 90, 91],
    },
};

static BLACK2: Numbers = Numbers {
    items: 638,
    moves: 559,
    mod_slot: 754,
    dex: "a/0/9/7",
    dex_records: 733,
    egg_set: 683,
    form_set: 685,
    form_palettes: 0x3AB9,
    icon_first: 8,
    egg_row: 685,
    form_row: 687,
    icon_rows: 756,
    text: Banks {
        items: 64,
        species: 90,
        moves: 403,
        abilities: 374,
        natures: 27,
        types: 398,
        forms: 450,
        trainers: 15,
        places: [109, 112, 110, 111],
    },
};

pub const SPECIES_LAST: u16 = 649;
const UNOWN: u16 = 201;
const MANAPHY: u16 = 490;
const ARCEUS: u16 = 493;
const GENESECT: u16 = 649;
const EGG_NAME: usize = 650;
/// The first of the four Drives, in the order of Genesect's forms.
const FIRST_DRIVE: usize = 116;
/// An item id the game never used: its name marks the unused ones.
const UNUSED_ITEM: usize = 113;
/// Black 2's DNA Splicers while Kyurem is fused: the same item to the player
/// as the ones that fuse it (save_edit.rs swaps the two as the game does).
pub const DNA_SPLICERS: [u16; 2] = [628, 629];
const ARM9: u32 = 0x0200_4000;

/// Tables in each cartridge's ARM9 image: the party icons' palettes, the
/// balls, the machines' moves, the item icons and the Pokedex's forms
/// (found with kenon's tools/code-addresses.py and by search, each once).
struct Addresses {
    code: &'static str,
    icon_palette: u32,
    balls: u32,
    machine_moves: u32,
    item_icons: u32,
    dex_forms: u32,
}

const fn at(code: &'static str, a: [u32; 5]) -> Addresses {
    Addresses {
        code,
        icon_palette: a[0],
        balls: a[1],
        machine_moves: a[2],
        item_icons: a[3],
        dex_forms: a[4],
    }
}

const ADDRESSES: &[Addresses] = &[
    at("IRBO", [0x0209_E474, 0x0209_E904, 0x0209_EAA0, 0x0209_EB6C, 0x0209_DE4C]),
    at("IRAO", [0x0209_E48C, 0x0209_E91C, 0x0209_EAB8, 0x0209_EB84, 0x0209_DE64]),
    at("IRBF", [0x0209_E3F4, 0x0209_E884, 0x0209_EA20, 0x0209_EAEC, 0x0209_DDCC]),
    at("IRAF", [0x0209_E40C, 0x0209_E89C, 0x0209_EA38, 0x0209_EB04, 0x0209_DDE4]),
    at("IRBD", [0x0209_E3F4, 0x0209_E884, 0x0209_EA20, 0x0209_EAEC, 0x0209_DDCC]),
    at("IRAD", [0x0209_E40C, 0x0209_E89C, 0x0209_EA38, 0x0209_EB04, 0x0209_DDE4]),
    at("IRBI", [0x0209_E3F4, 0x0209_E884, 0x0209_EA20, 0x0209_EAEC, 0x0209_DDCC]),
    at("IRAI", [0x0209_E40C, 0x0209_E89C, 0x0209_EA38, 0x0209_EB04, 0x0209_DDE4]),
    at("IRBS", [0x0209_E444, 0x0209_E8D4, 0x0209_EA70, 0x0209_EB3C, 0x0209_DE1C]),
    at("IRAS", [0x0209_E45C, 0x0209_E8EC, 0x0209_EA88, 0x0209_EB54, 0x0209_DE34]),
    at("IRBJ", [0x0209_E380, 0x0209_E7AC, 0x0209_E948, 0x0209_EA14, 0x0209_DD58]),
    at("IRAJ", [0x0209_E398, 0x0209_E7C4, 0x0209_E960, 0x0209_EA2C, 0x0209_DD70]),
    // (epigonoi layout/black2 and layout/white2, symbols.tsv)
    at("IREO", [0x0209_054C, 0x0209_0AE8, 0x0209_0C84, 0x0209_0D50, 0x0208_F91C]),
    at("IRDO", [0x0209_0578, 0x0209_0B14, 0x0209_0CB0, 0x0209_0D7C, 0x0208_F948]),
];

fn u16_at(b: &[u8], o: usize) -> u16 {
    b.get(o..o + 2).map_or(0, |b| u16::from_le_bytes([b[0], b[1]]))
}

fn u32_at(b: &[u8], o: usize) -> u32 {
    b.get(o..o + 4)
        .map_or(0, |b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]))
}

/// One enabled mod, in load order.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Layer {
    pub root: PathBuf,
    /// The mod's name in the files beside a save (sdk/dex_save.c, owners):
    /// its folder name, each character outside `[A-Za-z0-9._-]` a `_`.
    pub name: String,
}

fn layer(root: PathBuf) -> Layer {
    let folder = root.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    // eidos cuts and replaces bytes, not characters
    let name = folder
        .bytes()
        .take(70)
        .map(|b| if b.is_ascii_alphanumeric() || b"._-".contains(&b) { b as char } else { '_' })
        .collect();
    Layer { root, name }
}

/// What a mod folder has for the species and the moves the game does not
/// have itself.
pub struct Added {
    species: BTreeSet<usize>,
    moves: BTreeSet<usize>,
    /// It ships an archive whole: what it adds is not known from here.
    whole: bool,
}

impl Added {
    pub fn of(root: &Path, game: Game) -> Added {
        let num = if game.sequel() { &BLACK2 } else { &BLACK };
        let past = |rel: &str, first: usize| -> BTreeSet<usize> {
            let files = fs::read_dir(root.join(rel)).into_iter().flatten().flatten();
            files.filter_map(|e| member_index(&e.file_name().to_string_lossy())).filter(|&i| i >= first).collect()
        };
        Added {
            species: past(STATS, num.mod_slot as usize),
            moves: past(MOVES, num.moves as usize + 1),
            whole: [STATS, MOVES].iter().any(|rel| root.join(rel).is_file()),
        }
    }

    pub fn any(&self) -> bool {
        !self.species.is_empty() || !self.moves.is_empty()
    }
}

/// The Pokemon of a save that are of a species, or know a move, that neither
/// the game nor a mod that is on has (sdk/save_lock.c asks the same before the
/// game opens it).
#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct Needs {
    pub count: usize,
    /// The first three names.
    pub names: Vec<String>,
    /// The mod of the profile that has them and is off, "" when there is none.
    pub from: String,
}

/// `on`: the mods the game loads; `off`: the profile's others, a name and a
/// folder each. None when nothing is missing, or when that is not certain.
pub fn needs(raw: Vec<u8>, on: &[Layer], off: &[(String, PathBuf)], game: Game) -> Option<Needs> {
    let num = if game.sequel() { &BLACK2 } else { &BLACK };
    let mut mons = crate::save_edit::contents(raw)?;
    let added = |m: &(u16, [u16; 4], String)| m.0 >= num.mod_slot || m.1.iter().any(|&v| v > num.moves);
    mons.retain(added); // (none in a save of the plain game: no mod is read)
    if mons.is_empty() {
        return None;
    }
    let have: Vec<Added> = on.iter().map(|l| Added::of(&l.root, game)).collect();
    if have.iter().any(|a| a.whole) {
        return None;
    }
    let species = |id: u16| id >= num.mod_slot && !have.iter().any(|a| a.species.contains(&(id as usize)));
    let mv = |id: u16| id > num.moves && !have.iter().any(|a| a.moves.contains(&(id as usize)));
    mons.retain(|m| species(m.0) || m.1.iter().any(|&v| mv(v)));
    let first = mons.first()?;
    let has = |a: &Added| {
        if species(first.0) { a.species.contains(&(first.0 as usize)) } else { first.1.iter().any(|&v| mv(v) && a.moves.contains(&(v as usize))) }
    };
    let from = off.iter().find(|(_, root)| has(&Added::of(root, game))).map(|m| m.0.clone()).unwrap_or_default();
    let mut names: Vec<String> = Vec::new();
    for m in &mons {
        if names.len() < 3 && !m.2.is_empty() && !names.contains(&m.2) {
            names.push(m.2.clone());
        }
    }
    Some(Needs { count: mons.len(), names, from })
}

/// The lines `key = value` of a text table, comments left out.
fn rows(text: &str) -> impl Iterator<Item = (&str, &str)> {
    text.lines().filter_map(|l| {
        let l = l.split('#').next().unwrap_or("");
        let (k, v) = l.split_once('=')?;
        Some((k.trim(), v.trim()))
    })
}

fn number(s: &str) -> Option<u32> {
    match s.strip_prefix("0x").or_else(|| s.strip_prefix("0X")) {
        Some(h) => u32::from_str_radix(h, 16).ok(),
        None => s.parse().ok(),
    }
}

/// The mods the game loads for a profile, in its order: the folders of
/// `mods/` by their manifest's `order`, then the player's own list
/// (`<saves>/mods.ini`, sdk/mod_menu.c) where it names them.
pub fn layers(profile: &Path, saves: &Path, game: &str) -> Vec<Layer> {
    let mut list: Vec<(i32, PathBuf)> = crate::mods::list_in(profile, "")
        .into_iter()
        .filter(|m| m.enabled && m.games.iter().any(|g| g == game))
        .map(|m| (m.order, profile.join("mods").join(&m.folder)))
        .collect();
    list.sort_by_key(|(_, p)| p.file_name().map(|n| n.to_string_lossy().to_lowercase()));
    list.sort_by_key(|(o, _)| *o);

    let plain = |p: &str| p.replace('\\', "/").trim_end_matches('/').to_lowercase();
    // root -> (enabled, place)
    let mut record: Vec<(String, bool, Option<u32>)> = Vec::new();
    for (k, v) in rows(&fs::read_to_string(saves.join("mods.ini")).unwrap_or_default()) {
        match (k, record.last_mut()) {
            ("root", _) => record.push((plain(v), false, None)),
            ("enabled", Some(r)) => r.1 = v.parse::<i32>().is_ok_and(|n| n != 0),
            ("order", Some(r)) => r.2 = v.parse().ok(),
            _ => {}
        }
    }
    let of = |p: &Path| record.iter().find(|r| r.0 == plain(&p.to_string_lossy()));
    let mut out: Vec<PathBuf> =
        list.into_iter().map(|(_, p)| p).filter(|p| of(p).is_none_or(|r| r.1)).collect();
    out.sort_by_key(|p| of(p).and_then(|r| r.2).map_or((0, 0), |n| (1, n)));
    out.into_iter().map(layer).collect()
}

/// An archive with the mods' members over it.
struct Archive {
    base: Option<Narc>,
    over: BTreeMap<usize, PathBuf>,
    /// The mod (its place in the layers) each member of `over` comes from.
    owner: BTreeMap<usize, usize>,
    /// Text line files, in the order they apply: bank, file.
    lines: Vec<(usize, PathBuf)>,
}

impl Archive {
    fn len(&self) -> usize {
        let last = self.over.keys().next_back().map_or(0, |i| i + 1);
        self.base.as_ref().map_or(0, |b| b.len()).max(last)
    }

    fn raw(&self, i: usize) -> Option<Vec<u8>> {
        if let Some(p) = self.over.get(&i) {
            return fs::read(p).ok();
        }
        self.base.as_ref()?.raw(i).ok().map(|b| b.to_vec())
    }

    fn data(&self, i: usize) -> Option<Vec<u8>> {
        let raw = self.raw(i).filter(|r| !r.is_empty())?;
        Some(decompress_if_compressed(&raw).into_owned())
    }

    /// A member that holds something (a female sheet a species has).
    fn has(&self, i: usize) -> bool {
        self.raw(i).is_some_and(|r| !r.is_empty())
    }
}

/// `<index>` or `<index>.<ext>` (one extension): a member's index.
fn member_index(name: &str) -> Option<usize> {
    let (stem, ext) = name.split_once('.').unwrap_or((name, ""));
    if ext.contains('.') || stem.is_empty() || !stem.bytes().all(|b| b.is_ascii_digit()) {
        return None;
    }
    stem.parse().ok().filter(|&n: &usize| n < 0xFFFF)
}

/// `<bank>.msg` or `<bank>.<lang>.msg`: the bank, and whether the file is
/// for one language. None for another language's.
fn line_file(name: &str, lang: &str) -> Option<(usize, bool)> {
    let stem = name.strip_suffix(".msg")?;
    let (bank, l) = stem.split_once('.').map_or((stem, None), |(b, l)| (b, Some(l)));
    if l.is_some_and(|l| l != lang) || bank.is_empty() || !bank.bytes().all(|b| b.is_ascii_digit()) {
        return None;
    }
    Some((bank.parse().ok()?, l.is_some()))
}

fn open_archive(rom: &Rom, layers: &[Layer], rel: &str, lang: &str) -> Archive {
    // the last mod that ships the whole file
    let whole = layers.iter().rposition(|l| l.root.join(rel).is_file());
    let bytes = match whole {
        Some(i) => fs::read(layers[i].root.join(rel)).ok(),
        None => rom.file(rel).ok(),
    };
    let mut a = Archive {
        base: bytes.and_then(|b| Narc::parse(b).ok()),
        over: BTreeMap::new(),
        owner: BTreeMap::new(),
        lines: Vec::new(),
    };
    for (n, l) in layers.iter().enumerate().skip(whole.map_or(0, |i| i + 1)) {
        let mut lines: Vec<(usize, bool, PathBuf)> = Vec::new();
        for e in fs::read_dir(l.root.join(rel)).into_iter().flatten().flatten() {
            let path = e.path();
            if !path.is_file() {
                continue;
            }
            let name = e.file_name().to_string_lossy().into_owned();
            if name.ends_with(".msg") {
                if let Some((bank, own)) = line_file(&name, lang) {
                    lines.push((bank, own, path));
                }
            } else if let Some(i) = member_index(&name) {
                a.over.insert(i, path);
                a.owner.insert(i, n);
            }
        }
        lines.sort();
        a.lines.extend(lines.into_iter().map(|(bank, _, p)| (bank, p)));
    }
    a
}

/// The units of each line of a text bank, the mods' lines in place.
fn bank_lines(text: &Archive, bank: usize) -> Vec<Vec<u16>> {
    let mut out: Vec<Vec<u16>> = text
        .data(bank)
        .and_then(|d| Bank::parse(&d).ok())
        .map(|b| b.messages().iter().map(|m| m.units.clone()).collect())
        .unwrap_or_default();
    for (_, path) in text.lines.iter().filter(|(b, _)| *b == bank) {
        let Ok(file) = fs::read_to_string(path) else { continue };
        for l in file.trim_start_matches('\u{feff}').lines() {
            if l.trim_start().starts_with('#') {
                continue;
            }
            let Some((k, v)) = l.split_once('=') else { continue };
            let Some(i) = number(k.trim()).map(|n| n as usize).filter(|&n| n < 0xFFFF) else { continue };
            if let Ok(units) = msg::parse(v.strip_prefix(' ').unwrap_or(v), None) {
                if out.len() <= i {
                    out.resize(i + 1, Vec::new());
                }
                out[i] = units;
            }
        }
    }
    out
}

/// The text of a line. None when it holds a control code (a name filled in
/// while the game runs) or nothing.
fn plain(units: &[u16]) -> Option<String> {
    let chars = msg::unpack(units, None).unwrap_or_else(|| units.to_vec());
    if chars.iter().any(|&c| c == msg::CONTROL || c == 0xFFFE) {
        return None;
    }
    let s = String::from_utf16_lossy(&chars).trim().to_string();
    (!s.is_empty()).then_some(s)
}

fn names(lines: &[Vec<u16>]) -> Vec<String> {
    lines.iter().map(|l| plain(l).unwrap_or_default()).collect()
}

/// A stats record (0x3C bytes), and the Abilities a mod gives it past a byte
/// (species_abilities.txt).
#[derive(Clone)]
pub struct Stats(Vec<u8>, Option<[u16; 3]>);

impl Stats {
    fn byte(&self, o: usize) -> u8 {
        self.0.get(o).copied().unwrap_or(0)
    }
    /// HP, Attack, Defense, Speed, Special Attack, Special Defense.
    pub fn base(&self) -> [u8; 6] {
        std::array::from_fn(|i| self.byte(i))
    }
    pub fn gender_ratio(&self) -> u8 {
        self.byte(0x12)
    }
    pub fn egg_steps(&self) -> u8 {
        self.byte(0x13)
    }
    pub fn friendship(&self) -> u8 {
        self.byte(0x14)
    }
    pub fn growth(&self) -> u8 {
        self.byte(0x15)
    }
    /// The first, the second (0 for none) and the hidden Ability.
    pub fn abilities(&self) -> [u16; 3] {
        self.1.unwrap_or([0x18, 0x19, 0x1A].map(|o| self.byte(o) as u16))
    }
    fn form_stats(&self) -> u16 {
        u16_at(&self.0, 0x1C)
    }
    fn form_sprite(&self) -> u16 {
        u16_at(&self.0, 0x1E)
    }
    pub fn form_count(&self) -> u8 {
        self.byte(0x20)
    }
    /// The forms differ in colour alone.
    fn form_shared(&self) -> bool {
        self.byte(0x21) & 0x80 != 0
    }
}

/// An entry of a list to choose from.
#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct Named {
    pub id: u16,
    pub name: String,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct ItemEntry {
    pub id: u16,
    pub name: String,
    pub pocket: u8,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct MoveEntry {
    pub id: u16,
    pub name: String,
    pub pp: u8,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct NatureEntry {
    pub id: u8,
    pub name: String,
    /// The stat it raises and the one it lowers, 1 Attack, 2 Defense,
    /// 3 Speed, 4 Special Attack, 5 Special Defense; the same: none.
    pub up: u8,
    pub down: u8,
}

/// What the editor's lists offer.
#[derive(Debug, Clone, Serialize)]
pub struct Lists {
    pub species: Vec<Named>,
    pub items: Vec<ItemEntry>,
    pub moves: Vec<MoveEntry>,
    pub abilities: Vec<Named>,
    pub natures: Vec<NatureEntry>,
    pub balls: Vec<ItemEntryBall>,
    pub places: Vec<Named>,
    /// The names of the two player characters, the boy's first.
    pub players: [String; 2],
}

/// A ball: the id a Pokemon keeps, and the item it is.
#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct ItemEntryBall {
    pub id: u8,
    pub item: u16,
    pub name: String,
}

/// Where a form's pictures are.
struct FormPlace {
    at: usize,
    /// A mod's own form.
    added: bool,
    /// It has the species' sheet, in other colours.
    shared: bool,
}

pub struct GameData {
    rom: Rom,
    /// The ROM's game.
    pub game: Game,
    num: &'static Numbers,
    pub layers: Vec<Layer>,
    lang: &'static str,
    arm9: Vec<u8>,
    addr: &'static Addresses,
    archives: Mutex<HashMap<&'static str, Arc<Archive>>>,
    pub species_limit: u16,
    pub item_limit: u16,
    pub move_limit: u16,
    species_names: Vec<Vec<u16>>,
    egg_name: Vec<u16>,
    items: Vec<String>,
    moves: Vec<String>,
    abilities: Vec<String>,
    natures: Vec<String>,
    types: Vec<String>,
    players: [String; 2],
    forms: Vec<String>,
    places: [Vec<String>; 4],
    growth: Vec<Vec<u32>>,
    species: BTreeSet<u16>,
    /// Abilities by species and form (sdk/species_ability.c).
    own_abilities: BTreeMap<(u16, u8), [u16; 3]>,
    balls: BTreeMap<u8, u16>,
    /// The TMs mods add: TM number to item.
    added_tms: BTreeMap<u16, u16>,
    icon_rows: BTreeMap<usize, (u8, u8)>,
    item_icon_rows: BTreeMap<u16, (usize, usize)>,
    dex_forms: Vec<(u16, u16)>,
    dex_chain: Vec<u8>,
    glyphs: Option<Vec<bool>>,
}

impl GameData {
    /// `lang` is the mods' code for the game's language (en, fr, de, it, es).
    pub fn open(rom_path: &Path, layers: Vec<Layer>, lang: &'static str) -> Result<Self, String> {
        let rom = Rom::open(rom_path).map_err(|e| format!("Could not read the ROM: {e}"))?;
        let code = rom.identity.game_code.clone();
        let addr = ADDRESSES
            .iter()
            .find(|a| a.code == code)
            .ok_or("The save editor cannot read this ROM.")?;
        let game = Game::from_code(&code).unwrap_or(Game::Black);
        let num = if game.sequel() { &BLACK2 } else { &BLACK };
        let arm9 = rom.arm9().map_err(|e| format!("Could not read the ROM: {e}"))?;
        let mut g = GameData {
            rom,
            game,
            num,
            layers,
            lang,
            arm9,
            addr,
            archives: Mutex::new(HashMap::new()),
            species_limit: SPECIES_LAST,
            item_limit: num.items,
            move_limit: num.moves,
            species_names: Vec::new(),
            egg_name: Vec::new(),
            items: Vec::new(),
            moves: Vec::new(),
            abilities: Vec::new(),
            natures: Vec::new(),
            types: Vec::new(),
            forms: Vec::new(),
            places: Default::default(),
            players: Default::default(),
            growth: Vec::new(),
            species: BTreeSet::new(),
            own_abilities: BTreeMap::new(),
            balls: BTreeMap::new(),
            added_tms: BTreeMap::new(),
            icon_rows: BTreeMap::new(),
            item_icon_rows: BTreeMap::new(),
            dex_forms: Vec::new(),
            dex_chain: Vec::new(),
            glyphs: None,
        };
        g.read_mod_tables();
        g.read_text(code.ends_with('J'));
        g.read_records()?;
        Ok(g)
    }

    fn archive(&self, rel: &'static str) -> Arc<Archive> {
        let mut map = self.archives.lock().unwrap();
        map.entry(rel)
            .or_insert_with(|| Arc::new(open_archive(&self.rom, &self.layers, rel, self.lang)))
            .clone()
    }

    /// A table in the ARM9 image.
    fn table(&self, address: u32, len: usize) -> &[u8] {
        let o = (address - ARM9) as usize;
        self.arm9.get(o..o + len).unwrap_or(&[])
    }

    /// The limits and tables of the mods, a later mod's row winning
    /// (sdk/bw_limits.c; a limit is the highest one declared).
    fn read_mod_tables(&mut self) {
        self.balls = self
            .table(self.addr.balls, 25 * 4)
            .chunks_exact(4)
            .map(|row| (u16_at(row, 2) as u8, u16_at(row, 0)))
            .collect();
        for root in self.layers.iter().map(|l| l.root.clone()).collect::<Vec<_>>() {
            let manifest = fs::read_to_string(root.join(eidos_mod::manifest::MANIFEST)).unwrap_or_default();
            for (k, v) in rows(&manifest) {
                let Some(v) = number(v) else { continue };
                let (limit, top) = match k {
                    "limit.species" => (&mut self.species_limit, 2047),
                    "limit.items" => (&mut self.item_limit, 0xFFFE),
                    "limit.moves" => (&mut self.move_limit, 0xFFFE),
                    _ => continue,
                };
                *limit = (*limit).max(v.min(top) as u16);
            }
            let table = |name: &str| fs::read_to_string(root.join("eidos/tables").join(name)).unwrap_or_default();
            for (k, v) in rows(&table("machine_items.txt")) {
                let tm = k.strip_prefix("TM").and_then(number).filter(|n| (96..=122).contains(n));
                if let (Some(tm), Some(item)) = (tm, number(v)) {
                    self.added_tms.insert(tm as u16, item as u16);
                }
            }
            for (k, v) in rows(&table("balls.txt")) {
                let ball = v.split_whitespace().find_map(|w| w.strip_prefix("ball=")).and_then(number);
                if let (Some(item), Some(ball)) = (number(k), ball.filter(|b| (26..=255).contains(b))) {
                    self.balls.insert(ball as u8, item as u16);
                }
            }
            for (k, v) in rows(&table("species_abilities.txt")) {
                let (species, form) = k.split_once('.').unwrap_or((k, "0"));
                let own: Option<Vec<u16>> = v
                    .split(|c: char| c == ',' || c.is_whitespace())
                    .filter(|w| !w.is_empty())
                    .map(|w| w.parse().ok().filter(|&n| n != 0xFFFF))
                    .collect();
                let own = own.and_then(|o| <[u16; 3]>::try_from(o).ok()).filter(|o| o[0] != 0);
                if let (Ok(species @ 1..=2047), Ok(form), Some(own)) = (species.parse(), form.parse(), own) {
                    self.own_abilities.insert((species, form), own);
                }
            }
            for (k, v) in rows(&table("icon_palette.txt")) {
                let mut w = v.split_whitespace().filter_map(number);
                if let (Some(i), Some(m)) = (number(k), w.next()) {
                    let f = w.next().unwrap_or(m);
                    self.icon_rows.insert(i as usize, (m as u8 & 15, f as u8 & 15));
                }
            }
            for (k, v) in rows(&table("item_icons.txt")) {
                let mut w = v.split(|c: char| c == ',' || c.is_whitespace()).filter_map(number);
                if let (Some(i), Some(chr), Some(pal)) = (number(k), w.next(), w.next()) {
                    self.item_icon_rows.insert(i as u16, (chr as usize, pal as usize));
                }
            }
        }
    }

    fn read_text(&mut self, japanese: bool) {
        let t = self.archive(TEXT);
        let b = &self.num.text;
        let extra = usize::from(japanese); // one more bank before these
        self.species_names = bank_lines(&t, b.species);
        self.egg_name = self.species_names.get(EGG_NAME).cloned().unwrap_or_default();
        self.items = names(&bank_lines(&t, b.items));
        self.moves = names(&bank_lines(&t, b.moves + extra));
        self.abilities = names(&bank_lines(&t, b.abilities));
        self.natures = names(&bank_lines(&t, b.natures + extra));
        self.types = names(&bank_lines(&t, b.types));
        self.forms = names(&bank_lines(&t, b.forms));
        // the partners of the Battle Subway and of the World Tournament: the
        // player's character that was not chosen, under its own name
        let trainers = names(&bank_lines(&t, b.trainers + 3 * extra));
        let players = if self.game.sequel() { ["Nate", "Rosa"] } else { ["Hilbert", "Hilda"] };
        self.players = [(300, players[0]), (303, players[1])]
            .map(|(i, name)| trainers.get(i).filter(|n| !n.is_empty()).cloned().unwrap_or(name.into()));
        self.places = b.places.map(|b| names(&bank_lines(&t, b)));
    }

    fn read_records(&mut self) -> Result<(), String> {
        let g = self.archive(GROWTH);
        self.growth = (0..g.len())
            .map(|i| {
                g.data(i)
                    .unwrap_or_default()
                    .chunks_exact(4)
                    .map(|b| u32_at(b, 0))
                    .collect()
            })
            .collect();
        if self.growth.is_empty() || self.growth[0].len() < 101 {
            return Err("Could not read the ROM's growth tables.".into());
        }
        // the game's species, then each slot a mod gives stats,
        // unless it is a form of another species
        let stats = self.archive(STATS);
        let mut set: BTreeSet<u16> = (1..=SPECIES_LAST).collect();
        // (as files of their own, or in an archive a mod ships whole)
        let added = self.num.mod_slot as usize..stats.len().min(self.species_limit as usize + 1);
        set.extend(added.filter(|&i| stats.has(i)).map(|i| i as u16));
        let mut slots = BTreeSet::new();
        for &s in &set {
            let r = Stats(stats.data(s as usize).unwrap_or_default(), None);
            if r.form_stats() >= self.num.mod_slot && r.form_count() > 1 {
                slots.extend((0..r.form_count() as u16 - 1).map(|k| r.form_stats() + k));
            }
        }
        self.species = set.difference(&slots).copied().collect();
        let rows: Vec<(u16, u16)> = self
            .table(self.addr.dex_forms, 32 * 4)
            .chunks_exact(4)
            .map(|r| (u16_at(r, 0), u16_at(r, 2)))
            .take_while(|r| r.0 != 0)
            .collect();
        self.dex_forms = rows;
        self.dex_chain = self.archive(self.num.dex).data(0).unwrap_or_default();
        self.glyphs = font_glyphs(&self.archive(FONTS));
        Ok(())
    }

    // ------------------------------------------------------------------
    // Names
    // ------------------------------------------------------------------

    /// A species' name as the game stores it in a nickname.
    pub fn species_units(&self, species: u16) -> Vec<u16> {
        self.species_names.get(species as usize).cloned().unwrap_or_default()
    }

    pub fn egg_units(&self) -> &[u16] {
        &self.egg_name
    }

    fn or_number(name: Option<&String>, id: u32) -> String {
        name.filter(|n| !n.is_empty()).cloned().unwrap_or_else(|| format!("No. {id}"))
    }

    pub fn species_name(&self, id: u16) -> String {
        let name = self.species_names.get(id as usize).and_then(|l| plain(l));
        let known = self.is_species(id);
        Self::or_number(name.as_ref().filter(|_| known), id as u32)
    }

    pub fn item_name(&self, id: u16) -> String {
        Self::or_number(self.items.get(id as usize).filter(|_| self.is_item(id)), id as u32)
    }

    pub fn move_name(&self, id: u16) -> String {
        Self::or_number(self.moves.get(id as usize), id as u32)
    }

    pub fn ability_name(&self, id: u16) -> String {
        Self::or_number(self.abilities.get(id as usize), id as u32)
    }

    /// The bank and line of a place id (event_id.c, PLACE_NAME_GetBank).
    pub fn place_name(&self, id: u16) -> String {
        let (bank, line) = match id {
            0..=30000 => (0, id),
            30001..=40000 => (1, id - 30001),
            40001..=60000 => (2, id - 40001),
            _ => (3, id - 60001),
        };
        Self::or_number(self.places[bank].get(line as usize), id as u32)
    }

    /// The place name id of a zone (its header, 48 bytes each).
    pub fn zone_place(&self, zone: u16) -> u16 {
        let z = self.archive(ZONES).data(0).unwrap_or_default();
        u16_at(&z, zone as usize * 48 + 0x1A) & 0x3FF
    }

    /// Whether the game's font has a glyph for each character (the game
    /// draws a missing one as a question mark).
    pub fn has_glyphs(&self, units: &[u16]) -> bool {
        match &self.glyphs {
            Some(g) => units.iter().all(|&u| g[u as usize]),
            None => true,
        }
    }

    // ------------------------------------------------------------------
    // Records
    // ------------------------------------------------------------------

    pub fn is_species(&self, id: u16) -> bool {
        self.species.contains(&id)
    }

    pub fn is_item(&self, id: u16) -> bool {
        id != 0
            && id <= self.item_limit
            && self.items.get(id as usize).is_some_and(|n| !n.is_empty() && Some(n) != self.items.get(UNUSED_ITEM))
            && self.archive(ITEMS).has(id as usize)
    }

    pub fn is_move(&self, id: u16) -> bool {
        id != 0 && id <= self.move_limit && self.archive(MOVES).has(id as usize)
    }

    pub fn is_ability(&self, id: u16) -> bool {
        id != 0 && self.abilities.get(id as usize).is_some_and(|n| !n.is_empty())
    }

    pub fn is_ball(&self, id: u8) -> bool {
        self.balls.contains_key(&id)
    }

    pub fn is_place(&self, id: u16) -> bool {
        self.places().iter().any(|p| p.id == id)
    }

    /// The stats record of a species' form (poke_personal.c).
    pub fn stats(&self, species: u16, form: u8) -> Stats {
        let a = self.archive(STATS);
        let id = if matches!(species, 650 | 651) { 0 } else { species };
        let line = |form: u8| self.own_abilities.get(&(species, form)).copied();
        let own = Stats(a.data(id as usize).unwrap_or_default(), line(form));
        if form == 0 || own.form_stats() == 0 || own.form_count() <= form {
            return own;
        }
        Stats(a.data(own.form_stats() as usize + form as usize - 1).unwrap_or_default(), line(form))
    }

    /// Experience for a level, 1 to 100.
    pub fn exp_for(&self, growth: u8, level: u8) -> u32 {
        let t = self.growth.get(growth as usize).unwrap_or(&self.growth[0]);
        t.get(level as usize).copied().unwrap_or(0)
    }

    /// The level some experience is (poke_tool.c, CalcLevelFromExp).
    pub fn level_of(&self, growth: u8, exp: u32) -> u8 {
        (2..=100).take_while(|&l| self.exp_for(growth, l) <= exp).last().unwrap_or(1)
    }

    pub fn move_pp(&self, id: u16) -> u8 {
        self.archive(MOVES).data(id as usize).map_or(0, |r| r.get(5).copied().unwrap_or(0))
    }

    /// The most PP a move has with some PP Ups (waza_tool.c).
    pub fn max_pp(&self, id: u16, ups: u8) -> u8 {
        let base = self.move_pp(id) as u32;
        (base + ups as u32 * (base * 20) / 100) as u8
    }

    /// An item's pocket: 0 Items, 1 Medicine, 2 TMs and HMs, 3 Berries,
    /// 4 Key Items.
    pub fn pocket(&self, item: u16) -> Option<u8> {
        let r = self.archive(ITEMS).data(item as usize)?;
        Some((u16_at(&r, 8) >> 7 & 15) as u8).filter(|&p| p < 5)
    }

    /// The machine bit of an item (FILE_UTIL_GetId): TM01 to TM95 0 to 94,
    /// the HMs 95 to 100, then the TMs mods add.
    fn machine_bit(&self, item: u16) -> Option<u16> {
        match item {
            0x26A..=0x26C => Some(item - 0x20E),
            0x1A4..=0x1A9 => Some(item - 0x145),
            0x148..=0x1A3 => Some(item - 0x148),
            _ => self.added_tms.iter().find(|(_, &i)| i == item).map(|(tm, _)| tm + 5),
        }
    }

    /// Whether a mod adds this TM.
    pub fn is_added_tm(&self, item: u16) -> bool {
        self.added_tms.values().any(|&i| i == item)
    }

    /// An item's place in the TM pocket: the TMs by number, the HMs, then
    /// anything else (sdk/machines.c).
    pub fn machine_order(&self, item: u16) -> u32 {
        match self.machine_bit(item) {
            None => u32::MAX,
            Some(b) if b < 95 => b as u32,
            Some(b) if b <= 100 => 1000 + b as u32,
            Some(b) => b as u32 - 6,
        }
    }

    /// The move a machine teaches.
    pub fn machine_move(&self, item: u16) -> Option<u16> {
        let bit = self.machine_bit(item)?;
        // the table is in item order: TM01 to TM92, the HMs, TM93 to TM95
        let row = match bit {
            0..=91 => bit,
            92..=94 => bit + 6,
            95..=100 => bit - 3,
            _ => bit,
        };
        let mut id = if bit <= 100 {
            u16_at(self.table(self.addr.machine_moves, 101 * 2), row as usize * 2)
        } else {
            0
        };
        let name = |b: u16| match b {
            0..=94 => format!("TM{:02}", b + 1),
            95..=100 => format!("HM{:02}", b - 94),
            _ => format!("TM{}", b - 5),
        };
        for l in &self.layers {
            let text = fs::read_to_string(l.root.join("eidos/tables/machine_moves.txt")).unwrap_or_default();
            let row = rows(&text).filter(|(k, _)| *k == name(bit)).find_map(|(_, v)| number(v));
            id = row.map_or(id, |v| v as u16);
        }
        (id != 0).then_some(id)
    }

    /// The moves a species has at a level when it is made
    /// (POKE_TOOL_SetBoxDefaultMoves).
    pub fn default_moves(&self, species: u16, form: u8, level: u8) -> Vec<u16> {
        let own = self.stats(species, 0);
        let id = if form == 0 || own.form_stats() == 0 || own.form_count() <= form {
            species as usize
        } else {
            own.form_stats() as usize + form as usize - 1
        };
        let list = self.archive(LEVEL_UP).data(id).unwrap_or_default();
        let mut out: Vec<u16> = Vec::new();
        for r in list.chunks_exact(4) {
            let (mv, at) = (u16_at(r, 0), u16_at(r, 2));
            if mv == 0xFFFF || at > level as u16 {
                break;
            }
            if !out.contains(&mv) {
                if out.len() == 4 {
                    out.remove(0);
                }
                out.push(mv);
            }
        }
        out
    }

    /// The mod that keeps a species' or an added TM's save data: the last
    /// one that ships its record.
    pub fn owner(&self, item: bool, id: u16) -> Option<&str> {
        // (every mod with the member counts, also one before a whole file)
        let rel = if item { ITEMS } else { STATS };
        self.layers
            .iter()
            .rev()
            .find(|l| {
                fs::read_dir(l.root.join(rel))
                    .into_iter()
                    .flatten()
                    .flatten()
                    .any(|e| member_index(&e.file_name().to_string_lossy()) == Some(id as usize))
            })
            .map(|l| l.name.as_str())
    }

    // ------------------------------------------------------------------
    // Forms
    // ------------------------------------------------------------------

    /// How many forms a species has, 1 for none.
    pub fn form_count(&self, species: u16) -> u8 {
        self.stats(species, 0).form_count().max(1)
    }

    /// The record of the Pokedex data a form is (its name's line).
    fn dex_record(&self, species: u16, form: u8) -> usize {
        let first = self.num.mod_slot;
        let slot = |id: u16| if id < first { id as usize } else { self.num.dex_records + (id - first) as usize };
        let own = self.stats(species, 0);
        if form == 0 {
            return slot(species);
        }
        if own.form_stats() >= first && own.form_count() > 1 {
            return slot(own.form_stats() + form as u16 - 1);
        }
        let mut at = species as usize;
        for _ in 0..form {
            at = u16_at(&self.dex_chain, at * 2) as usize;
        }
        at
    }

    /// A form's name; "" for a species with one form.
    pub fn form_name(&self, species: u16, form: u8) -> String {
        if self.form_count(species) < 2 {
            return String::new();
        }
        // The game has no text for these three: Unown's letters, and the
        // Plate or Drive that sets the form.
        let made = match species {
            UNOWN if form < 26 => Some(((b'A' + form) as char).to_string()),
            UNOWN if form == 26 => Some("!".into()),
            UNOWN if form == 27 => Some("?".into()),
            ARCEUS => self.types.get(form as usize).cloned(),
            GENESECT if (1..5).contains(&form) => self.items.get(FIRST_DRIVE + form as usize - 1).cloned(),
            _ => None,
        };
        let name = made
            .or_else(|| self.forms.get(self.dex_record(species, form)).cloned())
            .filter(|n| !n.is_empty());
        name.unwrap_or_else(|| format!("{}", form as u32 + 1))
    }

    /// The rows of the game's own Pokedex form list: species, forms.
    pub fn dex_form_rows(&self) -> &[(u16, u16)] {
        &self.dex_forms
    }

    /// The forms the Pokedex keeps for a species (sdk/dex_save.c).
    pub fn dex_form_count(&self, species: u16) -> u16 {
        let own = self.stats(species, 0);
        let table = self.dex_forms.iter().find(|r| r.0 == species).map_or(0, |r| r.1);
        let added = if own.form_stats() >= self.num.mod_slot { own.form_count() as u16 } else { 0 };
        table.max(added).max(1)
    }

    // ------------------------------------------------------------------
    // Lists
    // ------------------------------------------------------------------

    fn places(&self) -> Vec<Named> {
        let mut out = Vec::new();
        for (list, first) in self.places.iter().zip([0u32, 30001, 40001, 60001]) {
            // the line of dashes is the empty place
            let none = &self.places[0][0];
            out.extend(
                list.iter()
                    .enumerate()
                    .filter(|(_, n)| !n.is_empty() && *n != none)
                    .map(|(i, n)| Named { id: (first + i as u32) as u16, name: n.clone() }),
            );
        }
        out
    }

    pub fn lists(&self) -> Lists {
        let nature = |i: usize| {
            // the ROM's table in rows of five: up by row, down by column
            NatureEntry { id: i as u8, name: self.natures[i].clone(), up: (i / 5 + 1) as u8, down: (i % 5 + 1) as u8 }
        };
        Lists {
            species: self.species.iter().map(|&id| Named { id, name: self.species_name(id) }).collect(),
            items: (1..=self.item_limit)
                .filter(|&id| self.is_item(id) && !(self.game.sequel() && id == DNA_SPLICERS[1]))
                .filter_map(|id| {
                    let pocket = self.pocket(id)?;
                    let mut name = self.item_name(id);
                    if let Some(mv) = self.machine_move(id) {
                        name = format!("{name} {}", self.move_name(mv));
                    }
                    Some(ItemEntry { id, name, pocket })
                })
                .collect(),
            moves: (1..=self.move_limit)
                .filter(|&id| self.is_move(id))
                .map(|id| MoveEntry { id, name: self.move_name(id), pp: self.move_pp(id) })
                .collect(),
            abilities: (1..self.abilities.len().min(0xFFFF) as u16)
                .filter(|&id| self.is_ability(id))
                .map(|id| Named { id, name: self.ability_name(id) })
                .collect(),
            natures: (0..self.natures.len().min(25)).map(nature).collect(),
            balls: self
                .balls
                .iter()
                .map(|(&id, &item)| ItemEntryBall { id, item, name: self.item_name(item) })
                .collect(),
            places: self.places(),
            players: self.players.clone(),
        }
    }

    // ------------------------------------------------------------------
    // Pictures
    // ------------------------------------------------------------------

    /// The place of a form's own pictures: the form's number among the
    /// game's, or the slot of a mod's.
    fn form_place(&self, species: u16, form: u8) -> Option<FormPlace> {
        let own = self.stats(species, 0);
        if form == 0 || form >= own.form_count() {
            return None;
        }
        let first = own.form_sprite();
        let at = first as usize + form as usize - 1;
        Some(FormPlace { at, added: first >= self.num.mod_slot, shared: own.form_shared() })
    }

    /// The party icon, the 32x32 first picture (poke_tool_ext.c).
    pub fn icon(&self, species: u16, form: u8, female: bool, egg: bool) -> Option<Rgba> {
        let a = self.archive(ICONS);
        let n = self.num;
        // the picture's place, and its row in the table of palettes
        let (index, row) = if egg {
            let m = usize::from(species == MANAPHY);
            (n.egg_set + m, n.egg_row + m)
        } else {
            match self.form_place(species, form).filter(|f| !f.shared) {
                None => (species as usize, species as usize),
                Some(f) if f.added => (f.at, f.at),
                Some(f) => (n.form_set + f.at, n.form_row + f.at),
            }
        };
        let member = index * 2 + n.icon_first;
        let female = female && !egg && a.has(member + 1);
        let tiles = Ncgr::parse(&a.data(member + usize::from(female))?).ok()?;
        let palette = Palette::parse(&a.data(0)?).ok()?;
        let banks = self.icon_rows.get(&row).copied().unwrap_or_else(|| {
            let b = self.table(self.addr.icon_palette + row as u32, 1).first().copied().unwrap_or(0);
            if row < n.icon_rows { (b & 15, b >> 4) } else { (0, 0) }
        });
        let bank = if female { banks.1 } else { banks.0 } as usize;
        let mut img = Rgba::new(32, 32);
        for t in 0..16 {
            for (i, &c) in tiles.tile(t, false, false).iter().enumerate().filter(|(_, &c)| c != 0) {
                let (x, y) = (t % 4 * 8 + i % 8, t / 4 * 8 + i / 8);
                let o = (y * 32 + x) * 4;
                img.pixels[o..o + 4].copy_from_slice(&palette.rgba(bank * 16 + c as usize));
            }
        }
        Some(img)
    }

    /// The front battle sprite (pokegra.c), 96x96.
    pub fn front(&self, species: u16, form: u8, female: bool, shiny: bool, egg: bool) -> Option<Rgba> {
        let a = self.archive(SPRITES);
        let set = |n: usize| (n * 20, n * 20 + 18);
        let own = species as usize;
        let (sheet, palette) = if egg {
            set(self.num.egg_set + usize::from(species == MANAPHY))
        } else {
            match self.form_place(species, form) {
                None => set(own),
                Some(f) if !f.shared => set(if f.added { f.at } else { self.num.form_set + f.at }),
                // the species' sheet in the form's own colours
                Some(f) if f.added => (own * 20, f.at * 20 + 18),
                Some(f) => (own * 20, self.num.form_palettes + f.at * 2),
            }
        };
        let female = female && !egg && a.has(sheet + 1);
        let tiles = Ncgr::parse(&a.data(sheet + usize::from(female))?).ok()?;
        let palette = Palette::parse(&a.data(palette + usize::from(shiny && !egg))?).ok()?;
        let bank = Ncer::parse(&a.data(4)?).ok()?;
        Some(render_cell(&bank, bank.cells.first()?, &tiles, &palette, 0).image)
    }

    pub fn item_icon(&self, item: u16) -> Option<Rgba> {
        let (chr, pal) = self.item_icon_rows.get(&item).copied().or_else(|| {
            let r = self.table(self.addr.item_icons + item as u32 * 4, 4);
            (item <= self.num.items).then(|| (u16_at(r, 0) as usize, u16_at(r, 2) as usize))
        })?;
        let a = self.archive(ITEM_ICONS);
        let tiles = Ncgr::parse(&a.data(chr)?).ok()?;
        let palette = Palette::parse(&a.data(pal)?).ok()?;
        let bank = Ncer::parse(&a.data(1)?).ok()?;
        Some(render_cell(&bank, bank.cells.first()?, &tiles, &palette, 0).image)
    }
}

/// Which characters the game's main font (member 0) draws (gf_font.c: the
/// chain of character maps, "PAMC" blocks).
fn font_glyphs(fonts: &Archive) -> Option<Vec<bool>> {
    let f = fonts.data(0)?;
    let info = nds::nitro::block(&f, b"RTFN", b"FNIF").ok()?;
    let mut at = u32_at(info, 16) as usize;
    let mut out = vec![false; 0x10000];
    let mut seen = vec![false; 0x10000];
    for _ in 0..1024 {
        let Some(b) = f.get(at..).filter(|b| at != 0 && b.len() >= 12) else { break };
        let (first, last, method) = (u16_at(b, 0) as usize, u16_at(b, 2) as usize, u16_at(b, 4));
        match method {
            0 | 1 => {
                for c in first..=last {
                    let glyph = if method == 0 { 0 } else { u16_at(b, 12 + (c - first) * 2) };
                    // the first map that covers a character decides
                    if !seen[c] {
                        seen[c] = true;
                        out[c] = glyph != 0xFFFF;
                    }
                }
            }
            _ => {
                for i in 0..u16_at(b, 12) as usize {
                    let c = u16_at(b, 14 + i * 4) as usize;
                    if !seen[c] {
                        seen[c] = true;
                        out[c] = u16_at(b, 16 + i * 4) != 0xFFFF;
                    }
                }
            }
        }
        at = u32_at(b, 8) as usize;
    }
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn file_names() {
        assert_eq!(member_index("70"), Some(70));
        assert_eq!(member_index("0070.bin"), Some(70));
        assert_eq!(member_index("70.a.bin"), None);
        assert_eq!(member_index("a70"), None);
        assert_eq!(line_file("70.msg", "fr"), Some((70, false)));
        assert_eq!(line_file("70.fr.msg", "fr"), Some((70, true)));
        assert_eq!(line_file("70.de.msg", "fr"), None);
        assert_eq!(layer(PathBuf::from("/x/My mod (é).v1")).name, "My_mod_(__).v1".replace(['(', ')'], "_"));
    }

    #[test]
    fn mods_in_the_games_order() {
        let t = tempfile::tempdir().unwrap();
        let p = t.path();
        for (name, order, game) in [("a", 5, ""), ("b", 1, ""), ("c", 1, "game = white"), ("d", 9, ""), ("e", 0, "")] {
            let d = p.join("mods").join(name);
            fs::create_dir_all(&d).unwrap();
            fs::write(d.join("eidos_mod.txt"), format!("name = {name}\norder = {order}\n{game}\n")).unwrap();
        }
        let saves = p.join("saves");
        fs::create_dir_all(&saves).unwrap();
        let order = || layers(p, &saves, "black").iter().map(|l| l.name.clone()).collect::<String>();
        assert_eq!(order(), "ebad");
        let root = |n: &str| p.join("mods").join(n).to_string_lossy().replace('\\', "/");
        let row = |n: &str, on: u8, o: u8| format!("[mod]\nroot = {}\nenabled = {on}\norder = {o}\n", root(n));
        fs::write(saves.join("mods.ini"), row("d", 1, 0) + &row("b", 1, 1) + &row("a", 0, 2)).unwrap();
        assert_eq!(order(), "edb");
    }
}
