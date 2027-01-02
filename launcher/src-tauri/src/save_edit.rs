//! The save editor: opens one save, changes it in memory, and writes it back
//! the way the game writes a save.
//!
//! The layout, from aletheia (backup_system.c, box_savedata.c, pokeparty.c,
//! poke_tool.c, myitem_savedata.c, system_data.c, zukan_save.c,
//! battle_box.c, daycare.c) and checked on real saves:
//!
//! ```text
//! 0x00000, 0x24000   the two copies of the main save, 0x23F9C bytes each
//! per copy           69 blocks, each on a 0x100 boundary: payload, u16
//!                    count, u16 CRC (CRC-16/CCITT)
//! 0x23F00            u16 CRC per block, 0x8C bytes
//! 0x23F8C            u32 save count, u32 size, u32 magic, u16, u16 CRC of
//!                    the table
//! ```
//!
//! Black 2 and White 2 have the same build with other blocks: where each
//! game keeps what is edited is in save_layout.rs.
//!
//! Everything is edited in place on the file's own bytes, so what this file
//! does not know stays as it is, and a save without a change is not written.
//! A block that changed gets count + 1 and a new CRC, the save count goes up
//! by one, and both copies get the same blocks, as after a save in the game.
//!
//! A file whose copies do not both verify is not opened. Before the first
//! write the save and its mods' files are copied to
//! `<saves>/backups/<date> <save>/`, where eidos's tidy step never looks
//! (sdk/save_tidy.c).

use std::collections::{BTreeMap, BTreeSet, HashSet};
use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::sync::Arc;

use nds::save::{crc16_ccitt, IMAGE_SIZE};
use serde::{Deserialize, Serialize};

use crate::game::{Game, GAMES};
use crate::gamedata::{GameData, Stats, DNA_SPLICERS};
use crate::save_layout::{Layout, BLACK, BLACK2};
use crate::sequel;

type R<T> = Result<T, String>;

const MAGIC: u32 = 0x3105_3527;

const BOX_HEADER: usize = 0;
const BOXES: usize = 0x400;
const BOX_STEP: usize = 0x1000;
const BOX_COUNT: usize = 24;
const BOX_ROOM: usize = 30;
const BAG: usize = 0x18400;
const PARTY: usize = 0x18E00;
const PARTY_ROOM: usize = 6;
const PARTY_FLAGS: usize = PARTY + 0x530;
const SYSTEM: usize = 0x19400;
const TRAINER: usize = SYSTEM + 4;
const PLAY_TIME: usize = SYSTEM + 0x24;
/// Set in a new game that was never saved.
const NEVER_SAVED: usize = SYSTEM + 0x2C;
const ZONE: usize = 0x19500 + 0x80;
const DAYCARE_STEP: usize = 0xE4;

pub const MONEY_MAX: u32 = 9_999_999;
pub const HOURS_MAX: u16 = 999;
const NAME_MAX: usize = 7;
const NICKNAME_MAX: usize = 10;
const EV_TOTAL: u32 = 510;
const SHEDINJA: u16 = 292;
const SPINDA: u16 = 327;
const RESHIRAM: u16 = 643;
const ZEKROM: u16 = 644;
const KYUREM: u16 = 646;
const KELDEO: u16 = 647;
const SECRET_SWORD: u16 = 548;
/// Kyurem's own moves: as itself, White and Black (plist_demo.c).
const KYUREM_MOVES: [[u16; 3]; 2] = [[184, 558, 559], [549, 554, 553]];
/// The DNA Splicers among the Y Button's shortcuts, in the order of
/// `DNA_SPLICERS`.
const SPLICER_SHORTCUTS: [u8; 2] = [7, 8];
/// The Mail items (file_util.c, IsMailItem).
const MAIL: std::ops::RangeInclusive<u16> = 137..=148;
/// "Day-Care Couple", the place an Egg of the Day Care comes from.
const DAYCARE_PLACE: u16 = 60002;

const DAMAGED: &str = "This save is corrupted and cannot be edited.";
const HALF_DAMAGED: &str =
    "One of the two copies in this save is corrupted. Load it in the game and save once before editing.";
const CHANGED: &str = "The save changed since it was opened. Close and reopen the editor.";

fn get16(b: &[u8], o: usize) -> u16 {
    u16::from_le_bytes([b[o], b[o + 1]])
}
fn get32(b: &[u8], o: usize) -> u32 {
    u32::from_le_bytes([b[o], b[o + 1], b[o + 2], b[o + 3]])
}
fn put16(b: &mut [u8], o: usize, v: u16) {
    b[o..o + 2].copy_from_slice(&v.to_le_bytes());
}
fn put32(b: &mut [u8], o: usize, v: u32) {
    b[o..o + 4].copy_from_slice(&v.to_le_bytes());
}

/// The CRC-32 of the per-mod files (sdk/mod_savedata.c).
fn crc32(data: &[u8]) -> u32 {
    !data.iter().fold(!0u32, |c, &b| {
        (0..8).fold(c ^ b as u32, |c, _| if c & 1 != 0 { c >> 1 ^ 0xEDB8_8320 } else { c >> 1 })
    })
}

// ----------------------------------------------------------------------
// The image
// ----------------------------------------------------------------------

/// A save file: its bytes, and the copy of the main save the game would use.
pub struct Image {
    pub lay: &'static Layout,
    raw: Vec<u8>,
    /// The copy's blocks before any edit, and as edited.
    before: Vec<u8>,
    pub main: Vec<u8>,
    count: u32,
}

impl Image {
    pub fn open(raw: Vec<u8>) -> R<Image> {
        if raw.len() != IMAGE_SIZE {
            return Err("This file is not a save of a game eidos plays.".into());
        }
        let footer_ok = |l: &Layout, c: &[u8]| {
            get32(c, l.footer() + 4) as usize == l.size
                && get32(c, l.footer() + 8) == MAGIC
                && get16(c, l.footer() + 14) == crc16_ccitt(&c[l.table..l.footer()])
        };
        let blocks_ok = |l: &Layout, c: &[u8]| {
            l.blocks.iter().enumerate().all(|(i, &(o, n))| {
                let crc = get16(c, o + n + 2);
                crc == get16(c, l.table + i * 2) && crc == crc16_ccitt(&c[o..o + n])
            })
        };
        // the layout with a footer that holds says which game's save it is
        let copies = |l: &'static Layout| [0, l.copy].map(|at| &raw[at..at + l.size]);
        let lay = [&BLACK, &BLACK2].into_iter().find(|l| copies(l).iter().any(|c| footer_ok(l, c)));
        let lay = lay.ok_or(DAMAGED)?;
        match copies(lay).map(|c| footer_ok(lay, c) && blocks_ok(lay, c)) {
            [false, false] => return Err(DAMAGED.into()),
            [true, true] => {}
            _ => return Err(HALF_DAMAGED.into()),
        }
        // the higher save count, the first when equal; the count goes from
        // 0xFFFFFFFF to 0
        let counts = copies(lay).map(|c| get32(c, lay.footer()));
        let second = match counts {
            [u32::MAX, 0] => true,
            [0, u32::MAX] => false,
            [a, b] => b > a,
        };
        let main = copies(lay)[usize::from(second)].to_vec();
        if main[NEVER_SAVED] != 0 {
            return Err("This game has not been saved yet. Save in-game first.".into());
        }
        Ok(Image { lay, before: main.clone(), count: counts[usize::from(second)], raw, main })
    }

    /// The game that made it (MyStatus's version).
    pub fn game(&self) -> Game {
        let version = self.main[TRAINER + 0x1B];
        let own = |g: &Game| g.sequel() == self.lay.sequel.is_some();
        let made = GAMES.into_iter().filter(own).find(|g| g.version() == version);
        made.unwrap_or(if self.lay.sequel.is_some() { Game::Black2 } else { Game::Black })
    }

    pub fn changed(&self) -> bool {
        self.lay.blocks.iter().any(|&(o, n)| self.main[o..o + n] != self.before[o..o + n])
    }

    /// The file with the edits, both copies written as the game does. The
    /// same bytes when nothing changed.
    pub fn build(&self) -> Vec<u8> {
        let mut out = self.raw.clone();
        if !self.changed() {
            return out;
        }
        let l = self.lay;
        let mut c = self.main.clone();
        for (i, &(o, n)) in l.blocks.iter().enumerate() {
            if c[o..o + n] != self.before[o..o + n] {
                let count = get16(&c, o + n).wrapping_add(1);
                let crc = crc16_ccitt(&c[o..o + n]);
                put16(&mut c, o + n, count);
                put16(&mut c, o + n + 2, crc);
                put16(&mut c, l.table + i * 2, crc);
            }
        }
        put32(&mut c, l.footer(), self.count.wrapping_add(1));
        let crc = crc16_ccitt(&c[l.table..l.footer()]);
        put16(&mut c, l.footer() + 14, crc);
        // the bytes between the blocks stay each copy's own
        for at in [0, l.copy] {
            for &(o, n) in l.blocks {
                out[at + o..at + o + n + 4].copy_from_slice(&c[o..o + n + 4]);
            }
            out[at + l.table..at + l.size].copy_from_slice(&c[l.table..l.size]);
        }
        out
    }
}

// ----------------------------------------------------------------------
// A Pokemon record
// ----------------------------------------------------------------------

const BOX_MON: usize = 0x88;
const PARTY_MON: usize = 0xDC;
const TAIL: usize = PARTY_MON - BOX_MON;
const A: usize = 0;
const B: usize = 0x20;
const C: usize = 0x40;
const D: usize = 0x60;

fn mask(data: &mut [u8], mut seed: u32) {
    for w in data.chunks_exact_mut(2) {
        seed = seed.wrapping_mul(0x41C6_4E6D).wrapping_add(0x6073);
        let k = (seed >> 16) as u16;
        w[0] ^= k as u8;
        w[1] ^= (k >> 8) as u8;
    }
}

/// Which block (A to D) sits at each of the four places.
fn block_order(pv: u32) -> [usize; 4] {
    let mut n = ((pv >> 13 & 31) % 24) as usize;
    let mut left = vec![0, 1, 2, 3];
    let mut out = [0; 4];
    for (i, f) in [6, 2, 1, 1].into_iter().enumerate() {
        out[i] = left.remove(n / f);
        n %= f;
    }
    out
}

/// One record, decoded: the blocks in A B C D order, and the party part.
#[derive(Clone, PartialEq, Eq)]
pub struct Mon {
    pub pv: u32,
    flags: u16,
    data: [u8; 0x80],
    tail: Option<Vec<u8>>,
    /// The checksum does not fit, or the game marked it: a Bad Egg.
    bad: bool,
    /// The form when the record has no room for it (32 and up).
    far_form: Option<u8>,
}

impl Mon {
    fn read(raw: &[u8]) -> Mon {
        let (pv, flags, sum) = (get32(raw, 0), get16(raw, 4), get16(raw, 6));
        let mut packed = raw[8..BOX_MON].to_vec();
        mask(&mut packed, sum as u32);
        let real = packed.chunks_exact(2).fold(0u16, |s, w| s.wrapping_add(get16(w, 0)));
        let mut data = [0; 0x80];
        for (at, block) in block_order(pv).into_iter().enumerate() {
            data[block * 32..block * 32 + 32].copy_from_slice(&packed[at * 32..at * 32 + 32]);
        }
        let tail = raw.get(BOX_MON..PARTY_MON).map(|t| {
            let mut t = t.to_vec();
            mask(&mut t, pv);
            t
        });
        Mon { pv, flags, data, tail, bad: flags & 4 != 0 || real != sum, far_form: None }
    }

    fn write(&self, raw: &mut [u8]) {
        let mut packed = [0u8; 0x80];
        for (at, block) in block_order(self.pv).into_iter().enumerate() {
            packed[at * 32..at * 32 + 32].copy_from_slice(&self.data[block * 32..block * 32 + 32]);
        }
        let sum = packed.chunks_exact(2).fold(0u16, |s, w| s.wrapping_add(get16(w, 0)));
        mask(&mut packed, sum as u32);
        put32(raw, 0, self.pv);
        put16(raw, 4, self.flags);
        put16(raw, 6, sum);
        raw[8..BOX_MON].copy_from_slice(&packed);
        if let Some(t) = &self.tail {
            let mut t = t.clone();
            mask(&mut t, self.pv);
            raw[BOX_MON..PARTY_MON].copy_from_slice(&t);
        }
    }

    fn clear(raw: &mut [u8]) {
        raw.fill(0);
        for part in [8..BOX_MON, BOX_MON..PARTY_MON] {
            if let Some(p) = raw.get_mut(part) {
                mask(p, 0);
            }
        }
    }

