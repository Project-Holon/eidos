//! Black 2 and White 2 for the pages: what a save holds and the pictures and
//! names the game's own cartridge has, where they differ from Black's and
//! White's (morphe's `nds` crate reads those).
//!
//! The save image has the same build as Black's: two copies, each of blocks
//! with their own CRC, a table of the CRCs and a footer. The copy is longer
//! and the second one starts later; the four blocks a summary needs have the
//! same numbers and grew only at their ends (epigonoi
//! `src/game/arm9/system_data.c`, `player_location.c`, `beacon.c`):
//!
//! ```text
//! copy 0x25FA4 bytes, the second at 0x26000, CRC table at 0x25F00
//! 0x1A party 0x18E00+0x534    0x1B system 0x19400+0xB0
//! 0x1C location 0x19500+0xA8  0x34 misc 0x21100+0xF0
//! ```
//!
//! So `summary` lays the four blocks out as Black's image has them and
//! reads that with the same reader.

use nds::image::{render_cell, render_screen, Rgba, Zero};
use nds::lz::decompress_if_compressed;
use nds::msg::{plain, tokens, Bank, Token};
use nds::narc::Narc;
use nds::ncer::Ncer;
use nds::ncgr::Ncgr;
use nds::nclr::Palette;
use nds::nscr::Nscr;
use nds::rom::Rom;
use nds::save::{crc16_ccitt, Save, IMAGE_SIZE};

use crate::game::Game;

/// The front pictures of Kyurem's two forms, as places in the battle sprite
/// archive: forms come after the species, from 685 on, and Kyurem's first is
/// 58 (POKEGRA_CalcArcIndex and the species' own record).
pub const WHITE_KYUREM: u16 = 685 + 58;
pub const BLACK_KYUREM: u16 = WHITE_KYUREM + 1;
/// The players' front pictures in the trainer archive.
pub const NATE: usize = 0;
pub const ROSA: usize = 1;

/// Where one of the two layouts keeps things.
struct Lay {
    copy: usize,
    second: usize,
    table: usize,
}

const THIS: Lay = Lay { copy: 0x25FA4, second: 0x26000, table: 0x25F00 };
const BLACK: Lay = Lay { copy: 0x23F9C, second: 0x24000, table: 0x23F00 };

/// A block: its number, its place and size here, and in Black's image.
const BLOCKS: [(usize, usize, usize, usize, usize); 4] = [
    (0x1A, 0x18E00, 0x534, 0x18E00, 0x534),
    (0x1B, 0x19400, 0xB0, 0x19400, 0x68),
    (0x1C, 0x19500, 0xA8, 0x19500, 0x9C),
    (0x34, 0x21100, 0xF0, 0x21200, 0xEC),
];

fn u16_at(b: &[u8], at: usize) -> u16 {
    u16::from_le_bytes([b[at], b[at + 1]])
}

fn u32_at(b: &[u8], at: usize) -> u32 {
    u32::from_le_bytes([b[at], b[at + 1], b[at + 2], b[at + 3]])
}

/// The save's two copies whose footer holds, the newer first.
fn copies(image: &[u8]) -> Vec<&[u8]> {
    if image.len() < THIS.second + THIS.copy {
        return Vec::new();
    }
    let footer = THIS.copy - 0x10;
    let mut list: Vec<&[u8]> = [0, THIS.second]
        .iter()
        .map(|&at| &image[at..at + THIS.copy])
        .filter(|c| {
            u32_at(c, footer + 4) as usize == THIS.copy
                && u16_at(c, footer + 0xE) == crc16_ccitt(&c[THIS.table..footer])
        })
        .collect();
    list.sort_by_key(|c| std::cmp::Reverse(u32_at(c, footer)));
    list
}

