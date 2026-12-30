//! The save editor on Black 2 and White 2 saves. The records are made up, as
//! in save_edit_tests.rs.

use super::*;

const L: &Layout = &BLACK2;
const SPLICERS: u16 = DNA_SPLICERS[0];
const SPLICERS_FUSED: u16 = DNA_SPLICERS[1];

/// A game with Kyurem, the two it fuses with, and its moves.
fn game(dir: &Path, code: &[u8; 4]) -> Arc<GameData> {
    let root = dir.join("mod2");
    let put = |rel: &str, bytes: &[u8]| {
        let p = root.join(rel);
        fs::create_dir_all(p.parent().unwrap()).unwrap();
        fs::write(p, bytes).unwrap();
    };
    put("a/0/1/6/1.bin", &stats(50, 0x7F, 0, [1, 2, 3], (0, 1)));
    for (id, base) in [(RESHIRAM, 100), (ZEKROM, 101)] {
        put(&format!("a/0/1/6/{id}.bin"), &stats(base, 0xFF, 0, [4, 0, 0], (0, 1)));
    }
    put("a/0/1/6/646.bin", &stats(90, 0xFF, 0, [1, 0, 0], (700, 3)));
    put("a/0/1/6/647.bin", &stats(90, 0xFF, 0, [1, 0, 0], (700, 2)));
    put("a/0/1/6/700.bin", &stats(120, 0xFF, 0, [2, 0, 0], (0, 1)));
    put("a/0/1/6/701.bin", &stats(130, 0xFF, 0, [3, 0, 0], (0, 1)));
    let t: Vec<u8> = (0..=100u32).flat_map(|l| (l * l * l).to_le_bytes()).collect();
    put("a/0/1/7/0.bin", &t);
    for (id, pp) in [(1u16, 35u8), (184, 10), (548, 10), (549, 10), (553, 5), (554, 5), (558, 5), (559, 5)] {
        put(&format!("a/0/2/1/{id}.bin"), &[0, 0, 0, 0, 0, pp]);
    }
    let item = |pocket: u16| [&[0u8; 8][..], &(pocket << 7).to_le_bytes(), &[0; 4]].concat();
    for (id, pocket) in [(1u16, 0u16), (SPLICERS, 4), (SPLICERS_FUSED, 4), (638, 4)] {
        put(&format!("a/0/2/4/{id}.bin"), &item(pocket));
    }
    put("a/0/0/2/90.msg", b"1 = Small\n643 = Reshiram\n644 = Zekrom\n646 = Kyurem\n650 = Egg\n");
    put("a/0/0/2/64.msg", b"1 = Ball\n113 = ???\n628 = DNA Splicers\n629 = DNA Splicers\n638 = Reveal Glass\n");
    put("a/0/0/2/403.msg", b"1 = One\n184 = Scary Face\n548 = Secret Sword\n");
    put("a/0/0/2/374.msg", b"1 = A1\n2 = A2\n3 = A3\n4 = A4\n");
    put("a/0/0/2/109.msg", b"0 = --\n4 = Town\n");
    put("a/0/1/2/0.bin", &[&[0u8; 0x1A][..], &[4, 0], &[0; 20]].concat());
    let rom = dir.join("tiny2.nds");
    let mut bytes = nds::rom::tiny_rom();
    bytes[0x0C..0x10].copy_from_slice(code);
    let crc = nds::rom::crc16(&bytes[..0x15E]);
    put16(&mut bytes, 0x15E, crc);
    fs::write(&rom, bytes).unwrap();
    let layer = crate::gamedata::Layer { root, name: "mod2".into() };
    Arc::new(GameData::open(&rom, vec![layer], "en").unwrap())
}

