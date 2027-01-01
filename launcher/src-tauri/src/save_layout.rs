//! Where the main save keeps things: Black and White have one layout, Black 2
//! and White 2 another. The build is the same (save_edit.rs): two copies,
//! each of blocks on 0x100 boundaries, a table of their CRCs and a footer.
//!
//! Black 2 from epigonoi (`src/game/arm9`: savedata.c, myitem_savedata.c,
//! musical_shot.c, cgear_save_types.h, battle_box.c, daycare.c, beacon.c,
//! zukan_save.c), its sizes checked against the CRCs of real saves. The
//! party, the Boxes, the Bag's pockets, the trainer and the place are where
//! Black has them.

/// The size of the CRC table's footer: u32 count, u32 size, u32 magic, u16,
/// u16 CRC of the table.
const FOOTER_SIZE: usize = 0x10;

#[derive(Debug)]
pub struct Layout {
    /// Where the second copy starts.
    pub copy: usize,
    /// The bytes of a copy, the footer included.
    pub size: usize,
    /// The CRC table.
    pub table: usize,
    /// Offset and payload size of each block, in order.
    pub blocks: &'static [(usize, usize)],
    pub battle_box: usize,
    pub daycare: usize,
    /// The money, with the badges after it.
    pub money: usize,
    pub dex: usize,
    /// The bytes of a row of the Pokedex's form bits.
    pub dex_form_row: usize,
    /// What only Black 2 and White 2 have.
    pub sequel: Option<Sequel>,
}

#[derive(Debug)]
pub struct Sequel {
    /// The Pokemon fused with Kyurem, a party record.
    pub fused: usize,
    /// The bits of the items kept in the Bag's Free Space.
    pub free_space: usize,
    /// The shortcuts of the Y Button, a byte each.
    pub shortcuts: usize,
}

impl Layout {
    pub fn footer(&self) -> usize {
        self.size - FOOTER_SIZE
    }
    pub fn badges(&self) -> usize {
        self.money + 4
    }
    pub fn battle_lock(&self) -> usize {
        self.battle_box + 0x358
    }
    pub fn egg_ready(&self) -> usize {
        self.daycare + 0x1C8
    }
    /// The four rows of form bits: seen, seen shiny, shown, shown shiny.
    pub fn dex_forms(&self) -> usize {
        self.dex + 0x2FC
    }
    pub fn dex_languages(&self) -> usize {
        self.dex_forms() + 4 * self.dex_form_row
    }
    pub fn dex_spinda(&self) -> usize {
        self.dex_languages() + 0x1B0
    }
}

pub static BLACK: Layout = Layout {
    copy: 0x24000,
    size: 0x23F9C,
    table: 0x23F00,
    blocks: &BLACK_BLOCKS,
    battle_box: 0x20A00,
    daycare: 0x20E00,
    money: 0x21200,
    dex: 0x21600,
    dex_form_row: 9,
    sequel: None,
};

pub static BLACK2: Layout = Layout {
    copy: 0x26000,
    size: 0x25FA4,
    table: 0x25F00,
    blocks: &BLACK2_BLOCKS,
    battle_box: 0x20900,
    daycare: 0x20D00,
    money: 0x21100,
    dex: 0x21400,
    dex_form_row: 11,
    sequel: Some(Sequel { fused: 0x1FA04, free_space: 0x18400 + 0x998, shortcuts: 0x1C000 + 0x5C }),
};