    fn u16(&self, o: usize) -> u16 {
        get16(&self.data, o)
    }
    fn u32(&self, o: usize) -> u32 {
        get32(&self.data, o)
    }
    pub fn species(&self) -> u16 {
        self.u16(A)
    }
    fn empty(&self) -> bool {
        self.species() == 0 && !self.bad
    }
    fn ot(&self) -> u32 {
        self.u32(A + 4)
    }
    fn exp(&self) -> u32 {
        self.u32(A + 8)
    }
    pub fn egg(&self) -> bool {
        self.u32(B + 0x10) >> 30 & 1 != 0
    }
    fn nicknamed(&self) -> bool {
        self.u32(B + 0x10) >> 31 != 0
    }
    fn ivs(&self) -> [u8; 6] {
        std::array::from_fn(|i| (self.u32(B + 0x10) >> (5 * i) & 31) as u8)
    }
    fn evs(&self) -> [u8; 6] {
        std::array::from_fn(|i| self.data[A + 0x10 + i])
    }
    fn box_form(&self) -> u8 {
        self.data[B + 0x18] >> 3
    }
    pub fn form(&self) -> u8 {
        self.far_form.unwrap_or(self.box_form())
    }
    pub fn gender(&self) -> u8 {
        self.data[B + 0x18] >> 1 & 3
    }
    /// The Ability: its low byte where the game has it, the high byte in the
    /// spare word at the end of block B (sdk/mon_form.h, bw_mon_ability).
    fn ability(&self) -> u16 {
        u16::from_le_bytes([self.data[A + 0xD], self.data[B + 0x1C]])
    }
    fn set_ability(&mut self, id: u16) {
        [self.data[A + 0xD], self.data[B + 0x1C]] = id.to_le_bytes();
    }
    fn hidden(&self) -> bool {
        self.data[B + 0x1A] & 1 != 0
    }
    pub fn shiny(&self) -> bool {
        shiny(self.pv, self.ot())
    }
    fn mv(&self, i: usize) -> (u16, u8, u8) {
        (self.u16(B + i * 2), self.data[B + 8 + i], self.data[B + 0xC + i])
    }
    fn set_mv(&mut self, i: usize, (id, pp, ups): (u16, u8, u8)) {
        put16(&mut self.data, B + i * 2, id);
        self.data[B + 8 + i] = pp;
        self.data[B + 0xC + i] = ups;
    }
    /// The PV bit that picks the second Ability: another one for a Pokemon
    /// from before Black and White.
    fn ability_bit(&self) -> u32 {
        if self.data[C + 0x17] < 20 { 0 } else { 16 }
    }
    fn set_bit(&mut self, bit: u32, on: bool) {
        let v = self.u32(B + 0x10) & !(1 << bit) | u32::from(on) << bit;
        put32(&mut self.data, B + 0x10, v);
    }
    fn set_name(&mut self, at: usize, room: usize, units: &[u16]) {
        // the characters after the end stay (WORDSET_CopyString)
        for (i, &u) in units.iter().take(room).enumerate() {
            put16(&mut self.data, at + i * 2, u);
        }
        put16(&mut self.data, at + units.len().min(room) * 2, 0xFFFF);
        put16(&mut self.data, at + room * 2, 0xFFFF);
    }
    fn name(&self, at: usize, room: usize) -> Vec<u16> {
        read_name(&self.data[at..at + room * 2 + 2])
    }
}

fn read_name(b: &[u8]) -> Vec<u16> {
    b.chunks_exact(2).map(|w| get16(w, 0)).take_while(|&u| u != 0xFFFF).collect()
}

fn text(units: &[u16]) -> String {
    String::from_utf16_lossy(units)
}

/// Who a form of Kyurem is fused with.
fn partner(form: u8) -> Option<u16> {
    match form {
        1 => Some(RESHIRAM),
        2 => Some(ZEKROM),
        _ => None,
    }
}

pub fn shiny(pv: u32, ot: u32) -> bool {
    (pv >> 16 ^ pv & 0xFFFF ^ ot >> 16 ^ ot & 0xFFFF) < 8
}

/// The gender a PV gives (POKE_TOOL_CalcGender): 0 male, 1 female, 2 none.
fn gender_of(ratio: u8, pv: u32) -> u8 {
    match ratio {
        0 => 0,
        0xFE => 1,
        0xFF => 2,
        r => u8::from((pv as u8) < r),
    }
}

/// The PV nearest to `pv` that has a gender, an Ability bit and is shiny or
/// not. The parts that already fit stay. What the game does when it makes
/// one to order (POKE_TOOL_CreatePersonalRnd): the low byte for the gender,
/// bit 16 for the Ability, the high half for the colour.
fn fit_pv(pv: u32, ot: u32, ratio: u8, gender: u8, bit: u32, second: bool, want_shiny: bool) -> u32 {
    let mut pv = pv;
    let fits = |v: u32| gender_of(ratio, v) == gender && (bit != 0 || (v & 1 != 0) == second);
    if !fits(pv) {
        let low = pv & 0xFF;
        if let Some(l) = (0..256).filter(|&l| fits(l)).min_by_key(|&l: &u32| l.abs_diff(low)) {
            pv = pv & !0xFF | l;
        }
    }
    if bit != 0 && (pv >> bit & 1 != 0) != second {
        pv ^= 1 << bit;
    }
    if shiny(pv, ot) != want_shiny {
        if want_shiny {
            // keeps bit 16; the seven others of the last three bits are free
            let base = (ot >> 16 ^ ot & 0xFFFF ^ pv & 0xFFFF) & 0xFFFF;
            pv = pv & 0xFFFF | (base & !1 | pv >> 16 & 1) << 16;
        } else {
            pv ^= 0x1000_0000;
        }
    }
    pv
}

// ----------------------------------------------------------------------
// The mods' files beside a save
// ----------------------------------------------------------------------

const EXT_MAGIC: u32 = 0x534D_5742;
const EXT_HEAD: usize = 24;
const DEX_MAGIC: u32 = 0x5845_4444;
const BAG_MAGIC: u32 = 0x4742_4154;
const FORMS_MAGIC: u32 = 0x4D52_4F46;
const MONS_MAGIC: u32 = 0x534E_4F4D;
const DEX_ROW: usize = 256;
/// magic, last viewed, pad, then caught, 4 seen and 4 shown rows.
const DEX_EXT: usize = 8 + 9 * DEX_ROW;
const FORM_ROW: usize = 32;
const FORM_RECORD: usize = 4 + 4 * FORM_ROW;
const ADDED_TMS: usize = 27;
const FAR_FORM: u8 = 32;

/// The species, the moves and the name of every Pokemon of a save. Bad Eggs
/// are left out: their numbers mean nothing. None for a file the game would
/// not load.
pub fn contents(raw: Vec<u8>) -> Option<Vec<(u16, [u16; 4], String)>> {
    let Image { lay, main, .. } = Image::open(raw).ok()?;
    let party = (get32(&main, PARTY + 4) as usize).min(PARTY_ROOM);
    let mut at: Vec<usize> = (0..party).map(|i| PARTY + 8 + i * PARTY_MON).collect();
    at.extend((0..BOX_COUNT).flat_map(|n| (0..BOX_ROOM).map(move |i| BOXES + n * BOX_STEP + i * BOX_MON)));
    at.extend((0..PARTY_ROOM).map(|i| lay.battle_box + i * BOX_MON));
    let care = (0..2).map(|i| lay.daycare + i * DAYCARE_STEP);
    at.extend(care.filter(|&o| get32(&main, o) == 1).map(|o| o + 4));
    let mons = at.into_iter().map(|o| Mon::read(&main[o..o + BOX_MON])).filter(|m| !m.bad && m.species() != 0);
    Some(mons.map(|m| (m.species(), std::array::from_fn(|i| m.mv(i).0), text(&m.name(C, NICKNAME_MAX)))).collect())
}

/// The dex extension's payload (sdk/dex_save.c).
#[derive(Clone, PartialEq, Eq)]
struct DexFile {
    head: Vec<u8>,
    /// Species to seen[2] and shown[2] form rows.
    forms: BTreeMap<u16, Vec<u8>>,
    /// (PV, trainer id) to species, form, form in the record.
    mons: BTreeMap<(u32, u32), (u16, u8, u8)>,
    /// What follows, kept as it is.
    rest: Vec<u8>,
}

impl DexFile {
    fn new() -> DexFile {
        let mut head = vec![0; DEX_EXT];
        put32(&mut head, 0, DEX_MAGIC);
        DexFile { head, forms: BTreeMap::new(), mons: BTreeMap::new(), rest: Vec::new() }
    }

    fn read(p: &[u8]) -> Option<DexFile> {
        if p.len() < DEX_EXT || get32(p, 0) != DEX_MAGIC {
            return None;
        }
        let mut out = DexFile { head: p[..DEX_EXT].to_vec(), forms: BTreeMap::new(), mons: BTreeMap::new(), rest: Vec::new() };
        let mut at = DEX_EXT;
        for (magic, size) in [(FORMS_MAGIC, FORM_RECORD), (MONS_MAGIC, 12)] {
            if p.len() < at + 8 || get32(p, at) != magic || get16(p, at + 4) != 1 {
                continue;
            }
            let n = get16(p, at + 6) as usize;
            let Some(rows) = p.get(at + 8..at + 8 + n * size) else { break };
            for r in rows.chunks_exact(size) {
                if magic == FORMS_MAGIC {
                    out.forms.insert(get16(r, 0), r[4..].to_vec());
                } else {
                    out.mons.insert((get32(r, 0), get32(r, 4)), (get16(r, 8), r[10], r[11]));
                }
            }
            at += 8 + n * size;
        }
        out.rest = p[at..].to_vec();
        Some(out)
    }

    fn write(&self) -> Vec<u8> {
        let mut out = self.head.clone();
        let mut section = |magic: u32, rows: Vec<Vec<u8>>| {
            out.extend_from_slice(&magic.to_le_bytes());
            out.extend_from_slice(&1u16.to_le_bytes());
            out.extend_from_slice(&(rows.len() as u16).to_le_bytes());
            rows.iter().for_each(|r| out.extend_from_slice(r));
        };
        let forms: Vec<Vec<u8>> = self
            .forms
            .iter()
            .filter(|(_, r)| r.iter().any(|&b| b != 0))
            .map(|(s, r)| [&s.to_le_bytes()[..], &[0, 0], r].concat())
            .collect();
        if !forms.is_empty() || !self.mons.is_empty() {
            section(FORMS_MAGIC, forms);
        }
        if !self.mons.is_empty() {
            let rows = self.mons.iter().map(|(&(pv, ot), &(s, f, b))| {
                [&pv.to_le_bytes()[..], &ot.to_le_bytes(), &s.to_le_bytes(), &[f, b]].concat()
            });
            section(MONS_MAGIC, rows.collect());
        }
        out.extend_from_slice(&self.rest);
        out
    }

    fn holds_nothing(&self) -> bool {
        self.head[4..].iter().all(|&b| b == 0) && self.write().len() == DEX_EXT
    }
}

/// One file of `<saves>/mods/<name>/<save>.bin`.
struct ExtFile {
    path: PathBuf,
    raw: Vec<u8>,
}

impl ExtFile {
    fn payload(raw: &[u8]) -> Option<&[u8]> {
        if raw.len() < EXT_HEAD || get32(raw, 0) != EXT_MAGIC {
            return None;
        }
        let p = raw.get(EXT_HEAD..EXT_HEAD + get32(raw, 8) as usize)?;
        (crc32(p) == get32(raw, 12)).then_some(p)
    }
}

// ----------------------------------------------------------------------
// What the page shows
// ----------------------------------------------------------------------