/// A save as the game writes one. Every byte the editor has no name for is
/// marked, to see that it stays.
fn blank(version: u8) -> Vec<u8> {
    let mut c: Vec<u8> = (0..L.size).map(|i| (i % 251) as u8).collect();
    let clear = |c: &mut [u8], o: usize, n: usize| c[o..o + n].fill(0);
    clear(&mut c, BOX_HEADER, 0x3E0);
    c[BOX_HEADER + 0x3DD] = 8;
    for n in 0..BOX_COUNT {
        for i in 0..BOX_ROOM {
            Mon::clear(&mut c[BOXES + n * BOX_STEP + i * BOX_MON..][..BOX_MON]);
        }
    }
    clear(&mut c, BAG, 0x9EC);
    clear(&mut c, PARTY, 0x534);
    put32(&mut c, PARTY, 6);
    for i in 0..PARTY_ROOM {
        Mon::clear(&mut c[PARTY + 8 + i * PARTY_MON..][..PARTY_MON]);
        Mon::clear(&mut c[L.battle_box + i * BOX_MON..][..BOX_MON]);
    }
    put32(&mut c, L.battle_lock(), 0);
    clear(&mut c, L.daycare, 0x1CC);
    let own = L.sequel.as_ref().unwrap();
    Mon::clear(&mut c[own.fused..][..PARTY_MON]);
    c[own.shortcuts..own.shortcuts + 34].fill(0xFF);
    clear(&mut c, SYSTEM, 0x30);
    for (i, u) in "Tess".encode_utf16().chain([0xFFFF]).enumerate() {
        put16(&mut c, TRAINER + i * 2, u);
    }
    put32(&mut c, TRAINER + 0x10, 0x1234_5678);
    c[TRAINER + 0x1A] = 2;
    c[TRAINER + 0x1B] = version;
    clear(&mut c, L.money, 8);
    clear(&mut c, L.dex, 0x4DC);
    put32(&mut c, L.dex, 0xBEEF_CAFE);
    // the National Dex off, the Habitat List on
    put32(&mut c, L.dex + 4, 0b110);
    for (i, &(o, n)) in L.blocks.iter().enumerate() {
        let crc = crc16_ccitt(&c[o..o + n]);
        put16(&mut c, o + n + 2, crc);
        put16(&mut c, L.table + i * 2, crc);
    }
    put32(&mut c, L.footer(), 7);
    put32(&mut c, L.footer() + 4, L.size as u32);
    put32(&mut c, L.footer() + 8, MAGIC);
    let crc = crc16_ccitt(&c[L.table..L.footer()]);
    put16(&mut c, L.footer() + 14, crc);
    // the bytes outside the blocks are each copy's own
    let mut raw: Vec<u8> = (0..IMAGE_SIZE).map(|i| (i % 241) as u8).collect();
    for at in [0, L.copy] {
        for &(o, n) in L.blocks {
            raw[at + o..at + o + n + 4].copy_from_slice(&c[o..o + n + 4]);
        }
        raw[at + L.table..at + L.size].copy_from_slice(&c[L.table..]);
    }
    raw
}

fn setup() -> Setup {
    let dir = tempfile::tempdir().unwrap();
    let saves = dir.path().join("saves");
    let path = saves.join("slots/save2.sav");
    fs::create_dir_all(path.parent().unwrap()).unwrap();
    fs::write(&path, blank(23)).unwrap();
    Setup { game: game(dir.path(), b"IREO"), saves, path, _dir: dir }
}

const B1: Place = Place::Box { number: 0, index: 1 };

/// The bytes that are not the same, by the block they are in.
fn changed(old: &[u8], new: &[u8]) -> Vec<usize> {
    assert_eq!(old.len(), new.len());
    for at in [0, L.copy] {
        let mut end = 0;
        for &(o, n) in L.blocks {
            assert_eq!(old[at + end..at + o], new[at + end..at + o]);
            end = o + n + 4;
        }
        assert_eq!(old[at + end..at + L.table], new[at + end..at + L.table]);
    }
    assert_eq!(old[L.size..L.copy], new[L.size..L.copy]);
    assert_eq!(old[L.copy + L.size..], new[L.copy + L.size..]);
    let list = |at: usize| -> Vec<usize> {
        L.blocks.iter().filter(|&&(o, n)| old[at + o..at + o + n + 4] != new[at + o..at + o + n + 4]).map(|b| b.0).collect()
    };
    assert_eq!(list(0), list(L.copy));
    list(0)
}