#[rustfmt::skip]
const BLACK_BLOCKS: [(usize, usize); 69] = [
    (0x0, 0x3E0), (0x400, 0xFF0), (0x1400, 0xFF0), (0x2400, 0xFF0), (0x3400, 0xFF0), (0x4400, 0xFF0),
    (0x5400, 0xFF0), (0x6400, 0xFF0), (0x7400, 0xFF0), (0x8400, 0xFF0), (0x9400, 0xFF0), (0xA400, 0xFF0),
    (0xB400, 0xFF0), (0xC400, 0xFF0), (0xD400, 0xFF0), (0xE400, 0xFF0), (0xF400, 0xFF0), (0x10400, 0xFF0),
    (0x11400, 0xFF0), (0x12400, 0xFF0), (0x13400, 0xFF0), (0x14400, 0xFF0), (0x15400, 0xFF0), (0x16400, 0xFF0),
    (0x17400, 0xFF0), (0x18400, 0x9C0), (0x18E00, 0x534), (0x19400, 0x68), (0x19500, 0x9C), (0x19600, 0x1338),
    (0x1AA00, 0x7C4), (0x1B200, 0xD54), (0x1C000, 0x2C), (0x1C100, 0x658), (0x1C800, 0xA94), (0x1D300, 0x1AC),
    (0x1D500, 0x3EC), (0x1D900, 0x5C), (0x1DA00, 0x1E0), (0x1DC00, 0xA8), (0x1DD00, 0x460), (0x1E200, 0x1400),
    (0x1F700, 0x2A4), (0x1FA00, 0x2DC), (0x1FD00, 0x34C), (0x20100, 0x3EC), (0x20500, 0xF8), (0x20600, 0x2FC),
    (0x20900, 0x94), (0x20A00, 0x35C), (0x20E00, 0x1CC), (0x21000, 0x168), (0x21200, 0xEC), (0x21300, 0x1B0),
    (0x21500, 0x1C), (0x21600, 0x4D4), (0x21B00, 0x34), (0x21C00, 0x3C), (0x21D00, 0x1AC), (0x21F00, 0xB90),
    (0x22B00, 0x9C), (0x22C00, 0x850), (0x23500, 0x28), (0x23600, 0x284), (0x23900, 0x10), (0x23A00, 0x5C),
    (0x23B00, 0x16C), (0x23D00, 0x40), (0x23E00, 0xFC),
];

#[rustfmt::skip]
const BLACK2_BLOCKS: [(usize, usize); 73] = [
    (0x0, 0x3E0), (0x400, 0xFF0), (0x1400, 0xFF0), (0x2400, 0xFF0), (0x3400, 0xFF0), (0x4400, 0xFF0),
    (0x5400, 0xFF0), (0x6400, 0xFF0), (0x7400, 0xFF0), (0x8400, 0xFF0), (0x9400, 0xFF0), (0xA400, 0xFF0),
    (0xB400, 0xFF0), (0xC400, 0xFF0), (0xD400, 0xFF0), (0xE400, 0xFF0), (0xF400, 0xFF0), (0x10400, 0xFF0),
    (0x11400, 0xFF0), (0x12400, 0xFF0), (0x13400, 0xFF0), (0x14400, 0xFF0), (0x15400, 0xFF0), (0x16400, 0xFF0),
    (0x17400, 0xFF0), (0x18400, 0x9EC), (0x18E00, 0x534), (0x19400, 0xB0), (0x19500, 0xA8), (0x19600, 0x1338),
    (0x1AA00, 0x7C4), (0x1B200, 0xD54), (0x1C000, 0x94), (0x1C100, 0x658), (0x1C800, 0xA94), (0x1D300, 0x1AC),
    (0x1D500, 0x3EC), (0x1D900, 0x5C), (0x1DA00, 0x1E0), (0x1DC00, 0xA8), (0x1DD00, 0x460), (0x1E200, 0x1400),
    (0x1F700, 0x2A4), (0x1FA00, 0xE0), (0x1FB00, 0x34C), (0x1FF00, 0x4E0), (0x20400, 0xF8), (0x20500, 0x2FC),
    (0x20800, 0x94), (0x20900, 0x35C), (0x20D00, 0x1D4), (0x20F00, 0x1E0), (0x21100, 0xF0), (0x21200, 0x1B4),
    (0x21400, 0x4DC), (0x21900, 0x34), (0x21A00, 0x3C), (0x21B00, 0x1AC), (0x21D00, 0xB90), (0x22900, 0xAC),
    (0x22A00, 0x850), (0x23300, 0x284), (0x23600, 0x10), (0x23700, 0xA8), (0x23800, 0x16C), (0x23A00, 0x80),
    (0x23B00, 0xFC), (0x23C00, 0x16A8), (0x25300, 0x498), (0x25800, 0x60), (0x25900, 0xFC), (0x25A00, 0x3E4),
    (0x25E00, 0xF0),
];

#[cfg(test)]
mod tests {
    use super::*;

    /// Each block starts at the next 0x100 after the one before (SAVEDATA_BuildLayout).
    #[test]
    fn the_blocks_follow_each_other() {
        for l in [&BLACK, &BLACK2] {
            let mut at = 0;
            for &(o, n) in l.blocks {
                assert_eq!((o, n % 4), (at, 0));
                at = (o + n + 4).next_multiple_of(0x100);
            }
            assert_eq!(at, l.table);
            assert_eq!(l.footer(), l.table + (l.blocks.len() * 2).next_multiple_of(4));
            for o in [l.battle_box, l.daycare, l.money, l.dex] {
                assert!(l.blocks.iter().any(|b| b.0 == o));
            }
            assert!(l.blocks.contains(&(l.dex, l.dex_spinda() + 4 - l.dex)));
        }
    }
}