/// The save as Black's reader understands it, and which game it is of.
/// None when the game would not load it.
pub fn read(image: &[u8]) -> Option<(Save, Game)> {
    let copies = copies(image);
    let mut out = vec![0u8; IMAGE_SIZE];
    let mut code = 0;
    for (id, at, size, to, old) in BLOCKS {
        let block = copies.iter().map(|c| (c, &c[at..at + size])).find(|(c, b)| {
            let want = u16_at(c, THIS.table + id * 2);
            u16_at(c, at + size + 2) == want && crc16_ccitt(b) == want
        })?;
        let part = &block.1[..old];
        if id == 0x1B {
            code = part[4 + 0x1B];
        }
        let crc = crc16_ccitt(part).to_le_bytes();
        out[to..to + old].copy_from_slice(part);
        out[to + old + 2..to + old + 4].copy_from_slice(&crc);
        out[BLACK.table + id * 2..BLACK.table + id * 2 + 2].copy_from_slice(&crc);
    }
    let footer = BLACK.copy - 0x10;
    out[footer] = 1;
    out[footer + 4..footer + 8].copy_from_slice(&(BLACK.copy as u32).to_le_bytes());
    let crc = crc16_ccitt(&out[BLACK.table..footer]).to_le_bytes();
    out[footer + 0xE..footer + 0x10].copy_from_slice(&crc);
    debug_assert!(BLACK.second + BLACK.copy <= IMAGE_SIZE);
    let game = match code {
        22 => Game::White2,
        23 => Game::Black2,
        _ => return None,
    };
    nds::save::read(&out).ok()?.map(|s| (s, game))
}

fn archive(rom: &Rom, path: &str) -> Result<Narc, String> {
    Narc::parse(rom.file(path).map_err(|e| e.to_string())?).map_err(|e| e.to_string())
}

fn member(a: &Narc, i: usize) -> Result<Vec<u8>, String> {
    a.raw(i).map(|raw| decompress_if_compressed(raw).into_owned()).map_err(|e| e.to_string())
}

/// The place name of every zone: Black's zone headers (a/0/1/2), the names
/// in message bank 109.
pub fn place_names(rom: &Rom) -> Result<Vec<String>, String> {
    let headers = member(&archive(rom, "a/0/1/2")?, 0)?;
    let bank = Bank::parse(&member(&archive(rom, "a/0/0/2")?, 109)?).map_err(|e| e.to_string())?;
    let names: Vec<String> = bank
        .messages()
        .iter()
        .map(|m| {
            let units: Vec<u16> = tokens(&m.units)
                .into_iter()
                .filter_map(|t| match t {
                    Token::Char(c) => Some(c),
                    _ => None,
                })
                .collect();
            plain(&units, None).trim().to_string()
        })
        .collect();
    Ok(headers
        .chunks_exact(48)
        .map(|r| names.get((u16_at(r, 0x1A) & 0x3FF) as usize).cloned().unwrap_or_default())
        .collect())
}

/// The blocks an 80x80 picture is stored in: place and size in tiles.
const PICTURE_BLOCKS: [(usize, usize, usize, usize); 6] =
    [(0, 0, 8, 8), (8, 0, 2, 4), (8, 4, 2, 4), (0, 8, 4, 2), (4, 8, 4, 2), (8, 8, 2, 2)];

/// A trainer's front picture (80x80): Black's archive of them, one place
/// earlier in the list of archives. Its cells are those of the moving
/// picture, so the still one is put together here.
pub fn trainer_front(rom: &Rom, graphic: usize) -> Result<Rgba, String> {
    let a = archive(rom, "a/0/7/1")?;
    let tiles = Ncgr::parse(&member(&a, graphic * 8)?).map_err(|e| e.to_string())?;
    let palette = Palette::parse(&member(&a, graphic * 8 + 7)?).map_err(|e| e.to_string())?;
    if tiles.data.len() < 100 * 32 || palette.colors.len() < 16 {
        return Err("the trainer picture is not laid out as Black 2's".into());
    }
    let mut image = Rgba::new(80, 80);
    let mut tile = tiles.data.chunks_exact(32);
    for (bx, by, w, h) in PICTURE_BLOCKS {
        for (ty, tx) in (0..h).flat_map(|y| (0..w).map(move |x| (y, x))) {
            for (i, two) in tile.next().ok_or("the trainer picture is cut short")?.iter().enumerate() {
                for (k, colour) in [(0, two & 15), (1, two >> 4)].into_iter().filter(|c| c.1 != 0) {
                    let c = palette.colors[colour as usize];
                    let part = |shift: u16| ((c >> shift & 31) * 255 / 31) as u8;
                    let at = (((by + ty) * 8 + i / 4) * 80 + (bx + tx) * 8 + i % 4 * 2 + k) * 4;
                    image.pixels[at..at + 4].copy_from_slice(&[part(0), part(5), part(10), 255]);
                }
            }
        }
    }
    Ok(image)
}