#[test]
fn only_the_edited_blocks_change() {
    let t = setup();
    let old = fs::read(&t.path).unwrap();
    assert_eq!(Image::open(old.clone()).unwrap().build(), old);
    let mut s = t.open();
    assert_eq!(s.save().unwrap(), None);
    assert_eq!(s.view().game, "black2");
    s.change(&Change::Trainer {
        set: TrainerSet { money: Some(1234), badges: Some(0b1010_0101), ..Default::default() },
    })
    .unwrap();
    let backup = s.save().unwrap().unwrap();
    let new = fs::read(&t.path).unwrap();
    assert_eq!(changed(&old, &new), [L.money]);
    assert_eq!((get32(&new, L.money), new[L.money + 4], get32(&new, L.footer())), (1234, 0b1010_0101, 8));
    assert_eq!(fs::read(backup.join("slots/save2.sav")).unwrap(), old);
    // the reader of the Home page agrees
    let (read, made) = sequel::read(&new).unwrap();
    assert_eq!((read.badges, made), (0b1010_0101, Game::Black2));

    let mut s = t.open();
    let v = s.view().trainer;
    assert_eq!((v.money, v.badges), (1234, 0b1010_0101));
    s.change(&Change::National { on: true }).unwrap();
    assert_eq!(get32(s.m(), L.dex + 4), 0b111);
    add(&mut s, B0, 1, 5);
    s.save().unwrap();
    let last = fs::read(&t.path).unwrap();
    assert_eq!(changed(&new, &last), [BOXES, L.dex]);
    // caught, seen and its language, in Black 2's places
    let bits = |o: usize| last[L.dex + o] & 1;
    assert_eq!((bits(8), bits(8 + 0x54) | bits(8 + 2 * 0x54), last[L.dex + 0x328] & 0x7F), (1, 1, 0b10));
}

/// A profile opens the saves its game loads, no other.
#[test]
fn another_games_save_is_refused() {
    let t = setup();
    let white2 = game(t.path.parent().unwrap(), b"IRDO");
    let why = |raw: Vec<u8>, g: &Arc<GameData>| {
        fs::write(&t.path, raw).unwrap();
        Session::open(&t.saves, &t.path, g.clone()).err()
    };
    let has = |e: Option<String>, a: &str, b: &str| {
        let e = e.unwrap();
        assert!(e.contains(&format!("{a}.")) && e.ends_with(&format!("{b}.")), "{e}");
    };
    assert_eq!(why(blank(23), &t.game), None);
    assert_eq!(why(blank(22), &white2), None);
    has(why(blank(22), &t.game), "White 2", "Black 2");
    has(why(blank(23), &white2), "Black 2", "White 2");
    has(why(super::blank(), &t.game), "Black", "Black 2");
    let black = super::setup();
    has(why(blank(23), &black.game), "Black 2", "Black");
}