/// Where a Pokemon is.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord, Serialize, Deserialize)]
#[serde(tag = "kind", rename_all = "camelCase")]
pub enum Place {
    Party { index: usize },
    Box { number: usize, index: usize },
    Battle { index: usize },
    Daycare { index: usize },
    /// The Pokemon fused with Kyurem (Black 2 and White 2). The page does
    /// not name it; the changes that reach every Pokemon do.
    #[serde(skip)]
    Fused,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct Slot {
    pub species: u16,
    pub form: u8,
    pub female: bool,
    pub egg: bool,
    pub shiny: bool,
    /// A Bad Egg.
    pub bad: bool,
    pub name: String,
    pub level: u8,
}

#[derive(Debug, Clone, Serialize)]
pub struct BoxView {
    pub name: String,
    pub slots: Vec<Option<Slot>>,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct TrainerView {
    pub name: String,
    pub female: bool,
    pub id: u16,
    pub secret: u16,
    pub money: u32,
    pub hours: u16,
    pub minutes: u8,
    pub seconds: u8,
    /// One bit per badge.
    pub badges: u8,
    /// How many Pokemon have this trainer as their first.
    pub own: usize,
}

#[derive(Debug, Clone, Serialize)]
pub struct BagRow {
    pub item: u16,
    pub name: String,
    pub count: u16,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct PocketView {
    pub pocket: u8,
    pub room: usize,
    pub rows: Vec<BagRow>,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct View {
    pub dirty: bool,
    pub game: &'static str,
    pub trainer: TrainerView,
    pub party: Vec<Option<Slot>>,
    pub boxes: Vec<BoxView>,
    pub battle: Vec<Option<Slot>>,
    pub battle_locked: bool,
    pub daycare: Vec<Option<Slot>>,
    pub bag: Vec<PocketView>,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct MoveView {
    pub id: u16,
    pub name: String,
    pub pp: u8,
    pub max_pp: u8,
    pub ups: u8,
}

#[derive(Debug, Clone, Serialize)]
pub struct AbilityView {
    /// 0 first, 1 second, 2 hidden.
    pub slot: u8,
    pub id: u16,
    pub name: String,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub struct Date {
    pub year: u16,
    pub month: u8,
    pub day: u8,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct MonView {
    pub bad: bool,
    pub species: u16,
    pub species_name: String,
    pub known: bool,
    pub form: u8,
    pub forms: Vec<String>,
    pub nickname: String,
    pub nicknamed: bool,
    pub egg: bool,
    pub gender: u8,
    /// The genders the species has.
    pub genders: Vec<u8>,
    pub shiny: bool,
    pub level: u8,
    pub exp: u32,
    /// Experience of this level and of the next one.
    pub level_exp: [u32; 2],
    pub nature: u8,
    pub ability: u16,
    pub ability_name: String,
    /// Which of the species' Abilities it has, if one.
    pub ability_slot: Option<u8>,
    pub abilities: Vec<AbilityView>,
    pub item: u16,
    pub item_name: String,
    pub friendship: u8,
    pub ball: u8,
    pub moves: Vec<MoveView>,
    /// HP, Attack, Defense, Speed, Special Attack, Special Defense.
    pub ivs: [u8; 6],
    pub evs: [u8; 6],
    pub stats: [u16; 6],
    pub ot_name: String,
    pub ot_id: u16,
    pub ot_secret: u16,
    pub ot_female: bool,
    pub met_place: u16,
    pub met_place_name: String,
    pub met_date: Option<Date>,
    pub met_level: u8,
    pub egg_place: u16,
    pub egg_place_name: String,
    pub egg_date: Option<Date>,
}

#[derive(Debug, Clone, Serialize)]
pub struct DexRow {
    pub id: u16,
    pub name: String,
    pub seen: bool,
    pub caught: bool,
}

#[derive(Debug, Clone, Serialize)]
pub struct DexView {
    pub national: bool,
    pub species: Vec<DexRow>,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct DexForm {
    pub form: u16,
    pub name: String,
    pub seen: bool,
    pub shiny: bool,
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct DexDetail {
    pub id: u16,
    pub name: String,
    pub caught: bool,
    /// Male (or no gender), female, shiny male, shiny female.
    pub seen: [bool; 4],
    pub genders: Vec<u8>,
    /// Empty for a species with one form.
    pub forms: Vec<DexForm>,
    /// The languages with an entry (MyStatus numbers); None past the
    /// species the save keeps them for.
    pub languages: Option<Vec<u8>>,
}

// ----------------------------------------------------------------------
// The changes
// ----------------------------------------------------------------------

#[derive(Debug, Clone, Default, Deserialize)]
#[serde(rename_all = "camelCase", default)]
pub struct TrainerSet {
    pub name: Option<String>,
    pub female: Option<bool>,
    pub id: Option<u16>,
    pub secret: Option<u16>,
    pub money: Option<u32>,
    pub hours: Option<u16>,
    pub minutes: Option<u8>,
    pub seconds: Option<u8>,
    pub badges: Option<u8>,
    /// The trainer's own Pokemon get the new name, ID and gender too.
    pub follow: bool,
}

#[derive(Debug, Clone, Default, Deserialize)]
#[serde(rename_all = "camelCase", default)]
pub struct MoveSet {
    pub slot: usize,
    pub id: Option<u16>,
    pub pp: Option<u8>,
    pub ups: Option<u8>,
}

#[derive(Debug, Clone, Default, Deserialize)]
#[serde(rename_all = "camelCase", default)]
pub struct MonSet {
    pub species: Option<u16>,
    pub form: Option<u8>,
    /// Empty: the species' name.
    pub nickname: Option<String>,
    pub egg: Option<bool>,
    pub gender: Option<u8>,
    pub shiny: Option<bool>,
    pub level: Option<u8>,
    pub exp: Option<u32>,
    pub nature: Option<u8>,
    pub ability: Option<u16>,
    pub ability_slot: Option<u8>,
    pub item: Option<u16>,
    pub friendship: Option<u8>,
    pub ball: Option<u8>,
    #[serde(rename = "move")]
    pub mv: Option<MoveSet>,
    pub ivs: Option<[u8; 6]>,
    pub evs: Option<[u8; 6]>,
    pub ot_name: Option<String>,
    pub ot_id: Option<u16>,
    pub ot_secret: Option<u16>,
    pub ot_female: Option<bool>,
    pub met_place: Option<u16>,
    pub met_date: Option<Date>,
    pub met_level: Option<u8>,
    pub egg_place: Option<u16>,
    pub egg_date: Option<Date>,
    /// Takes the Egg's place and date away (it was not an Egg).
    pub no_egg_met: bool,
}

#[derive(Debug, Clone, Deserialize)]
#[serde(tag = "do", rename_all = "camelCase")]
pub enum Change {
    Trainer { set: TrainerSet },
    Mon { at: Place, set: Box<MonSet> },
    Add { at: Place, species: u16, level: u8 },
    Remove { at: Place },
    /// Swaps two places, or moves into an empty one.
    Move { from: Place, to: Place },
    /// Sets how many of an item the Bag holds; 0 takes it out.
    Item { item: u16, count: u16 },
    Dex { species: u16, set: DexSet },
    DexAll { caught: bool },
    DexNone,
    National { on: bool },
}

#[derive(Debug, Clone, Default, Deserialize)]
#[serde(rename_all = "camelCase", default)]
pub struct DexSet {
    pub seen: Option<bool>,
    pub caught: Option<bool>,
    /// A seen row (DexDetail) on or off.
    pub row: Option<(usize, bool)>,
    /// A form: form, shiny, on or off.
    pub form: Option<(u16, bool, bool)>,
    /// A language's entry on or off.
    pub language: Option<(u8, bool)>,
}

// ----------------------------------------------------------------------
// The session
// ----------------------------------------------------------------------

/// The pocket, its offset in the bag block and its slots, in the order of
/// the item records' pocket numbers.
const POCKETS: [(usize, usize); 5] = [(0, 0x136), (0x7D8, 0x30), (0x624, 0x6D), (0x898, 0x40), (0x4D8, 0x53)];
const TM_POCKET: usize = 2;
const BERRY_POCKET: usize = 3;
const KEY_POCKET: usize = 4;

pub struct Session {
    saves: PathBuf,
    path: PathBuf,
    /// The save's name in the mods' files ("pokeblack", "slots-save2").
    stem: String,
    pub data: Arc<GameData>,
    image: Image,
    ext: Vec<ExtFile>,
    dex_files: BTreeMap<String, DexFile>,
    /// Each `.bag` file's slots.
    bag_files: BTreeMap<String, Vec<(u16, u16)>>,
    /// The files as opened, to know what changed.
    dex_before: BTreeMap<String, DexFile>,
    bag_before: BTreeMap<String, Vec<(u16, u16)>>,
    /// Species whose Pokedex entry the player set by hand.
    dex_touched: HashSet<u16>,
    backed_up: bool,
    random: u64,
    /// Seconds the player's clock is ahead of UTC.
    ahead: i64,
    today: Date,
}

/// Year, month and day of a number of days since 1970.
fn civil(days: i64) -> Date {
    let z = days + 719_468;
    let era = z.div_euclid(146_097);
    let doe = z.rem_euclid(146_097);
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let month = if mp < 10 { mp + 3 } else { mp - 9 };
    Date {
        year: (yoe + era * 400 + i64::from(month <= 2)) as u16,
        month: month as u8,
        day: (doy - (153 * mp + 2) / 5 + 1) as u8,
    }
}

fn month_days(d: Date) -> u8 {
    match d.month {
        2 if d.year % 4 == 0 => 29,
        2 => 28,
        4 | 6 | 9 | 11 => 30,
        _ => 31,
    }
}

/// `YYYY-MM-DD hh-mm-ss`.
fn stamp(secs: u64) -> String {
    let d = civil((secs / 86400) as i64);
    let s = secs % 86400;
    format!("{:04}-{:02}-{:02} {:02}-{:02}-{:02}", d.year, d.month, d.day, s / 3600, s / 60 % 60, s % 60)
}

fn now() -> u64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |d| d.as_secs())
}

impl Session {
    /// Opens a save file inside a saves folder.
    pub fn open(saves: &Path, path: &Path, data: Arc<GameData>) -> R<Session> {
        let raw = fs::read(path).map_err(|e| format!("Could not read the save: {e}"))?;
        let image = Image::open(raw)?;
        let (made, game) = (image.game(), data.game);
        if made.sequel() != game.sequel() || (game.sequel() && made != game) {
            return Err(format!(
                "That is a save of Pokémon {}. This profile plays Pokémon {}.",
                made.name(),
                game.name()
            ));
        }
        let rel = path.strip_prefix(saves).unwrap_or(path).with_extension("");
        let stem = rel.iter().map(|p| p.to_string_lossy()).collect::<Vec<_>>().join("-");
        let secs = now();
        let mut s = Session {
            saves: saves.to_path_buf(),
            path: path.to_path_buf(),
            stem,
            data,
            image,
            ext: Vec::new(),
            dex_files: BTreeMap::new(),
            bag_files: BTreeMap::new(),
            dex_before: BTreeMap::new(),
            bag_before: BTreeMap::new(),
            dex_touched: HashSet::new(),
            backed_up: false,
            random: secs ^ 0x9E37_79B9_7F4A_7C15,
            ahead: 0,
            today: civil((secs / 86400) as i64),
        };
        s.read_ext();
        Ok(s)
    }

    /// The player's clock, in minutes ahead of UTC: the page knows it.
    pub fn set_clock(&mut self, minutes: i32) {
        self.ahead = i64::from(minutes.clamp(-1440, 1440)) * 60;
        self.today = civil((self.local(now()) / 86400) as i64);
    }

    fn local(&self, secs: u64) -> u64 {
        secs.saturating_add_signed(self.ahead)
    }

    fn read_ext(&mut self) {
        self.ext.clear();
        self.dex_files.clear();
        self.bag_files.clear();
        let mut dirs: Vec<PathBuf> =
            fs::read_dir(self.saves.join("mods")).into_iter().flatten().flatten().map(|e| e.path()).collect();
        dirs.sort();
        for dir in dirs {
            let path = dir.join(format!("{}.bin", self.stem));
            let Ok(raw) = fs::read(&path) else { continue };
            let name = dir.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
            if let Some(p) = ExtFile::payload(&raw) {
                if let Some(d) = DexFile::read(p).filter(|_| name.ends_with(".dex")) {
                    self.dex_files.insert(name.clone(), d);
                }
                if name.ends_with(".bag") && p.len() == 8 + ADDED_TMS * 4 && get32(p, 0) == BAG_MAGIC {
                    let n = (get32(p, 4) as usize).min(ADDED_TMS);
                    let rows = p[8..8 + n * 4].chunks_exact(4).map(|r| (get16(r, 0), get16(r, 2)));
                    self.bag_files.insert(name, rows.filter(|r| r.0 != 0 && r.1 != 0).collect());
                }
            }
            self.ext.push(ExtFile { path, raw });
        }
        self.dex_before = self.dex_files.clone();
        self.bag_before = self.bag_files.clone();
    }

    pub fn dirty(&self) -> bool {
        self.image.changed() || self.dex_files != self.dex_before || self.bag_files != self.bag_before
    }

    fn m(&self) -> &[u8] {
        &self.image.main
    }

    fn lay(&self) -> &'static Layout {
        self.image.lay
    }

    fn daycare(&self, index: usize) -> usize {
        self.lay().daycare + index * DAYCARE_STEP
    }

    fn rand(&mut self) -> u32 {
        // xorshift64
        let mut x = self.random.max(1);
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        self.random = x;
        (x >> 32) as u32
    }

    // -- Pokemon -------------------------------------------------------

    fn party_count(&self) -> usize {
        (get32(self.m(), PARTY + 4) as usize).min(PARTY_ROOM)
    }

    /// How many boxes the game shows (8, 16 or 24).
    fn boxes(&self) -> usize {
        (self.m()[BOX_HEADER + 0x3DD] as usize).min(BOX_COUNT)
    }

    fn at(&self, p: Place) -> R<std::ops::Range<usize>> {
        let none = || "Invalid location.".to_string();
        let (o, n) = match p {
            Place::Party { index } if index < PARTY_ROOM => (PARTY + 8 + index * PARTY_MON, PARTY_MON),
            Place::Box { number, index } if number < self.boxes() && index < BOX_ROOM => {
                (BOXES + number * BOX_STEP + index * BOX_MON, BOX_MON)
            }
            Place::Battle { index } if index < PARTY_ROOM => (self.lay().battle_box + index * BOX_MON, BOX_MON),
            Place::Daycare { index } if index < 2 => (self.daycare(index) + 4, PARTY_MON),
            Place::Fused => (self.lay().sequel.as_ref().ok_or_else(none)?.fused, PARTY_MON),
            _ => return Err(none()),
        };
        Ok(o..o + n)
    }

    /// The Pokemon at a place, None for an empty one.
    fn mon(&self, p: Place) -> R<Option<Mon>> {
        let used = match p {
            Place::Party { index } => index < self.party_count(),
            Place::Daycare { index } if index < 2 => get32(self.m(), self.daycare(index)) == 1,
            _ => true,
        };
        let r = self.at(p)?;
        if !used {
            return Ok(None);
        }
        let mut mon = Mon::read(&self.m()[r]);
        if mon.empty() {
            return Ok(None);
        }
        // the game leaves the one that came back here until the next fusion
        if p == Place::Fused && self.fused_kyurem().and_then(|k| partner(k.1)) != Some(mon.species()) {
            return Ok(None);
        }
        if !mon.bad {
            let far = self.dex_files.values().find_map(|f| f.mons.get(&(mon.pv, mon.ot())));
            mon.far_form = far
                .filter(|f| f.0 == mon.species() && f.2 == mon.box_form() && f.1 < self.data.form_count(f.0))
                .map(|f| f.1);
        }
        Ok(Some(mon))
    }

    fn put(&mut self, p: Place, mon: &Mon) -> R<()> {
        let r = self.at(p)?;
        mon.write(&mut self.image.main[r]);
        let key = (mon.pv, mon.ot());
        for f in self.dex_files.values_mut() {
            f.mons.remove(&key);
        }
        if let Some(form) = mon.far_form {
            let name = self.owner_file(mon.species());
            self.dex_file(&name).mons.insert(key, (mon.species(), form, mon.box_form()));
        }
        Ok(())
    }

    /// The dex extension a species' data is kept in.
    fn owner_file(&self, species: u16) -> String {
        format!("{}.dex", self.data.owner(false, species).unwrap_or("eidos"))
    }

    fn dex_file(&mut self, name: &str) -> &mut DexFile {
        self.dex_files.entry(name.to_string()).or_insert_with(DexFile::new)
    }

    fn stats_of(&self, m: &Mon) -> Stats {
        self.data.stats(m.species(), m.form())
    }

    fn level_of(&self, m: &Mon) -> u8 {
        self.data.level_of(self.stats_of(m).growth(), m.exp())
    }

    /// The stats a Pokemon has at its level (POKE_TOOL_CalcParam).
    fn calc(&self, m: &Mon, level: u8) -> [u16; 6] {
        let base = self.stats_of(m).base();
        let (ivs, evs, nature) = (m.ivs(), m.evs(), m.data[B + 0x19] as usize);
        std::array::from_fn(|i| {
            let core = (base[i] as u32 * 2 + ivs[i] as u32 + evs[i] as u32 / 4) * level as u32 / 100;
            if i == 0 {
                return if m.species() == SHEDINJA { 1 } else { (core + level as u32 + 10) as u16 };
            }
            let v = core + 5;
            let (up, down) = (nature / 5 + 1, nature % 5 + 1);
            (if nature >= 25 || up == down {
                v
            } else if i == up {
                v * 110 / 100
            } else if i == down {
                v * 90 / 100
            } else {
                v
            }) as u16
        })
    }

    /// Level, stats and HP of a party record after an edit
    /// (POKE_TOOL_RecalcParam).
    fn recalc(&self, m: &mut Mon) {
        let level = self.level_of(m);
        let stats = self.calc(m, level);
        let single = m.species() == SHEDINJA;
        let Some(t) = &mut m.tail else { return };
        t[4] = level;
        let (hp, old) = (get16(t, 6), get16(t, 8));
        let max = stats[0];
        let hp = match (hp, old) {
            (0, 1..) => 0, // fainted stays fainted
            _ if single => 1,
            (0, 0) => max,
            _ if max < old => hp.min(max),
            _ => hp + (max - old),
        };
        put16(t, 6, hp);
        for (i, v) in stats.into_iter().enumerate() {
            put16(t, 8 + i * 2, v);
        }
    }

    /// The party part of a Pokemon that comes from a box: well, no Mail.
    fn give_tail(&self, m: &mut Mon) {
        if m.tail.is_none() {
            let mut t = vec![0u8; TAIL];
            // MAIL_Init: design 0xFF, the writer's name, message and words empty
            let mail = 0x14;
            t[mail + 5] = self.m()[TRAINER + 0x1A];
            t[mail + 6] = self.m()[TRAINER + 0x1B];
            t[mail + 7] = 0xFF;
            t[mail + 8..mail + 0x18].fill(0xFF);
            t[mail + 0x1E..mail + 0x20].fill(0xFF);
            for i in 0..3 {
                let s = mail + 0x20 + i * 8;
                t[s..s + 2].fill(0xFF);
                t[s + 4..s + 8].fill(0xFF);
            }
            m.tail = Some(t);
            self.recalc(m);
        }
    }

    fn has_mail(m: &Mon) -> bool {
        m.tail.as_ref().is_some_and(|t| t[0x14 + 7] != 0xFF) && MAIL.contains(&m.u16(A + 2))
    }

    fn slot(&self, p: Place) -> Option<Slot> {
        let m = self.mon(p).ok()??;
        if m.bad {
            return Some(Slot {
                species: 0,
                form: 0,
                female: false,
                egg: true,
                shiny: false,
                bad: true,
                name: "Bad Egg".into(),
                level: 0,
            });
        }
        Some(Slot {
            species: m.species(),
            form: m.form(),
            female: m.gender() == 1,
            egg: m.egg(),
            shiny: m.shiny(),
            bad: false,
            name: text(&m.name(C, NICKNAME_MAX)),
            level: self.level_of(&m),
        })
    }

    /// Every place, the Boxes the game does not show yet among them.
    fn places() -> impl Iterator<Item = Place> {
        Self::shown_places().chain([Place::Fused])
    }

    fn shown_places() -> impl Iterator<Item = Place> {
        let party = (0..PARTY_ROOM).map(|index| Place::Party { index });
        let boxes = (0..BOX_COUNT).flat_map(|number| (0..BOX_ROOM).map(move |index| Place::Box { number, index }));
        let battle = (0..PARTY_ROOM).map(|index| Place::Battle { index });
        party.chain(boxes).chain(battle).chain((0..2).map(|index| Place::Daycare { index }))
    }

    /// Whether a Pokemon is the trainer's own (POKE_TOOL_IsBoxOwnedByPlayer).
    fn is_own(&self, m: &Mon) -> bool {
        let t = &self.m()[TRAINER..];
        !m.bad
            && m.ot() == get32(t, 0x10)
            && (m.data[D + 0x1C] >> 7) == t[0x1D]
            && m.name(D, NAME_MAX) == read_name(&t[..16])
    }

    pub fn view(&self) -> View {
        let m = self.m();
        let t = &m[TRAINER..];
        let slots = |n: usize, f: &dyn Fn(usize) -> Place| (0..n).map(|i| self.slot(f(i))).collect::<Vec<_>>();
        let own = Self::places().filter_map(|p| self.mon(p).ok()?).filter(|x| self.is_own(x)).count();
        View {
            dirty: self.dirty(),
            game: self.image.game().id(),
            trainer: TrainerView {
                name: text(&read_name(&t[..16])),
                female: t[0x1D] == 1,
                id: get16(t, 0x10),
                secret: get16(t, 0x12),
                money: get32(m, self.lay().money),
                hours: get16(m, PLAY_TIME),
                minutes: m[PLAY_TIME + 2],
                seconds: m[PLAY_TIME + 3],
                badges: m[self.lay().badges()],
                own,
            },
            party: slots(PARTY_ROOM, &|index| Place::Party { index }),
            boxes: (0..self.boxes())
                .map(|number| BoxView {
                    name: text(&read_name(&m[BOX_HEADER + 4 + number * 40..][..40])),
                    slots: slots(BOX_ROOM, &|index| Place::Box { number, index }),
                })
                .collect(),
            battle: slots(PARTY_ROOM, &|index| Place::Battle { index }),
            battle_locked: get32(m, self.lay().battle_lock()) != 0,
            daycare: slots(2, &|index| Place::Daycare { index }),
            bag: (0..POCKETS.len())
                .map(|p| PocketView {
                    pocket: p as u8,
                    room: self.pocket_room(p),
                    rows: self
                        .pocket(p)
                        .into_iter()
                        .map(|(item, count)| {
                            let mut name = self.data.item_name(item);
                            if let Some(mv) = self.data.machine_move(item) {
                                name = format!("{name} {}", self.data.move_name(mv));
                            }
                            BagRow { item, name, count }
                        })
                        .collect(),
                })
                .collect(),
        }
    }

    pub fn mon_view(&self, p: Place) -> R<Option<MonView>> {
        let Some(m) = self.mon(p)? else { return Ok(None) };
        let g = &self.data;
        let (species, form) = (m.species(), m.form());
        let stats = self.stats_of(&m);
        let level = self.level_of(&m);
        let growth = stats.growth();
        let ratio = stats.gender_ratio();
        let own = stats.abilities();
        let date = |o: usize| {
            let d = &m.data[o..o + 3];
            (d[1] != 0).then(|| Date { year: 2000 + d[0] as u16, month: d[1], day: d[2] })
        };
        let mut abilities: Vec<AbilityView> = Vec::new();
        for (slot, id) in own.into_iter().enumerate() {
            if id != 0 && !(slot == 1 && id == own[0]) {
                abilities.push(AbilityView { slot: slot as u8, id, name: g.ability_name(id) });
            }
        }
        let ability = m.ability();
        let ability_slot = if m.hidden() {
            (ability == own[2]).then_some(2)
        } else if ability == own[0] {
            Some(0)
        } else {
            (ability == own[1]).then_some(1)
        };
        let place = |o: usize| {
            let id = m.u16(o);
            (id, if id == 0 { String::new() } else { g.place_name(id) })
        };
        let (met_place, met_place_name) = place(D + 0x18);
        let (egg_place, egg_place_name) = place(D + 0x16);
        let item = m.u16(A + 2);
        Ok(Some(MonView {
            bad: m.bad,
            species,
            species_name: g.species_name(species),
            known: g.is_species(species),
            form,
            forms: match g.form_count(species) {
                1 => Vec::new(),
                n => (0..n).map(|f| g.form_name(species, f)).collect(),
            },
            nickname: text(&m.name(C, NICKNAME_MAX)),
            nicknamed: m.nicknamed(),
            egg: m.egg(),
            gender: m.gender(),
            genders: match ratio {
                0 => vec![0],
                0xFE => vec![1],
                0xFF => vec![2],
                _ => vec![0, 1],
            },
            shiny: m.shiny(),
            level,
            exp: m.exp(),
            level_exp: [g.exp_for(growth, level.max(1)), g.exp_for(growth, (level + 1).min(100))],
            nature: m.data[B + 0x19],
            ability,
            ability_name: g.ability_name(ability),
            ability_slot,
            abilities,
            item,
            item_name: if item == 0 { String::new() } else { g.item_name(item) },
            friendship: m.data[A + 0xC],
            // (the second field is Gen 5's; poke_tool.c reads the first)
            ball: m.data[D + 0x1B],
            moves: (0..4)
                .map(|i| m.mv(i))
                .filter(|v| v.0 != 0)
                .map(|(id, pp, ups)| MoveView { id, name: g.move_name(id), pp, max_pp: g.max_pp(id, ups), ups })
                .collect(),
            ivs: m.ivs(),
            evs: m.evs(),
            stats: self.calc(&m, level),
            ot_name: text(&m.name(D, NAME_MAX)),
            ot_id: m.ot() as u16,
            ot_secret: (m.ot() >> 16) as u16,
            ot_female: m.data[D + 0x1C] >> 7 != 0,
            met_place,
            met_place_name,
            met_date: date(D + 0x13),
            met_level: m.data[D + 0x1C] & 0x7F,
            egg_place,
            egg_place_name,
            egg_date: date(D + 0x10),
        }))
    }

    /// A name's characters, refused when the game cannot keep or draw it.
    fn name_units(&self, name: &str, room: usize) -> R<Vec<u16>> {
        let units: Vec<u16> = name.trim().encode_utf16().collect();
        if units.is_empty() {
            return Err("Enter a name.".into());
        }
        if units.len() > room {
            return Err(format!("Maximum {room} characters."));
        }
        if units.iter().any(|&u| u < 0x20 || (0xD800..0xE000).contains(&u) || u >= 0xFFFE || u == 0xF000)
            || !self.data.has_glyphs(&units)
        {
            return Err("Contains a character the game cannot display.".into());
        }
        Ok(units)
    }

    fn set_nickname(&self, m: &mut Mon, units: &[u16]) {
        m.set_name(C, NICKNAME_MAX, units);
        let named = units != self.data.species_units(m.species());
        m.set_bit(31, named);
    }

    /// The Ability a Pokemon gets with a new species or form
    /// (POKE_TOOL_UpdateAbilityForSpecies).
    fn update_ability(&self, m: &mut Mon) {
        let [first, second, hidden] = self.stats_of(m).abilities();
        let id = if m.hidden() {
            hidden
        } else if second != 0 && m.pv >> m.ability_bit() & 1 != 0 {
            second
        } else {
            first
        };
        m.set_ability(id);
    }

    fn update_gender(&self, m: &mut Mon) {
        let g = gender_of(self.stats_of(m).gender_ratio(), m.pv);
        m.data[B + 0x18] = m.data[B + 0x18] & !6 | g << 1;
    }

    fn set_form(&self, m: &mut Mon, form: u8) {
        let (box_form, far) = if form < FAR_FORM { (form, None) } else { (0, Some(form)) };
        m.data[B + 0x18] = m.data[B + 0x18] & 7 | box_form << 3;
        m.far_form = far;
    }

    fn set_exp(&self, m: &mut Mon, exp: u32) {
        put32(&mut m.data, A + 8, exp);
    }

    /// A PV with the gender, colour and Ability wanted; what already fits
    /// does not change.
    fn refit(&self, m: &mut Mon, gender: u8, want_shiny: bool, second: Option<bool>) {
        let ratio = self.stats_of(m).gender_ratio();
        let bit = m.ability_bit();
        let second = second.unwrap_or(m.pv >> bit & 1 != 0);
        m.pv = fit_pv(m.pv, m.ot(), ratio, gender, bit, second, want_shiny);
        self.update_gender(m);
    }

    fn put_date(m: &mut Mon, o: usize, d: Date) -> R<()> {
        if !(2000..=2099).contains(&d.year) || !(1..=12).contains(&d.month) || d.day < 1 || d.day > month_days(d) {
            return Err("Invalid date. Years must be between 2000 and 2099.".into());
        }
        m.data[o..o + 3].copy_from_slice(&[(d.year - 2000) as u8, d.month, d.day]);
        Ok(())
    }

    fn place_here(&self) -> u16 {
        self.data.zone_place(get16(self.m(), ZONE))
    }

    /// The stats of a species only a mod has are not there while the mod is
    /// off, so nothing about it can be worked out.
    fn check_known(&self, m: &Mon) -> R<()> {
        if self.data.is_species(m.species()) {
            Ok(())
        } else {
            Err("This Pokémon is from a disabled mod. Enable the mod to edit it.".into())
        }
    }

    fn change_mon(&mut self, at: Place, set: &MonSet) -> R<()> {
        let mut m = self.mon(at)?.ok_or("No Pokémon in this slot.")?;
        if m.bad {
            return Err("A Bad Egg cannot be edited.".into());
        }
        self.check_known(&m)?;
        let g = self.data.clone();
        let mut stats_change = false;

        if let Some(species) = set.species.filter(|&s| s != m.species()) {
            if !g.is_species(species) {
                return Err("That Pokémon is not in this game.".into());
            }
            self.check_fused(&m)?;
            let level = self.level_of(&m);
            let was_shiny = m.shiny();
            put16(&mut m.data, A, species);
            self.set_form(&mut m, 0);
            // the level stays; experience moves to it when the new species
            // grows at another speed
            let growth = self.stats_of(&m).growth();
            if g.level_of(growth, m.exp()) != level {
                self.set_exp(&mut m, g.exp_for(growth, level));
            }
            self.update_gender(&mut m);
            self.update_ability(&mut m);
            debug_assert_eq!(was_shiny, m.shiny());
            if m.egg() {
                m.data[A + 0xC] = self.stats_of(&m).egg_steps();
            } else if !m.nicknamed() {
                self.set_nickname(&mut m, &g.species_units(species));
            }
            stats_change = true;
        }
        if let Some(form) = set.form.filter(|&f| f != m.form()) {
            if form >= g.form_count(m.species()) {
                return Err("This Pokémon does not have that form.".into());
            }
            if self.lay().sequel.is_some() {
                // without the move the game takes the form away as soon as
                // the player is on the map (EVENT_KELDEO_ResetForm)
                if m.species() == KELDEO && form == 1 && !(0..4).any(|i| m.mv(i).0 == SECRET_SWORD) {
                    return Err(format!("This form needs the move {}.", g.move_name(SECRET_SWORD)));
                }
                if m.species() == KYUREM {
                    self.fuse(at, &mut m, form)?;
                }
            }
            self.set_form(&mut m, form);
            self.update_ability(&mut m);
            self.update_gender(&mut m);
            stats_change = true;
        }
        if let Some(egg) = set.egg.filter(|&e| e != m.egg()) {
            m.set_bit(30, egg);
            if egg {
                // as the game hands out an Egg (SCRCMD_PROC_AddEggToParty)
                m.data[A + 0xC] = self.stats_of(&m).egg_steps();
                self.set_nickname(&mut m, g.egg_units());
                if m.u16(D + 0x16) == 0 {
                    put16(&mut m.data, D + 0x16, DAYCARE_PLACE);
                    Self::put_date(&mut m, D + 0x10, self.today)?;
                }
            } else {
                // as an Egg hatches (POKE_TOOL_HatchBoxEgg)
                m.data[A + 0xC] = 0x78;
                let name = g.species_units(m.species());
                self.set_nickname(&mut m, &name);
                put16(&mut m.data, D + 0x18, self.place_here());
                Self::put_date(&mut m, D + 0x13, self.today)?;
            }
        }
        if let Some(name) = &set.nickname {
            if m.egg() {
                return Err("Eggs cannot have a nickname.".into());
            }
            let units = if name.trim().is_empty() {
                g.species_units(m.species())
            } else {
                self.name_units(name, NICKNAME_MAX)?
            };
            self.set_nickname(&mut m, &units);
        }
        if let Some(name) = &set.ot_name {
            let units = self.name_units(name, NAME_MAX)?;
            m.set_name(D, NAME_MAX, &units);
        }
        if let Some(f) = set.ot_female {
            m.data[D + 0x1C] = m.data[D + 0x1C] & 0x7F | u8::from(f) << 7;
        }
        if set.ot_id.is_some() || set.ot_secret.is_some() {
            let was = m.shiny();
            let (id, secret) = (set.ot_id.unwrap_or(m.ot() as u16), set.ot_secret.unwrap_or((m.ot() >> 16) as u16));
            put32(&mut m.data, A + 4, (secret as u32) << 16 | id as u32);
            let gender = m.gender();
            self.refit(&mut m, gender, was, None);
        }
        if set.gender.is_some() || set.shiny.is_some() {
            let gender = set.gender.unwrap_or(m.gender());
            let ratio = self.stats_of(&m).gender_ratio();
            let fits = match ratio {
                0 => gender == 0,
                0xFE => gender == 1,
                0xFF => gender == 2,
                _ => gender < 2,
            };
            if !fits {
                return Err("This Pokémon cannot have that gender.".into());
            }
            let want = set.shiny.unwrap_or(m.shiny());
            self.refit(&mut m, gender, want, None);
        }
        if let Some(slot) = set.ability_slot {
            let own = self.stats_of(&m).abilities();
            let id = *own.get(slot as usize).filter(|&&id| id != 0).ok_or("This Pokémon cannot have that Ability.")?;
            m.data[B + 0x1A] = m.data[B + 0x1A] & !1 | u8::from(slot == 2);
            if slot < 2 && own[1] != 0 && own[1] != own[0] {
                let (gender, was) = (m.gender(), m.shiny());
                self.refit(&mut m, gender, was, Some(slot == 1));
            }
            m.set_ability(id);
        }
        if let Some(id) = set.ability {
            if !g.is_ability(id) {
                return Err("That Ability is not in this game.".into());
            }
            m.set_ability(id);
        }
        if let Some(level) = set.level {
            if !(1..=100).contains(&level) {
                return Err("Level must be between 1 and 100.".into());
            }
            if level != self.level_of(&m) {
                let exp = g.exp_for(self.stats_of(&m).growth(), level);
                self.set_exp(&mut m, exp);
                stats_change = true;
            }
        }
        if let Some(exp) = set.exp {
            let max = g.exp_for(self.stats_of(&m).growth(), 100);
            if exp > max {
                return Err(format!("Experience cannot exceed {max}."));
            }
            stats_change |= exp != m.exp();
            self.set_exp(&mut m, exp);
        }
        if let Some(n) = set.nature {
            if n >= 25 {
                return Err("That Nature is not in this game.".into());
            }
            stats_change |= n != m.data[B + 0x19];
            m.data[B + 0x19] = n;
        }
        if let Some(item) = set.item.filter(|&i| i != m.u16(A + 2)) {
            if item != 0 && !g.is_item(item) {
                return Err("That item is not in this game.".into());
            }
            if MAIL.contains(&item) {
                return Err("Mail must be written in-game.".into());
            }
            if Self::has_mail(&m) {
                return Err("Remove the Mail from this Pokémon in-game first.".into());
            }
            put16(&mut m.data, A + 2, item);
        }
        if let Some(v) = set.friendship {
            m.data[A + 0xC] = v;
        }
        if let Some(ball) = set.ball {
            if !g.is_ball(ball) {
                return Err("That Poké Ball is not in this game.".into());
            }
            m.data[D + 0x1B] = ball;
        }
        if let Some(mv) = &set.mv {
            self.change_move(&mut m, mv)?;
        }
        if let Some(ivs) = set.ivs {
            if ivs.iter().any(|&v| v > 31) {
                return Err("IVs must be between 0 and 31.".into());
            }
            let word = m.u32(B + 0x10) >> 30 << 30;
            let word = ivs.iter().enumerate().fold(word, |w, (i, &v)| w | (v as u32) << (5 * i));
            put32(&mut m.data, B + 0x10, word);
            stats_change = true;
        }
        if let Some(evs) = set.evs {
            let sum = |e: [u8; 6]| e.iter().map(|&v| v as u32).sum::<u32>();
            // (a Pokemon past the limit may come down in steps)
            if sum(evs) > EV_TOTAL.max(sum(m.evs())) {
                return Err(format!("Total EVs cannot exceed {EV_TOTAL}."));
            }
            m.data[A + 0x10..A + 0x16].copy_from_slice(&evs);
            stats_change = true;
        }
        for (place, o) in [(set.met_place, D + 0x18), (set.egg_place, D + 0x16)] {
            if let Some(id) = place {
                if !g.is_place(id) {
                    return Err("That location is not in this game.".into());
                }
                put16(&mut m.data, o, id);
            }
        }
        if let Some(d) = set.met_date {
            Self::put_date(&mut m, D + 0x13, d)?;
        }
        if let Some(d) = set.egg_date {
            Self::put_date(&mut m, D + 0x10, d)?;
        }
        if set.no_egg_met {
            m.data[D + 0x10..D + 0x13].fill(0);
            put16(&mut m.data, D + 0x16, 0);
        }
        if let Some(l) = set.met_level {
            if l > 100 {
                return Err("Level cannot exceed 100.".into());
            }
            m.data[D + 0x1C] = m.data[D + 0x1C] & 0x80 | l;
        }
        if stats_change {
            self.recalc(&mut m);
        }
        self.put(at, &m)
    }

    // -- Kyurem (Black 2 and White 2) ----------------------------------

    /// The Kyurem that is fused, and its form. The save has room for one.
    fn fused_kyurem(&self) -> Option<(Place, u8)> {
        self.lay().sequel.as_ref()?;
        Self::shown_places().find_map(|p| {
            let m = self.mon(p).ok()??;
            (!m.bad && m.species() == KYUREM && partner(m.form()).is_some()).then_some((p, m.form()))
        })
    }

    /// Kyurem holds another Pokemon, which would be lost with it.
    fn check_fused(&self, m: &Mon) -> R<()> {
        let holds = m.species() == KYUREM && partner(m.form()).is_some() && self.mon(Place::Fused)?.is_some();
        if holds {
            return Err("This Kyurem is fused. Change its form first.".into());
        }
        Ok(())
    }

    /// Fuses the Kyurem at `at` or separates it, as the DNA Splicers do
    /// (plist_demo.c, PLIST_DEMO_FuseMon and PLIST_DEMO_SeparateMon). Its
    /// partner comes out of a Box and goes back into one: the party keeps
    /// its order.
    fn fuse(&mut self, at: Place, m: &mut Mon, form: u8) -> R<()> {
        let boxes = |s: &Session| {
            let number = 0..s.boxes();
            number.flat_map(|number| (0..BOX_ROOM).map(move |index| Place::Box { number, index })).collect::<Vec<_>>()
        };
        let (old, new) = (partner(m.form()), partner(form));
        if old.is_some() {
            if let Some(mut other) = self.mon(Place::Fused)? {
                let free = boxes(self).into_iter().find(|&p| self.mon(p).is_ok_and(|m| m.is_none()));
                self.box_part(&mut other)?;
                self.put(free.ok_or("The Boxes are full.")?, &other)?;
            }
        }
        if let Some(species) = new {
            if self.fused_kyurem().is_some_and(|k| k.0 != at) {
                return Err("Another Kyurem is already fused.".into());
            }
            let fits = |p: &Place| {
                self.mon(*p).ok().flatten().is_some_and(|x| !x.bad && !x.egg() && x.species() == species)
            };
            let from = boxes(self).into_iter().find(fits);
            let from = from.ok_or_else(|| format!("Put {} in a Box first.", self.data.species_name(species)))?;
            let mut other = self.mon(from)?.ok_or("No Pokémon in this slot.")?;
            self.give_tail(&mut other);
            self.put(Place::Fused, &other)?;
            self.take_out(from)?;
        }
        let kind = |p: Option<u16>| p.map_or(0, |s| if s == RESHIRAM { 1 } else { 2 });
        for i in 0..4 {
            let (id, pp, ups) = m.mv(i);
            if let Some(row) = KYUREM_MOVES.iter().find(|r| r[kind(old)] == id) {
                let id = row[kind(new)];
                m.set_mv(i, (id, pp.min(self.data.max_pp(id, ups)), ups));
            }
        }
        if old.is_some() != new.is_some() {
            self.switch_splicers(new.is_some())?;
        }
        Ok(())
    }

    /// The DNA Splicers that fuse and those that separate take each other's
    /// place in the Bag and among the shortcuts
    /// (MYITEM_SAVEDATA_SwitchDnaSplicers, SHORTCUT_SAVE_SwitchDnaSplicers).
    fn switch_splicers(&mut self, fused: bool) -> R<()> {
        let Some(own) = &self.lay().sequel else { return Ok(()) };
        let (from, to) = (usize::from(!fused), usize::from(fused));
        let (o, n) = POCKETS[KEY_POCKET];
        let slots = BAG + o..BAG + o + n * 4;
        if self.pocket(KEY_POCKET).iter().any(|r| r.0 == DNA_SPLICERS[to]) {
            self.set_item(DNA_SPLICERS[from], 0)?;
        }
        let m = &mut self.image.main;
        for slot in m[slots].chunks_exact_mut(4).filter(|s| get16(s, 0) == DNA_SPLICERS[from]) {
            put16(slot, 0, DNA_SPLICERS[to]);
        }
        let bit = |i: usize| (own.free_space + (DNA_SPLICERS[i] >> 3) as usize, DNA_SPLICERS[i] & 7);
        let kept = m[bit(from).0] >> bit(from).1 & 1;
        let (byte, at) = bit(to);
        m[byte] = m[byte] & !(1 << at) | kept << at;
        for id in m[own.shortcuts..own.shortcuts + 34].iter_mut().filter(|id| **id == SPLICER_SHORTCUTS[from]) {
            *id = SPLICER_SHORTCUTS[to];
        }
        Ok(())
    }

    fn change_move(&self, m: &mut Mon, set: &MoveSet) -> R<()> {
        let g = &self.data;
        let i = set.slot;
        if i >= 4 {
            return Err("Invalid location.".into());
        }
        let used = (0..4).filter(|&k| m.mv(k).0 != 0).count();
        match set.id {
            Some(0) => {
                if used < 2 {
                    return Err("A Pokémon needs at least one move.".into());
                }
                // the moves after it move up (POKE_TOOL_DeleteMoveSlot)
                for k in i..3 {
                    let next = m.mv(k + 1);
                    m.set_mv(k, next);
                }
                m.set_mv(3, (0, 0, 0));
                return Ok(());
            }
            Some(id) => {
                if !g.is_move(id) {
                    return Err("That move is not in this game.".into());
                }
                if (0..4).any(|k| k != i && m.mv(k).0 == id) {
                    return Err("It already knows that move.".into());
                }
                let i = i.min(used);
                if m.mv(i).0 != id {
                    m.set_mv(i, (id, g.max_pp(id, 0), 0));
                }
            }
            None if m.mv(i).0 == 0 => return Err("No move in this slot.".into()),
            None => {}
        }
        let (id, mut pp, mut ups) = m.mv(i.min(used));
        if let Some(n) = set.ups {
            if n > 3 {
                return Err("A move can have at most 3 PP Ups.".into());
            }
            // a PP Up also gives the PP it adds
            let (old, new) = (g.max_pp(id, ups), g.max_pp(id, n));
            pp = if new >= old { pp.saturating_add(new - old).min(new) } else { pp.min(new) };
            ups = n;
        }
        if let Some(n) = set.pp {
            let max = g.max_pp(id, ups);
            if n > max {
                return Err(format!("This move can have at most {max} PP."));
            }
            pp = n;
        }
        m.set_mv(i.min(used), (id, pp, ups));
        Ok(())
    }

    /// A new Pokemon of the trainer's own, made as the game makes one
    /// (POKE_TOOL_SetupBoxParamEx, then SAVE_EVENT_WriteMode).
    fn new_mon(&mut self, species: u16, level: u8) -> R<Mon> {
        let g = self.data.clone();
        if !g.is_species(species) {
            return Err("That Pokémon is not in this game.".into());
        }
        if !(1..=100).contains(&level) {
            return Err("Level must be between 1 and 100.".into());
        }
        let trainer = self.m()[TRAINER..TRAINER + 0x1E].to_vec();
        let ot = get32(&trainer, 0x10);
        let mut pv = self.rand();
        if shiny(pv, ot) {
            pv ^= 0x1000_0000;
        }
        let mut m = Mon { pv, flags: 0, data: [0; 0x80], tail: None, bad: false, far_form: None };
        let stats = g.stats(species, 0);
        put16(&mut m.data, A, species);
        put32(&mut m.data, A + 4, ot);
        put32(&mut m.data, A + 8, g.exp_for(stats.growth(), level));
        m.data[A + 0xC] = stats.friendship();
        m.data[A + 0xF] = trainer[0x1A];
        let ivs = self.rand() & 0x3FFF_FFFF;
        put32(&mut m.data, B + 0x10, ivs);
        m.data[B + 0x19] = (self.rand() % 25) as u8;
        m.data[C + 0x17] = trainer[0x1B];
        m.data[D + 0x1B] = 4; // Poke Ball
        m.data[D + 0x1C] = level | trainer[0x1D] << 7;
        m.set_name(D, NAME_MAX, &read_name(&trainer[..16]));
        self.set_nickname(&mut m, &g.species_units(species));
        self.update_ability(&mut m);
        self.update_gender(&mut m);
        for (i, id) in g.default_moves(species, 0, level).into_iter().enumerate() {
            m.set_mv(i, (id, g.max_pp(id, 0), 0));
        }
        put16(&mut m.data, D + 0x18, self.place_here());
        Self::put_date(&mut m, D + 0x13, self.today)?;
        Ok(m)
    }

    /// Puts a Pokemon in an empty place, with the party part when the place
    /// has one.
    fn place(&mut self, at: Place, mut m: Mon) -> R<()> {
        match at {
            Place::Party { .. } => {
                let n = self.party_count();
                if n == PARTY_ROOM {
                    return Err("The party is full.".into());
                }
                self.give_tail(&mut m);
                self.put(Place::Party { index: n }, &m)?;
                put32(&mut self.image.main, PARTY + 4, n as u32 + 1);
                self.image.main[PARTY_FLAGS] |= 1 << n;
            }
            Place::Daycare { index } => {
                self.give_tail(&mut m);
                self.put(at, &m)?;
                let o = self.daycare(index);
                put32(&mut self.image.main, o, 1);
                put32(&mut self.image.main, o + 0xE0, 0);
            }
            _ => {
                self.box_part(&mut m)?;
                self.put(at, &m)?;
            }
        }
        Ok(())
    }

    /// The record as a box keeps it: no party part, full PP
    /// (BOX_SAVEDATA_SetPokemon).
    fn box_part(&self, m: &mut Mon) -> R<()> {
        if Self::has_mail(m) {
            return Err("A Pokémon holding Mail cannot be stored in a Box.".into());
        }
        if m.tail.take().is_some() {
            for i in 0..4 {
                let (id, _, ups) = m.mv(i);
                if id != 0 {
                    m.set_mv(i, (id, self.data.max_pp(id, ups), ups));
                }
            }
        }
        Ok(())
    }

    fn check_free(&self, at: Place) -> R<()> {
        self.check_battle(at)?;
        match self.mon(at)? {
            Some(_) => Err("This slot already has a Pokémon.".into()),
            None => Ok(()),
        }
    }

    fn check_battle(&self, at: Place) -> R<()> {
        if matches!(at, Place::Battle { .. }) && get32(self.m(), self.lay().battle_lock()) != 0 {
            return Err("The Battle Box is locked for a competition.".into());
        }
        Ok(())
    }

    /// Whether the party keeps a Pokemon that is no Egg without `index`.
    fn check_last(&self, at: Place) -> R<()> {
        self.check_battle(at)?;
        match at {
            Place::Party { index } => {
                let left = (0..self.party_count())
                    .filter(|&i| i != index)
                    .filter_map(|index| self.mon(Place::Party { index }).ok()?)
                    .any(|m| !m.bad && !m.egg());
                left.then_some(()).ok_or("The party needs at least one non-Egg Pokémon.".into())
            }
            Place::Daycare { .. } if get32(self.m(), self.lay().egg_ready()) != 0 => {
                Err("An Egg is waiting at the Day Care. Pick it up in-game first.".into())
            }
            _ => Ok(()),
        }
    }

    fn take_out(&mut self, at: Place) -> R<()> {
        match at {
            Place::Party { index } => {
                // the ones after it move up (POKEPARTY_RemoveMember)
                let n = self.party_count();
                let start = PARTY + 8;
                self.image.main.copy_within(start + (index + 1) * PARTY_MON..start + n * PARTY_MON, start + index * PARTY_MON);
                let last = self.at(Place::Party { index: n - 1 })?;
                Mon::clear(&mut self.image.main[last]);
                put32(&mut self.image.main, PARTY + 4, n as u32 - 1);
            }
            Place::Daycare { index } => {
                let o = self.daycare(index);
                put32(&mut self.image.main, o, 0);
            }
            _ => {
                let r = self.at(at)?;
                Mon::clear(&mut self.image.main[r]);
            }
        }
        Ok(())
    }

    fn move_mon(&mut self, from: Place, to: Place) -> R<()> {
        if from == to {
            return Ok(());
        }
        let mut a = self.mon(from)?.ok_or("No Pokémon in this slot.")?;
        self.check_battle(from)?;
        self.check_battle(to)?;
        if a.bad {
            return Err("A Bad Egg cannot be edited.".into());
        }
        self.check_known(&a)?;
        let both_party = matches!((from, to), (Place::Party { .. }, Place::Party { .. }));
        match self.mon(to)? {
            Some(b) if b.bad => Err("A Bad Egg cannot be edited.".into()),
            Some(mut b) => {
                self.check_known(&b)?;
                if matches!(from, Place::Daycare { .. }) || matches!(to, Place::Daycare { .. }) {
                    return Err("This slot already has a Pokémon.".into());
                }
                if !both_party {
                    // the party must keep one that is no Egg
                    if a.egg() && matches!(to, Place::Party { .. }) {
                        self.check_last(to)?;
                    }
                    if b.egg() && matches!(from, Place::Party { .. }) {
                        self.check_last(from)?;
                    }
                }
                for (m, p) in [(&mut a, to), (&mut b, from)] {
                    if matches!(p, Place::Party { .. }) {
                        self.give_tail(m);
                    } else {
                        self.box_part(m)?;
                    }
                }
                self.put(to, &a)?;
                self.put(from, &b)
            }
            None => {
                if both_party {
                    // to the end of the party
                    self.take_out(from)?;
                    return self.place(to, a);
                }
                self.check_last(from)?;
                // (tried on a copy first, so a refusal changes nothing)
                let mut trial = a.clone();
                if !matches!(to, Place::Party { .. } | Place::Daycare { .. }) {
                    self.box_part(&mut trial)?;
                } else if matches!(to, Place::Party { .. }) && self.party_count() == PARTY_ROOM {
                    return Err("The party is full.".into());
                }
                self.take_out(from)?;
                self.place(to, a)
            }
        }
    }

    // -- Trainer -------------------------------------------------------

    fn change_trainer(&mut self, set: &TrainerSet) -> R<()> {
        let name = set.name.as_ref().map(|n| self.name_units(n, NAME_MAX)).transpose()?;
        if set.money.is_some_and(|v| v > MONEY_MAX) {
            return Err(format!("Money cannot exceed {MONEY_MAX}."));
        }
        if set.hours.is_some_and(|v| v > HOURS_MAX) {
            return Err(format!("Play time cannot exceed {HOURS_MAX} hours."));
        }
        if set.minutes.is_some_and(|v| v > 59) || set.seconds.is_some_and(|v| v > 59) {
            return Err("Minutes and seconds cannot exceed 59.".into());
        }
        let own: Vec<Place> = if set.follow {
            Self::places().filter(|&p| self.mon(p).ok().flatten().is_some_and(|m| self.is_own(&m))).collect()
        } else {
            Vec::new()
        };
        let lay = self.lay();
        let m = &mut self.image.main;
        if let Some(units) = name {
            // the characters after the end stay as they were
            for (i, &u) in units.iter().enumerate() {
                put16(m, TRAINER + i * 2, u);
            }
            put16(m, TRAINER + units.len() * 2, 0xFFFF);
        }
        if let Some(v) = set.id {
            put16(m, TRAINER + 0x10, v);
        }
        if let Some(v) = set.secret {
            put16(m, TRAINER + 0x12, v);
        }
        if let Some(v) = set.female {
            m[TRAINER + 0x1D] = u8::from(v);
        }
        if let Some(v) = set.money {
            put32(m, lay.money, v);
        }
        if let Some(v) = set.hours {
            put16(m, PLAY_TIME, v);
        }
        if let Some(v) = set.minutes {
            m[PLAY_TIME + 2] = v;
        }
        if let Some(v) = set.seconds {
            m[PLAY_TIME + 3] = v;
        }
        if let Some(v) = set.badges {
            m[lay.badges()] = v;
        }
        let v = self.view_trainer();
        for p in own {
            let set = MonSet {
                ot_name: Some(v.0.clone()),
                ot_id: Some(v.1),
                ot_secret: Some(v.2),
                ot_female: Some(v.3),
                ..MonSet::default()
            };
            self.change_mon(p, &set)?;
        }
        Ok(())
    }

    fn view_trainer(&self) -> (String, u16, u16, bool) {
        let t = &self.m()[TRAINER..];
        (text(&read_name(&t[..16])), get16(t, 0x10), get16(t, 0x12), t[0x1D] == 1)
    }

    // -- Bag -----------------------------------------------------------

    fn pocket_room(&self, p: usize) -> usize {
        POCKETS[p].1
    }

    /// A pocket's items: the block's, and for the TMs the ones mods add
    /// (sdk/tm_pocket.c).
    fn pocket(&self, p: usize) -> Vec<(u16, u16)> {
        let (o, n) = POCKETS[p];
        let m = &self.m()[BAG + o..BAG + o + n * 4];
        let mut out: Vec<(u16, u16)> =
            m.chunks_exact(4).map(|r| (get16(r, 0), get16(r, 2))).filter(|r| r.0 != 0 && r.1 != 0).collect();
        if p == TM_POCKET {
            for r in self.bag_files.iter().filter(|(f, _)| self.reads_bag(f)).flat_map(|(_, rows)| rows) {
                if !out.iter().any(|o| o.0 == r.0) {
                    out.push(*r);
                }
            }
            out.sort_by_key(|r| self.data.machine_order(r.0));
        }
        out
    }

    /// Whether the game reads a `.bag` file: an enabled mod's, or its own.
    fn reads_bag(&self, file: &str) -> bool {
        let name = file.trim_end_matches(".bag");
        name == "eidos" || self.data.layers.iter().any(|l| l.name == name)
    }

    fn set_item(&mut self, item: u16, count: u16) -> R<()> {
        let g = self.data.clone();
        // one the save holds may go, also when this game does not know it
        let held = (0..POCKETS.len()).find(|&p| self.pocket(p).iter().any(|r| r.0 == item));
        let p = match held {
            Some(p) => p,
            None if g.is_item(item) => g.pocket(item).ok_or("This item cannot be placed in the Bag.")? as usize,
            None => return Err("That item is not in this game.".into()),
        };
        let max = if p == TM_POCKET { 1 } else { 999 };
        if count > max {
            return Err(format!("The Bag can hold at most {max} of this item."));
        }
        let mut rows = self.pocket(p);
        match rows.iter().position(|r| r.0 == item) {
            Some(i) if count == 0 => {
                rows.remove(i);
            }
            Some(i) => rows[i].1 = count,
            None if count == 0 => return Ok(()),
            None => rows.push((item, count)),
        }
        match p {
            BERRY_POCKET => rows.sort_by_key(|r| r.0),
            TM_POCKET => rows.sort_by_key(|r| g.machine_order(r.0)),
            _ => {}
        }
        let (added, own): (Vec<_>, Vec<_>) = rows.into_iter().partition(|r| p == TM_POCKET && g.is_added_tm(r.0));
        let (o, n) = POCKETS[p];
        if own.len() > n {
            return Err("This pocket is full.".into());
        }
        let m = &mut self.image.main[BAG + o..BAG + o + n * 4];
        m.fill(0);
        for (i, (item, count)) in own.into_iter().enumerate() {
            put16(m, i * 4, item);
            put16(m, i * 4 + 2, count);
        }
        if p == TM_POCKET {
            let files: Vec<String> = self.bag_files.keys().filter(|f| self.reads_bag(f)).cloned().collect();
            for f in files {
                self.bag_files.insert(f, Vec::new());
            }
            for r in added {
                let f = format!("{}.bag", g.owner(true, r.0).unwrap_or("eidos"));
                self.bag_files.entry(f).or_default().push(r);
            }
        }
        Ok(())
    }

    // -- Pokedex -------------------------------------------------------

    /// The byte and bit of a species in a row: 0 caught, 1 to 4 seen, 5 to
    /// 8 shown. The save has room for species 1 to 672, the rest is in the
    /// mod's file.
    fn dex_bit(&self, row: usize, species: u16) -> bool {
        let bit = species as usize - 1;
        let byte = if bit >> 3 < 0x54 {
            self.m()[self.lay().dex + 8 + row * 0x54 + (bit >> 3)]
        } else {
            self.dex_files.get(&self.owner_file(species)).map_or(0, |f| f.head[8 + row * DEX_ROW + (bit >> 3)])
        };
        byte >> (bit & 7) & 1 != 0
    }

    fn set_dex_bit(&mut self, row: usize, species: u16, on: bool) {
        if self.dex_bit(row, species) == on {
            return;
        }
        let bit = species as usize - 1;
        let dex = self.lay().dex;
        let byte = if bit >> 3 < 0x54 {
            &mut self.image.main[dex + 8 + row * 0x54 + (bit >> 3)]
        } else {
            let name = self.owner_file(species);
            &mut self.dex_file(&name).head[8 + row * DEX_ROW + (bit >> 3)]
        };
        *byte ^= 1 << (bit & 7);
    }

    /// The bit of a form the save has room for.
    fn form_bit(&self, species: u16, form: u16) -> Option<usize> {
        let mut base = 0;
        for &(s, n) in self.data.dex_form_rows() {
            if s == species {
                return (form < n).then_some(base + form as usize);
            }
            base += n as usize;
        }
        None
    }

    fn form_byte(&self, row: usize, bit: usize) -> usize {
        self.lay().dex_forms() + row * self.lay().dex_form_row + (bit >> 3)
    }

    /// A form seen (`shown` false) or the one shown, normal or shiny.
    fn dex_form(&self, shown: bool, shiny: bool, species: u16, form: u16) -> bool {
        let row = usize::from(shown) * 2 + usize::from(shiny);
        match self.form_bit(species, form) {
            Some(b) => self.m()[self.form_byte(row, b)] >> (b & 7) & 1 != 0,
            None => self
                .dex_files
                .get(&self.owner_file(species))
                .and_then(|f| f.forms.get(&species))
                .map_or_else(
                    // seen before a mod gave it forms: its first form
                    || {
                        form == 0
                            && self.data.dex_form_rows().iter().all(|r| r.0 != species)
                            && [1, 2].iter().any(|r| self.dex_bit(r + row * 2, species))
                    },
                    |r| r[row * FORM_ROW + (form as usize >> 3)] >> (form & 7) & 1 != 0,
                ),
        }
    }

    fn set_dex_form(&mut self, shown: bool, shiny: bool, species: u16, form: u16, on: bool) {
        if self.dex_form(shown, shiny, species, form) == on {
            return;
        }
        let row = usize::from(shown) * 2 + usize::from(shiny);
        if let Some(b) = self.form_bit(species, form) {
            let o = self.form_byte(row, b);
            self.image.main[o] ^= 1 << (b & 7);
            return;
        }
        // a new record starts with what the species' rows say
        let table = self.data.dex_form_rows().iter().any(|r| r.0 == species);
        let first: [bool; 4] = std::array::from_fn(|r| !table && self.dex_form(r > 1, r % 2 == 1, species, 0));
        let name = self.owner_file(species);
        let rec = self.dex_file(&name).forms.entry(species).or_insert_with(|| {
            let mut v = vec![0; 4 * FORM_ROW];
            first.iter().enumerate().for_each(|(r, &on)| v[r * FORM_ROW] = u8::from(on));
            v
        });
        let byte = &mut rec[row * FORM_ROW + (form as usize >> 3)];
        *byte = *byte & !(1 << (form & 7)) | u8::from(on) << (form & 7);
    }

    fn dex_seen(&self, species: u16) -> bool {
        (1..5).any(|r| self.dex_bit(r, species))
    }

    /// Which picture the Pokedex shows (ZUKAN_SAVE_UpdateViewFlags).
    fn dex_show(&mut self, species: u16, female: bool, shiny: bool, form: u16) {
        let n = self.data.dex_form_count(species);
        if n >= 2 {
            for k in 0..n {
                for s in [false, true] {
                    self.set_dex_form(true, s, species, k, false);
                }
            }
            let form = if form >= n { 0 } else { form };
            self.set_dex_form(true, shiny, species, form, true);
            if self.form_bit(species, form).is_none() && self.form_bit(species, 0).is_some() {
                self.set_dex_form(true, shiny, species, 0, true);
            }
        }
        for r in 0..4 {
            self.set_dex_bit(5 + r, species, r == usize::from(female) + 2 * usize::from(shiny));
        }
    }

    /// A Pokemon seen (ZUKAN_SAVE_RegisterSeen).
    fn dex_see(&mut self, species: u16, female: bool, shiny: bool, form: u16) {
        if !self.dex_seen(species) {
            self.dex_show(species, female, shiny, form);
        }
        self.set_dex_bit(1 + usize::from(female) + 2 * usize::from(shiny), species, true);
        let n = self.data.dex_form_count(species);
        if n < 2 {
            return;
        }
        let form = if form >= n { 0 } else { form };
        // these change form in battle: the game marks all their forms
        if matches!(species, 351 | 421 | 555 | 648) {
            for k in 0..n {
                if self.form_bit(species, k).is_some() {
                    self.set_dex_form(false, shiny, species, k, true);
                }
            }
        }
        self.set_dex_form(false, shiny, species, form, true);
    }

    fn language_bit(species: u16, language: u8) -> Option<usize> {
        let l = match language {
            1..=5 => language - 1,
            7 | 8 => language - 2,
            _ => return None,
        };
        (species <= 493).then_some((species as usize - 1) * 7 + l as usize)
    }

    fn set_language(&mut self, species: u16, language: u8, on: bool) {
        if let Some(b) = Self::language_bit(species, language) {
            let o = self.lay().dex_languages() + (b >> 3);
            let byte = &mut self.image.main[o];
            *byte = *byte & !(1 << (b & 7)) | u8::from(on) << (b & 7);
        }
    }

    fn has_language(&self, species: u16, language: u8) -> bool {
        let row = &self.m()[self.lay().dex_languages()..];
        Self::language_bit(species, language).is_some_and(|b| row[b >> 3] >> (b & 7) & 1 != 0)
    }

    /// A Pokemon caught (ZUKAN_SAVE_RegisterCaught).
    fn dex_catch(&mut self, m: &Mon) {
        let s = m.species();
        let spinda = self.lay().dex_spinda();
        if s == SPINDA && get32(self.m(), spinda) == 0 {
            put32(&mut self.image.main, spinda, m.pv);
        }
        self.dex_see(s, m.gender() == 1, m.shiny(), m.form() as u16);
        self.set_language(s, m.data[A + 0xF], true);
        self.set_dex_bit(0, s, true);
    }

    fn dex_forget(&mut self, species: u16) {
        for r in 0..9 {
            self.set_dex_bit(r, species, false);
        }
        for k in 0..self.data.dex_form_count(species) {
            for r in 0..4 {
                self.set_dex_form(r > 1, r % 2 == 1, species, k, false);
            }
        }
        for l in 1..=8 {
            self.set_language(species, l, false);
        }
    }

    /// The gender a species is first shown in.
    fn first_gender(&self, species: u16) -> bool {
        self.data.stats(species, 0).gender_ratio() == 0xFE
    }

    pub fn dex(&self) -> DexView {
        let list = self.data.lists();
        DexView {
            national: get32(self.m(), self.lay().dex + 4) & 1 != 0,
            species: list
                .species
                .into_iter()
                .map(|s| DexRow { seen: self.dex_seen(s.id), caught: self.dex_bit(0, s.id), id: s.id, name: s.name })
                .collect(),
        }
    }

    pub fn dex_detail(&self, species: u16) -> R<DexDetail> {
        if !self.data.is_species(species) {
            return Err("That Pokémon is not in this game.".into());
        }
        let n = self.data.dex_form_count(species);
        let forms = if n < 2 { 0..0 } else { 0..n };
        Ok(DexDetail {
            id: species,
            name: self.data.species_name(species),
            caught: self.dex_bit(0, species),
            seen: std::array::from_fn(|r| self.dex_bit(1 + r, species)),
            genders: match self.data.stats(species, 0).gender_ratio() {
                0 => vec![0],
                0xFE => vec![1],
                0xFF => vec![2],
                _ => vec![0, 1],
            },
            forms: forms
                .map(|form| DexForm {
                    form,
                    name: self.data.form_name(species, form as u8),
                    seen: self.dex_form(false, false, species, form),
                    shiny: self.dex_form(false, true, species, form),
                })
                .collect(),
            languages: (species <= 493)
                .then(|| (1..=8).filter(|&l| self.has_language(species, l)).collect()),
        })
    }

    fn change_dex(&mut self, species: u16, set: &DexSet) -> R<()> {
        if !self.data.is_species(species) {
            return Err("That Pokémon is not in this game.".into());
        }
        self.dex_touched.insert(species);
        let female = self.first_gender(species);
        if let Some(on) = set.seen {
            if on && !self.dex_seen(species) {
                self.dex_see(species, female, false, 0);
            } else if !on {
                self.dex_forget(species);
            }
        }
        if let Some(on) = set.caught {
            if on {
                if !self.dex_seen(species) {
                    self.dex_see(species, female, false, 0);
                }
                let language = self.m()[TRAINER + 0x1A];
                self.set_language(species, language, true);
            } else {
                for l in 1..=8 {
                    self.set_language(species, l, false);
                }
            }
            self.set_dex_bit(0, species, on);
        }
        if let Some((row, on)) = set.row.filter(|r| r.0 < 4) {
            let (f, s) = (row % 2 == 1, row / 2 == 1);
            if on {
                let form = (0..self.data.dex_form_count(species)).find(|&k| self.dex_form(false, s, species, k));
                self.dex_see(species, f, s, form.unwrap_or(0));
            } else {
                self.set_dex_bit(1 + row, species, false);
                if !self.dex_seen(species) {
                    self.dex_forget(species);
                } else {
                    if !(1..3).any(|r| self.dex_bit(r + 2 * usize::from(s), species)) {
                        // no Pokemon of this colour was seen: none of its forms
                        for k in 0..self.data.dex_form_count(species) {
                            self.set_dex_form(false, s, species, k, false);
                        }
                    }
                    self.dex_reshow(species);
                }
            }
        }
        if let Some((form, s, on)) = set.form {
            let n = self.data.dex_form_count(species);
            if n < 2 || form >= n {
                return Err("This Pokémon does not have that form.".into());
            }
            if on {
                // keep the gender already seen in this colour
                let g = (0..2).find(|&g| self.dex_bit(1 + g + 2 * usize::from(s), species));
                if g.is_none() {
                    self.dex_see(species, female, s, form);
                }
                self.set_dex_form(false, s, species, form, true);
            } else {
                self.set_dex_form(false, s, species, form, false);
                if !(0..n).any(|k| self.dex_form(false, s, species, k)) {
                    for g in 0..2 {
                        self.set_dex_bit(1 + g + 2 * usize::from(s), species, false);
                    }
                }
                if self.dex_seen(species) {
                    self.dex_reshow(species);
                } else {
                    self.dex_forget(species);
                }
            }
        }
        if let Some((l, on)) = set.language {
            if on && !self.dex_bit(0, species) {
                return Err("Mark it as caught first.".into());
            }
            self.set_language(species, l, on);
        }
        Ok(())
    }

    /// Shows something still seen after a mark went.
    fn dex_reshow(&mut self, species: u16) {
        let n = self.data.dex_form_count(species);
        let row = (0..4).find(|&r| self.dex_bit(5 + r, species));
        if let Some(r) = row.filter(|&r| self.dex_bit(1 + r, species)) {
            if n < 2 || (0..n).any(|k| self.dex_form(true, r > 1, species, k) && self.dex_form(false, r > 1, species, k)) {
                return;
            }
        }
        for r in 0..4 {
            if self.dex_bit(1 + r, species) {
                let form = (0..n).find(|&k| self.dex_form(false, r > 1, species, k)).unwrap_or(0);
                self.dex_show(species, r % 2 == 1, r > 1, form);
                return;
            }
        }
    }

    // -- Changes -------------------------------------------------------

    /// Makes one change. A refused one changes nothing.
    pub fn change(&mut self, c: &Change) -> R<()> {
        let keep = (self.image.main.clone(), self.dex_files.clone(), self.bag_files.clone());
        let r = self.apply(c);
        if r.is_err() {
            (self.image.main, self.dex_files, self.bag_files) = keep;
        }
        r
    }

    fn apply(&mut self, c: &Change) -> R<()> {
        match c {
            Change::Trainer { set } => self.change_trainer(set),
            Change::Mon { at, set } => {
                self.check_battle(*at)?;
                if set.egg == Some(true) {
                    self.check_last(*at)?;
                    if matches!(at, Place::Daycare { .. } | Place::Battle { .. }) {
                        return Err("An Egg cannot be placed here.".into());
                    }
                }
                self.change_mon(*at, set)
            }
            Change::Add { at, species, level } => {
                self.check_free(*at)?;
                let m = self.new_mon(*species, *level)?;
                self.place(*at, m)
            }
            Change::Remove { at } => {
                let m = self.mon(*at)?.ok_or("No Pokémon in this slot.")?;
                self.check_last(*at)?;
                self.check_fused(&m)?;
                self.take_out(*at)
            }
            Change::Move { from, to } => {
                if let Some(m) = self.mon(*from)? {
                    if m.egg() && matches!(to, Place::Daycare { .. } | Place::Battle { .. }) {
                        return Err("An Egg cannot be moved there.".into());
                    }
                }
                self.move_mon(*from, *to)
            }
            Change::Item { item, count } => {
                // one item to the player, whichever of the two the Bag holds
                let fused = self.lay().sequel.is_some() && *item == DNA_SPLICERS[0] && self.fused_kyurem().is_some();
                self.set_item(if fused { DNA_SPLICERS[1] } else { *item }, *count)
            }
            Change::Dex { species, set } => self.change_dex(*species, set),
            Change::DexAll { caught } => {
                for s in self.data.lists().species {
                    let set = DexSet {
                        seen: Some(true),
                        caught: (*caught && !self.dex_bit(0, s.id)).then_some(true),
                        ..DexSet::default()
                    };
                    self.change_dex(s.id, &set)?;
                }
                Ok(())
            }
            Change::DexNone => {
                for s in self.data.lists().species {
                    self.change_dex(s.id, &DexSet { seen: Some(false), ..DexSet::default() })?;
                }
                Ok(())
            }
            Change::National { on } => {
                let o = self.lay().dex + 4;
                let v = get32(self.m(), o) & !1 | u32::from(*on);
                put32(&mut self.image.main, o, v);
                Ok(())
            }
        }
    }

    // -- Writing -------------------------------------------------------

    /// The Pokedex entries of the Pokemon that are new in the save: the game
    /// registers one when the player gets it.
    fn register(&mut self) {
        let key = |m: &Mon| (m.species(), m.form(), m.gender(), m.shiny());
        let old = Session {
            saves: PathBuf::new(),
            path: PathBuf::new(),
            stem: String::new(),
            data: self.data.clone(),
            image: Image { lay: self.image.lay, raw: Vec::new(), before: Vec::new(), main: self.image.before.clone(), count: 0 },
            ext: Vec::new(),
            dex_files: self.dex_before.clone(),
            bag_files: BTreeMap::new(),
            dex_before: BTreeMap::new(),
            bag_before: BTreeMap::new(),
            dex_touched: HashSet::new(),
            backed_up: false,
            random: 0,
            ahead: self.ahead,
            today: self.today,
        };
        let mons = |s: &Session| {
            Self::places()
                .filter_map(|p| s.mon(p).ok()?)
                .filter(|m| !m.bad && !m.egg())
                .collect::<Vec<_>>()
        };
        let had: BTreeSet<_> = mons(&old).iter().map(key).collect();
        for m in mons(self) {
            let s = m.species();
            if !had.contains(&key(&m)) && self.data.is_species(s) && !self.dex_touched.contains(&s) {
                self.dex_catch(&m);
            }
        }
    }

    /// The mods' files after the edit: path, new bytes.
    fn ext_out(&self, old_check: u32, new_check: u32) -> Vec<(PathBuf, Vec<u8>)> {
        let bag = |rows: &Vec<(u16, u16)>| {
            let mut p = vec![0; 8 + ADDED_TMS * 4];
            put32(&mut p, 0, BAG_MAGIC);
            put32(&mut p, 4, rows.len() as u32);
            for (i, r) in rows.iter().take(ADDED_TMS).enumerate() {
                put16(&mut p, 8 + i * 4, r.0);
                put16(&mut p, 10 + i * 4, r.1);
            }
            p
        };
        let mut payloads: BTreeMap<PathBuf, Vec<u8>> = BTreeMap::new();
        let path = |name: &str| self.saves.join("mods").join(name).join(format!("{}.bin", self.stem));
        for (name, f) in &self.dex_files {
            let before = self.dex_before.get(name);
            if before != Some(f) && !(before.is_none() && f.holds_nothing()) {
                payloads.insert(path(name), f.write());
            }
        }
        for (name, rows) in &self.bag_files {
            let before = self.bag_before.get(name);
            if before != Some(rows) && !(before.is_none() && rows.is_empty()) {
                payloads.insert(path(name), bag(rows));
            }
        }
        let mut out = Vec::new();
        for f in &self.ext {
            let raw = &f.raw;
            let payload = payloads.remove(&f.path);
            if raw.len() < EXT_HEAD || get32(raw, 0) != EXT_MAGIC {
                continue;
            }
            let mut new = raw.clone();
            if let Some(p) = &payload {
                new.truncate(EXT_HEAD);
                put32(&mut new, 8, p.len() as u32);
                put32(&mut new, 12, crc32(p));
                new.extend_from_slice(p);
            }
            // a file written with this save stays in step with it
            if payload.is_some() || get32(raw, 20) == old_check {
                put32(&mut new, 20, new_check);
            }
            if new != *raw {
                out.push((f.path.clone(), new));
            }
        }
        for (path, p) in payloads {
            let mut new = vec![0; EXT_HEAD];
            put32(&mut new, 0, EXT_MAGIC);
            put32(&mut new, 8, p.len() as u32);
            put32(&mut new, 12, crc32(&p));
            put32(&mut new, 20, new_check);
            new.extend_from_slice(&p);
            out.push((path, new));
        }
        out
    }

    /// Writes the edits. Returns the backup folder, or None when there was
    /// nothing to write.
    pub fn save(&mut self) -> R<Option<PathBuf>> {
        if !self.dirty() {
            return Ok(None);
        }
        let _lock = lock(&self.saves)?;
        if fs::read(&self.path).ok().as_ref() != Some(&self.image.raw) {
            return Err(CHANGED.into());
        }
        for f in &self.ext {
            if fs::read(&f.path).ok().as_ref() != Some(&f.raw) {
                return Err(CHANGED.into());
            }
        }
        let undo = (self.image.main.clone(), self.dex_files.clone());
        self.register();
        let new = self.image.build();
        let r = self.write_all(&new);
        if r.is_err() {
            (self.image.main, self.dex_files) = undo;
            return r.map(Some);
        }
        self.image = Image::open(new)?;
        self.read_ext();
        self.dex_touched.clear();
        r.map(Some)
    }

    fn write_all(&mut self, new: &[u8]) -> R<PathBuf> {
        // what will be written must read back as this save, here and by the
        // reader the Home page uses
        let check = Image::open(new.to_vec())?;
        if self.lay().blocks.iter().any(|&(o, n)| check.main[o..o + n] != self.image.main[o..o + n]) {
            return Err("Save verification failed. Nothing was written.".into());
        }
        let read = match self.lay().sequel {
            None => nds::save::read(new).ok().flatten(),
            Some(_) => sequel::read(new).filter(|r| r.1 == self.image.game()).map(|r| r.0),
        };
        // that reader leaves out a Bad Egg whose data is broken
        let sure = (0..self.party_count())
            .filter(|&index| self.mon(Place::Party { index }).is_ok_and(|m| m.is_some_and(|m| !m.bad)))
            .count();
        if read.is_none_or(|s| !(sure..=self.party_count()).contains(&s.party.len())) {
            return Err("Save verification failed. Nothing was written.".into());
        }
        let mut files = vec![(self.path.clone(), new.to_vec())];
        files.extend(self.ext_out(crc32(&self.image.raw), crc32(new)));
        let backup = self.back_up().map_err(|e| format!("Could not create a backup, so nothing was changed: {e}"))?;

        // every new file is on the disk and read back before one is replaced
        let mut ready = Vec::new();
        let staged = files.iter().try_for_each(|(path, bytes)| {
            let tmp = path.with_extension("edit.tmp");
            if let Some(d) = path.parent() {
                fs::create_dir_all(d)?;
            }
            ready.push(tmp.clone());
            let mut f = fs::File::create(&tmp)?;
            f.write_all(bytes)?;
            f.sync_all()?;
            drop(f);
            if fs::read(&tmp)? != *bytes {
                return Err(std::io::Error::other("the disk gave back other bytes"));
            }
            Ok(())
        });
        let clean = |tmps: &[PathBuf]| tmps.iter().for_each(|t| drop(fs::remove_file(t)));
        if let Err(e) = staged {
            clean(&ready);
            return Err(format!("Could not write the save, so it remains unchanged: {e}"));
        }
        for (i, (path, _)) in files.iter().enumerate() {
            if let Err(e) = fs::rename(&ready[i], path) {
                clean(&ready[i..]);
                // the ones already replaced go back
                for (path, _) in &files[..i] {
                    let old = if *path == self.path {
                        Some(&self.image.raw)
                    } else {
                        self.ext.iter().find(|f| f.path == *path).map(|f| &f.raw)
                    };
                    // a mod's file that was not there before goes again
                    let undone = match old {
                        Some(old) => fs::write(path, old),
                        None => fs::remove_file(path),
                    };
                    undone.map_err(|e| {
                        format!("Could not restore the save: {e}. The backup is at {}.", backup.display())
                    })?;
                }
                return Err(format!("Could not write the save, so it remains unchanged: {e}"));
            }
        }
        Ok(backup)
    }

    /// The save and every mod's file of it, as they are now, in a dated
    /// folder: once per opening of the editor.
    fn back_up(&mut self) -> std::io::Result<PathBuf> {
        let root = self.saves.join("backups");
        let mark = root.join(format!("{} {}", stamp(self.local(now())), self.stem));
        if self.backed_up {
            return Ok(root);
        }
        let mut dir = mark.clone();
        let mut n = 2;
        while dir.exists() {
            dir = PathBuf::from(format!("{} {n}", mark.display()));
            n += 1;
        }
        let old = |p: &Path| p.strip_prefix(&self.saves).map(|r| dir.join(r)).unwrap_or(dir.join("save"));
        let mut list: Vec<(&Path, &[u8])> = vec![(&self.path, &self.image.raw)];
        list.extend(self.ext.iter().map(|f| (f.path.as_path(), f.raw.as_slice())));
        for (path, bytes) in list {
            let to = old(path);
            fs::create_dir_all(to.parent().unwrap_or(&dir))?;
            let mut f = fs::File::create(&to)?;
            f.write_all(bytes)?;
            f.sync_all()?;
            drop(f);
            if fs::read(&to)? != bytes {
                return Err(std::io::Error::other("the copy is not the same"));
            }
        }
        self.backed_up = true;
        Ok(dir)
    }
}

/// eidos's lock on a saves folder (sdk/plat_save.c, bw_plat_lock_folder):
/// its tidy step and save moves wait while the editor writes.
#[cfg(windows)]
fn lock(saves: &Path) -> R<fs::File> {
    use std::os::windows::fs::OpenOptionsExt;
    const DELETE_ON_CLOSE: u32 = 0x0400_0000;
    fs::OpenOptions::new()
        .read(true)
        .write(true)
        .create(true)
        .truncate(false)
        .share_mode(0)
        .custom_flags(DELETE_ON_CLOSE)
        .open(saves.join("tidy.lock"))
        .map_err(|_| "eidos is working on these saves. Try again in a moment.".into())
}

#[cfg(not(windows))]
fn lock(_saves: &Path) -> R<()> {
    Ok(())
}

#[cfg(test)]
#[path = "save_edit_tests.rs"]
mod tests;