const BADGE: (usize, usize) = (32, 64);
/// The first row of the band the case's eight slots stand in.
const SLOT_TOP: usize = 96;

/// The badges and their empty slots, as the trainer card's badge case draws
/// them (epigonoi `src/game/ov186/viewer_text.c`): a/0/3/9, the badges in
/// characters 31, palette 4 and cells 52, the case in characters 28, palette
/// 1 and screen 38.
pub fn badge_art(rom: &Rom) -> Result<nds::badges::BadgeArt, String> {
    let a = archive(rom, "a/0/3/9")?;
    let e = |e: String| e;
    let tiles = Ncgr::parse(&member(&a, 31)?).map_err(|x| e(x.to_string()))?;
    let palette = Palette::parse(&member(&a, 4)?).map_err(|x| e(x.to_string()))?;
    let bank = Ncer::parse(&member(&a, 52)?).map_err(|x| e(x.to_string()))?;
    let badges: Vec<Rgba> =
        bank.cells.iter().take(8).map(|c| render_cell(&bank, c, &tiles, &palette, 0).image).collect();
    if badges.len() != 8 || badges.iter().any(|b| (b.width, b.height) != BADGE) {
        return Err("the badge case is not laid out as Black 2's".into());
    }
    let tiles = Ncgr::parse(&member(&a, 28)?).map_err(|x| e(x.to_string()))?;
    let palette = Palette::parse(&member(&a, 1)?).map_err(|x| e(x.to_string()))?;
    let screen = Nscr::parse(&member(&a, 38)?).map_err(|x| e(x.to_string()))?;
    let strip = render_screen(&screen, &tiles, &palette, Zero::Transparent);
    if strip.width < 8 * BADGE.0 || strip.height < SLOT_TOP + BADGE.1 {
        return Err("the badge case strip is smaller than Black 2's".into());
    }
    let outlines = (0..8).map(|i| slot(&strip, i)).collect();
    Ok(nds::badges::BadgeArt { badges, outlines })
}