#[test]
fn kyurem_changes_as_with_the_dna_splicers() {
    let t = setup();
    let mut s = t.open();
    let own = L.sequel.as_ref().unwrap();
    add(&mut s, P0, KYUREM, 70);
    add(&mut s, B1, RESHIRAM, 50);
    set(&mut s, B1, |m| m.nickname = Some("Rex".into())).unwrap();
    for (i, id) in [184, 1, 549].into_iter().enumerate() {
        set(&mut s, P0, |m| m.mv = Some(MoveSet { slot: i, id: Some(id), ..Default::default() })).unwrap();
    }
    s.change(&Change::Item { item: SPLICERS, count: 1 }).unwrap();
    // in the Free Space, and on the Y Button
    s.image.main[own.free_space + 628 / 8] |= 1 << (628 % 8);
    s.image.main[own.shortcuts] = 7;
    let key = |s: &Session| s.pocket(KEY_POCKET);
    let moves = |s: &Session| see(s, P0).moves.iter().map(|m| (m.id, m.pp)).collect::<Vec<_>>();
    let before = see(&s, P0);

    let no = set(&mut s, P0, |m| m.form = Some(2)).unwrap_err();
    assert_eq!(no, "Put Zekrom in a Box first.");
    set(&mut s, P0, |m| m.form = Some(1)).unwrap();
    let k = see(&s, P0);
    assert_eq!((k.form, k.ability, k.level), (1, 2, 70));
    assert!(k.stats[1] > before.stats[1]);
    assert_eq!(moves(&s), [(558, 5), (1, 35), (554, 5)]);
    assert!(s.mon(B1).unwrap().is_none());
    assert_eq!(text(&s.mon(Place::Fused).unwrap().unwrap().name(C, NICKNAME_MAX)), "Rex");
    assert_eq!(key(&s), [(SPLICERS_FUSED, 1)]);
    assert_eq!((s.image.main[own.free_space + 629 / 8] >> (629 % 8) & 1, s.image.main[own.shortcuts]), (1, 8));

    // it stays while it holds another, and there is one of them
    let held = "This Kyurem is fused. Change its form first.";
    add(&mut s, P1, KYUREM, 5);
    assert_eq!(s.change(&Change::Remove { at: P0 }).unwrap_err(), held);
    assert_eq!(set(&mut s, P0, |m| m.species = Some(1)).unwrap_err(), held);
    add(&mut s, B0, ZEKROM, 50);
    assert_eq!(set(&mut s, P1, |m| m.form = Some(2)).unwrap_err(), "Another Kyurem is already fused.");
    // the trainer's new name reaches the one inside
    s.change(&Change::Trainer { set: TrainerSet { name: Some("New".into()), follow: true, ..Default::default() } }).unwrap();
    assert_eq!(s.view().trainer.own, 4);
    s.save().unwrap();

    // from White to Black: Reshiram comes back, Zekrom goes
    let mut s = t.open();
    set(&mut s, P0, |m| m.form = Some(2)).unwrap();
    assert_eq!(moves(&s), [(559, 5), (1, 35), (553, 5)]);
    let back = Place::Box { number: 0, index: 1 };
    let r = see(&s, back);
    assert_eq!((r.species, r.nickname.as_str(), r.ot_name.as_str(), r.level), (RESHIRAM, "Rex", "New", 50));
    assert!(s.mon(B0).unwrap().is_none());
    assert_eq!(key(&s), [(SPLICERS_FUSED, 1)]);
    // the same item to the player: taken out and put back as the one that fits
    s.change(&Change::Item { item: SPLICERS_FUSED, count: 0 }).unwrap();
    s.change(&Change::Item { item: SPLICERS, count: 1 }).unwrap();
    assert_eq!(key(&s), [(SPLICERS_FUSED, 1)]);

    set(&mut s, P0, |m| m.form = Some(0)).unwrap();
    let k = see(&s, P0);
    assert_eq!((k.form, k.ability, k.stats), (0, 1, before.stats));
    assert_eq!(moves(&s), [(184, 5), (1, 35), (549, 5)]);
    assert_eq!(see(&s, B0).species, ZEKROM);
    assert_eq!((key(&s), s.image.main[own.shortcuts]), (vec![(SPLICERS, 1)], 7));
    // what the game leaves of the one that came back is not a Pokemon here
    assert!(s.mon(Place::Fused).unwrap().is_none());
    s.change(&Change::Remove { at: P0 }).unwrap();
    s.save().unwrap();
}

#[test]
fn keldeo_needs_its_move_for_its_form() {
    let t = setup();
    let mut s = t.open();
    add(&mut s, B0, KELDEO, 50);
    assert_eq!(set(&mut s, B0, |m| m.form = Some(1)).unwrap_err(), "This form needs the move Secret Sword.");
    set(&mut s, B0, |m| m.mv = Some(MoveSet { slot: 0, id: Some(SECRET_SWORD), ..Default::default() })).unwrap();
    set(&mut s, B0, |m| m.form = Some(1)).unwrap();
    assert_eq!(see(&s, B0).form, 1);
}

#[test]
fn the_lists_have_black_2s_items() {
    let t = setup();
    let l = t.game.lists();
    let items: Vec<u16> = l.items.iter().map(|i| i.id).collect();
    assert_eq!(items, [1, SPLICERS, 638]);
    assert_eq!(l.players, ["Nate", "Rosa"]);
    let mut s = t.open();
    let old = s.view();
    assert_eq!((old.boxes.len(), old.bag.iter().map(|p| p.room).collect::<Vec<_>>()), (8, vec![310, 48, 109, 64, 83]));
    // an item in the Free Space stays there
    s.change(&Change::Item { item: 638, count: 1 }).unwrap();
    let own = L.sequel.as_ref().unwrap();
    let flags = own.free_space..own.free_space + 0x54;
    s.image.main[flags.clone()][638 / 8] |= 1 << (638 % 8);
    let kept = s.image.main[flags.clone()].to_vec();
    s.change(&Change::Item { item: 1, count: 5 }).unwrap();
    s.change(&Change::Item { item: 638, count: 1 }).unwrap();
    assert_eq!(s.image.main[flags], kept);
}