/// The silhouette of slot `i`: the darkest colour of its part of the strip,
/// the case's lines at its sides left out.
fn slot(strip: &Rgba, i: usize) -> Rgba {
    let (w, h) = BADGE;
    let at = |x: usize, y: usize| strip.get(i * w + x, SLOT_TOP + y);
    let sum = |p: [u8; 4]| p[0] as u32 + p[1] as u32 + p[2] as u32;
    let dark = (0..h - 4)
        .flat_map(|y| (4..w - 4).map(move |x| (x, y)))
        .map(|(x, y)| at(x, y))
        .filter(|p| p[3] != 0)
        .map(sum)
        .min()
        .unwrap_or(0);
    let mut out = Rgba::new(w, h);
    for y in 0..h {
        for x in 1..w - 1 {
            let p = at(x, y);
            if p[3] != 0 && sum(p) <= dark {
                let d = (y * w + x) * 4;
                out.pixels[d..d + 4].copy_from_slice(&p);
            }
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    /// An image with one copy: the blocks as `fill` writes them.
    pub fn image(code: u8, fill: impl Fn(usize, &mut [u8])) -> Vec<u8> {
        let mut out = vec![0u8; IMAGE_SIZE];
        for (id, at, size, _, _) in BLOCKS {
            let mut b = vec![0u8; size];
            if id == 0x1B {
                b[4..6].copy_from_slice(&0x41u16.to_le_bytes());
                b[6..8].copy_from_slice(&0xFFFFu16.to_le_bytes());
                b[4 + 0x1A] = 2;
                b[4 + 0x1B] = code;
            }
            fill(id, &mut b);
            let crc = crc16_ccitt(&b).to_le_bytes();
            out[at..at + size].copy_from_slice(&b);
            out[at + size + 2..at + size + 4].copy_from_slice(&crc);
            out[THIS.table + id * 2..THIS.table + id * 2 + 2].copy_from_slice(&crc);
        }
        let footer = THIS.copy - 0x10;
        out[footer] = 3;
        out[footer + 4..footer + 8].copy_from_slice(&(THIS.copy as u32).to_le_bytes());
        let crc = crc16_ccitt(&out[THIS.table..footer]).to_le_bytes();
        out[footer + 0xE..footer + 0x10].copy_from_slice(&crc);
        out
    }

    #[test]
    fn a_save_is_read() {
        let img = image(23, |id, b| match id {
            0x34 => b[4] = 0b111,
            0x1C => b[0x80..0x82].copy_from_slice(&427u16.to_le_bytes()),
            0x1B => {
                b[0x24] = 5;
                b[0x26] = 30;
            }
            _ => {}
        });
        assert!(!copies(&img).is_empty());
        let (s, g) = read(&img).unwrap();
        assert_eq!((g, s.trainer.as_str(), s.badges, s.zone, s.seconds), (Game::Black2, "A", 7, 427, 5 * 3600 + 1800));
        assert_eq!(read(&image(22, |_, _| {})).unwrap().1, Game::White2);
        // a new game left before its first save
        assert!(read(&image(23, |id, b| if id == 0x1B { b[0x2C] = 1 })).is_none());
        // Black's reader takes neither, and this one takes no Black save
        assert_eq!(nds::save::read(&img).unwrap(), None);
        assert!(copies(&vec![0xFF; IMAGE_SIZE]).is_empty());
        assert!(copies(b"x").is_empty());
        let mut bad = img;
        bad[0x19410] ^= 1;
        assert!(read(&bad).is_none());
    }

    /// With EIDOS_SEQUEL_SAVE and EIDOS_SEQUEL_ROM, and EIDOS_MOCK_OUT for
    /// the pictures.
    #[test]
    fn real_files() {
        if let Some(p) = std::env::var_os("EIDOS_SEQUEL_SAVE") {
            let (s, g) = read(&std::fs::read(p).unwrap()).unwrap();
            println!("{g:?} {s:?}");
        }
        let (Some(rom), Some(out)) = (std::env::var_os("EIDOS_SEQUEL_ROM"), std::env::var_os("EIDOS_MOCK_OUT")) else {
            return;
        };
        let rom = Rom::open(std::path::Path::new(&rom)).unwrap();
        let out = std::path::PathBuf::from(out);
        let names = place_names(&rom).unwrap();
        assert_eq!((names[427].as_str(), names[446].as_str()), ("Aspertia City", "Route 20"));
        let write = |n: String, i: &Rgba| std::fs::write(out.join(n), nds::image::encode_png(i)).unwrap();
        write("nate.png".into(), &trainer_front(&rom, NATE).unwrap());
        write("rosa.png".into(), &trainer_front(&rom, ROSA).unwrap());
        write("black.png".into(), &nds::sprite::battle_front(&rom, BLACK_KYUREM).unwrap());
        write("white.png".into(), &nds::sprite::battle_front(&rom, WHITE_KYUREM).unwrap());
        let b = badge_art(&rom).unwrap();
        for i in 0..8 {
            write(format!("badge_{i}.png"), &b.badges[i]);
            write(format!("slot_{i}.png"), &b.outlines[i]);
        }
    }
}
