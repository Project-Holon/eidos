//! The save editor's tests. The game data is made up here (a small mod over
//! a tiny ROM), so nothing of the game is in the repository. The last tests
//! run on real files when these are set: `NDS_ROM` a ROM of the saves' game,
//! `EIDOS_EDIT_SAVES` a folder of save copies (only read; each is copied
//! to the temporary folder first).

use super::*;

// Black's layout, by the names the tests use
const COPY: usize = 0x24000;
const TABLE: usize = 0x23F00;
const FOOTER: usize = 0x23F8C;
const DATA_SIZE: usize = 0x23F9C;
const BATTLE_BOX: usize = 0x20A00;
const MONEY: usize = 0x21200;
const DEX: usize = 0x21600;
const BLOCKS: &[(usize, usize)] = BLACK.blocks;

const SMALL: u16 = 1; // growth 0, half female, two Abilities
const SLOW: u16 = 2; // growth 1, always male, forms at 715
const FORM_SLOT: u16 = 715;
const MOD_MON: u16 = 716;
const MOD_TM: u16 = 627;

fn stats(base: u8, ratio: u8, growth: u8, abilities: [u8; 3], forms: (u16, u8)) -> Vec<u8> {
    let mut r = vec![0u8; 0x3C];
    r[..6].fill(base);
    r[0x12] = ratio;
    r[0x13] = 20;
    r[0x14] = 70;
    r[0x15] = growth;
    r[0x18..0x1B].copy_from_slice(&abilities);
    r[0x1C..0x1E].copy_from_slice(&forms.0.to_le_bytes());
    r[0x20] = forms.1;
    r
}

/// A game with a few records, all from one mod's folder.
fn game(dir: &Path) -> Arc<GameData> {
    let root = dir.join("My mod");
    let put = |rel: &str, bytes: &[u8]| {
        let p = root.join(rel);
        fs::create_dir_all(p.parent().unwrap()).unwrap();
        fs::write(p, bytes).unwrap();
    };
    put("a/0/1/6/1.bin", &stats(50, 0x7F, 0, [1, 2, 3], (0, 1)));
    put("a/0/1/6/2.bin", &stats(80, 0, 1, [4, 0, 0], (FORM_SLOT, 40)));
    put("a/0/1/6/715.bin", &stats(100, 0, 1, [5, 0, 0], (0, 1)));
    put("a/0/1/6/800.bin", &stats(90, 0xFF, 0, [1, 0, 0], (0, 1)));
    for (i, k) in [(0, 1u32), (1, 2)] {
        let t: Vec<u8> = (0..=100u32).flat_map(|l| (l * l * l * k).to_le_bytes()).collect();
        put(&format!("a/0/1/7/{i}.bin"), &t);
    }
    let level_up: Vec<u8> =
        [1u16, 1, 2, 1, 3, 5, 4, 10, 5, 90, 0xFFFF, 0xFFFF].iter().flat_map(|v| v.to_le_bytes()).collect();
    put("a/0/1/8/1.bin", &level_up);
    for id in 1..=6u8 {
        put(&format!("a/0/2/1/{id}.bin"), &[0, 0, 0, 0, 0, 5 * id]);
    }
    let item = |pocket: u16| [&[0u8; 8][..], &(pocket << 7).to_le_bytes(), &[0; 4]].concat();
    for (id, pocket) in [(1u16, 0u16), (2, 1), (149, 3), (150, 3), (0x148, 2), (MOD_TM, 2)] {
        put(&format!("a/0/2/4/{id}.bin"), &item(pocket));
    }
    put("a/0/0/2/70.msg", "1 = Small\n2 = Slow\n650 = Egg\n800 = Added\n".as_bytes());
    put("a/0/0/2/54.msg", b"1 = Ball\n2 = Cure\n113 = ???\n137 = Letter\n149 = Berry A\n150 = Berry B\n328 = TM01\n627 = TM96\n");
    put("a/0/0/2/203.msg", b"1 = One\n2 = Two\n3 = Three\n4 = Four\n5 = Five\n6 = Six\n");
    put("a/0/0/2/182.msg", b"1 = A1\n2 = A2\n3 = A3\n4 = A4\n5 = A5\n44 = Low\n300 = A300\n301 = A301\n302 = A302\n");
    put("eidos/tables/species_abilities.txt", b"800 = 300 0 301   # past a byte\n2.33 = 302 0 0\n");
    put("a/0/0/2/89.msg", b"0 = --\n4 = Town\n");
    put("a/0/0/2/91.msg", b"0 = Someone\n1 = Couple\n");
    put("a/0/1/2/0.bin", &[&[0u8; 0x1A][..], &[4, 0], &[0; 20]].concat());
    put("eidos/tables/balls.txt", b"1 = 1 ball=26\n");
    put("eidos/tables/machine_items.txt", b"TM96 = 627\n");
    put("eidos_mod.txt", b"name = My mod\nlimit.species = 900\nlimit.items = 640\n");
    let rom = dir.join("tiny.nds");
    fs::write(&rom, nds::rom::tiny_rom()).unwrap();
    let layer = crate::gamedata::Layer { root, name: "My_mod".into() };
    Arc::new(GameData::open(&rom, vec![layer], "en").unwrap())
}

/// A save as the game writes one: no Pokemon, one trainer.
fn blank() -> Vec<u8> {
    let mut c = vec![0u8; DATA_SIZE];
    c[BOX_HEADER + 0x3DD] = 8;
    for n in 0..BOX_COUNT {
        for i in 0..BOX_ROOM {
            Mon::clear(&mut c[BOXES + n * BOX_STEP + i * BOX_MON..][..BOX_MON]);
        }
    }
    put32(&mut c, PARTY, 6);
    for i in 0..PARTY_ROOM {
        Mon::clear(&mut c[PARTY + 8 + i * PARTY_MON..][..PARTY_MON]);
        Mon::clear(&mut c[BATTLE_BOX + i * BOX_MON..][..BOX_MON]);
    }
    for (i, u) in "Tess".encode_utf16().chain([0xFFFF]).enumerate() {
        put16(&mut c, TRAINER + i * 2, u);
    }
    put32(&mut c, TRAINER + 0x10, 0x1234_5678);
    c[TRAINER + 0x1A] = 2;
    c[TRAINER + 0x1B] = 21;
    put32(&mut c, DEX, 0xBEEF_CAFE);
    seal(&mut c, 7);
    let mut raw = vec![0xFFu8; IMAGE_SIZE];
    raw[..DATA_SIZE].copy_from_slice(&c);
    raw[COPY..COPY + DATA_SIZE].copy_from_slice(&c);
    raw
}

fn seal(c: &mut [u8], count: u32) {
    for (i, &(o, n)) in BLOCKS.iter().enumerate() {
        let crc = crc16_ccitt(&c[o..o + n]);
        put16(c, o + n + 2, crc);
        put16(c, TABLE + i * 2, crc);
    }
    put32(c, FOOTER, count);
    put32(c, FOOTER + 4, DATA_SIZE as u32);
    put32(c, FOOTER + 8, MAGIC);
    let crc = crc16_ccitt(&c[TABLE..FOOTER]);
    put16(c, FOOTER + 14, crc);
}

struct Setup {
    _dir: tempfile::TempDir,
    saves: PathBuf,
    path: PathBuf,
    game: Arc<GameData>,
}

fn setup() -> Setup {
    let dir = tempfile::tempdir().unwrap();
    let saves = dir.path().join("saves");
    let path = saves.join("slots/save2.sav");
    fs::create_dir_all(path.parent().unwrap()).unwrap();
    fs::write(&path, blank()).unwrap();
    Setup { game: game(dir.path()), saves, path, _dir: dir }
}

impl Setup {
    fn open(&self) -> Session {
        Session::open(&self.saves, &self.path, self.game.clone()).unwrap()
    }
}

const P0: Place = Place::Party { index: 0 };
const P1: Place = Place::Party { index: 1 };
const B0: Place = Place::Box { number: 0, index: 0 };

fn add(s: &mut Session, at: Place, species: u16, level: u8) {
    s.change(&Change::Add { at, species, level }).unwrap();
}

fn set(s: &mut Session, at: Place, f: impl FnOnce(&mut MonSet)) -> R<()> {
    let mut m = MonSet::default();
    f(&mut m);
    s.change(&Change::Mon { at, set: Box::new(m) })
}

fn see(s: &Session, at: Place) -> MonView {
    s.mon_view(at).unwrap().unwrap()
}

#[test]
fn a_save_without_a_change_stays_the_same_bytes() {
    let raw = blank();
    let i = Image::open(raw.clone()).unwrap();
    assert!(!i.changed());
    assert_eq!(i.build(), raw);
    let s = setup();
    let mut e = s.open();
    assert_eq!(e.save().unwrap(), None);
    assert!(!s.saves.join("backups").exists());
}

#[test]
fn damaged_files_are_refused() {
    let bad = |f: &dyn Fn(&mut Vec<u8>)| {
        let mut raw = blank();
        f(&mut raw);
        Image::open(raw).err()
    };
    assert_eq!(bad(&|_| ()), None);
    assert!(bad(&|r| r.truncate(100)).is_some());
    assert_eq!(bad(&|r| r[MONEY] ^= 1).as_deref(), Some(HALF_DAMAGED));
    assert_eq!(bad(&|r| r[COPY + BAG] ^= 1).as_deref(), Some(HALF_DAMAGED));
    assert_eq!(bad(&|r| r[COPY + FOOTER + 8] ^= 1).as_deref(), Some(HALF_DAMAGED));
    let both = bad(&|r| {
        r[MONEY] ^= 1;
        r[COPY + MONEY] ^= 1;
    });
    assert_eq!(both.as_deref(), Some(DAMAGED));
    let fresh = bad(&|r| {
        for at in [0, COPY] {
            r[at + NEVER_SAVED] = 1;
            seal(&mut r[at..at + DATA_SIZE], 7);
        }
    });
    assert!(fresh.unwrap().contains("not been saved yet"));
}

#[test]
fn the_newer_copy_is_used() {
    let money = |counts: [u32; 2]| {
        let mut raw = blank();
        for (i, at) in [0, COPY].into_iter().enumerate() {
            put32(&mut raw, at + MONEY, i as u32 + 1);
            seal(&mut raw[at..at + DATA_SIZE], counts[i]);
        }
        get32(&Image::open(raw).unwrap().main, MONEY)
    };
    assert_eq!(money([5, 5]), 1);
    assert_eq!(money([5, 6]), 2);
    assert_eq!(money([6, 5]), 1);
    assert_eq!(money([u32::MAX, 0]), 2);
    assert_eq!(money([0, u32::MAX]), 1);
}

#[test]
fn block_orders_are_the_24_permutations() {
    assert_eq!(block_order(0), [0, 1, 2, 3]);
    assert_eq!(block_order(1 << 13), [0, 1, 3, 2]);
    assert_eq!(block_order(23 << 13), [3, 2, 1, 0]);
    assert_eq!(block_order(24 << 13), [0, 1, 2, 3]);
    let all: BTreeSet<_> = (0..24).map(|i| block_order(i << 13)).collect();
    assert_eq!(all.len(), 24);
}

#[test]
fn a_pv_can_be_made_for_every_wish() {
    let mut x = 0x1357_9BDFu32;
    for n in 0..4000 {
        x = x.wrapping_mul(0x41C6_4E6D).wrapping_add(0x6073);
        let ot = x.rotate_left(7) ^ 0x55AA_1234;
        let ratio = [0x1F, 0x3F, 0x7F, 0xBF, 0xE1, 0, 0xFE, 0xFF][n % 8];
        let gender = match ratio {
            0 => 0,
            0xFE => 1,
            0xFF => 2,
            _ => (n / 8 % 2) as u8,
        };
        for bit in [0, 16] {
            for (second, want) in [(false, false), (false, true), (true, false), (true, true)] {
                let pv = fit_pv(x, ot, ratio, gender, bit, second, want);
                assert_eq!(gender_of(ratio, pv), gender);
                assert_eq!(pv >> bit & 1 != 0, second);
                assert_eq!(shiny(pv, ot), want);
                assert_eq!(fit_pv(pv, ot, ratio, gender, bit, second, want), pv);
            }
        }
    }
}

#[test]
fn an_edit_is_written_as_the_game_writes_a_save() {
    let t = setup();
    let old = fs::read(&t.path).unwrap();
    let state = |ns: &str, check: u32| {
        let p = b"state";
        let mut f = vec![0; EXT_HEAD];
        put32(&mut f, 0, EXT_MAGIC);
        put32(&mut f, 8, p.len() as u32);
        put32(&mut f, 12, crc32(p));
        put32(&mut f, 20, check);
        f.extend_from_slice(p);
        let path = t.saves.join("mods").join(ns).join("slots-save2.bin");
        fs::create_dir_all(path.parent().unwrap()).unwrap();
        fs::write(&path, &f).unwrap();
        path
    };
    let in_step = state("one", crc32(&old));
    let behind = state("two", 5);

    let mut s = t.open();
    s.change(&Change::Trainer { set: TrainerSet { money: Some(1234), ..Default::default() } }).unwrap();
    assert!(s.view().dirty);
    let backup = s.save().unwrap().unwrap();
    assert!(!s.view().dirty);

    let new = fs::read(&t.path).unwrap();
    assert_eq!(get32(&new, MONEY), 1234);
    // both copies the same, the money block written once more, the rest not
    assert_eq!(new[..DATA_SIZE], new[COPY..COPY + DATA_SIZE]);
    assert_eq!(get32(&new, FOOTER), 8);
    for &(o, n) in BLOCKS {
        let count = u16::from(o == MONEY);
        assert_eq!(get16(&new, o + n), get16(&old, o + n) + count);
        assert_eq!(new[o..o + n] == old[o..o + n], count == 0);
    }
    assert!(Image::open(new.clone()).is_ok());
    assert_eq!(get32(&fs::read(in_step).unwrap(), 20), crc32(&new));
    assert_eq!(get32(&fs::read(behind).unwrap(), 20), 5);
    assert_eq!(fs::read(backup.join("slots/save2.sav")).unwrap(), old);
    assert!(backup.join("mods/one/slots-save2.bin").is_file());
    // nothing left over, and a second save has nothing to do
    assert_eq!(fs::read_dir(t.path.parent().unwrap()).unwrap().count(), 1);
    assert_eq!(s.save().unwrap(), None);
    // one backup for each opening
    s.change(&Change::Trainer { set: TrainerSet { money: Some(1), ..Default::default() } }).unwrap();
    s.save().unwrap();
    assert_eq!(fs::read_dir(t.saves.join("backups")).unwrap().count(), 1);
}

#[test]
fn a_save_changed_by_the_game_is_not_written_over() {
    let t = setup();
    let mut s = t.open();
    s.change(&Change::National { on: true }).unwrap();
    let mut other = t.open();
    other.change(&Change::Trainer { set: TrainerSet { money: Some(9), ..Default::default() } }).unwrap();
    other.save().unwrap();
    let now = fs::read(&t.path).unwrap();
    assert_eq!(s.save(), Err(CHANGED.into()));
    assert_eq!(fs::read(&t.path).unwrap(), now);
}

#[test]
fn a_save_that_fails_half_way_leaves_every_file_as_it_was() {
    let t = setup();
    let mut s = t.open();
    add(&mut s, P0, SLOW, 5);
    set(&mut s, P0, |m| m.form = Some(35)).unwrap();
    s.change(&Change::Item { item: MOD_TM, count: 1 }).unwrap();
    // the last file cannot take its place: a folder has its name
    let blocked = t.saves.join("mods/My_mod.dex/slots-save2.bin");
    fs::create_dir_all(&blocked).unwrap();
    let before = fs::read(&t.path).unwrap();
    assert!(s.save().unwrap_err().starts_with("Could not write the save"));
    assert_eq!(fs::read(&t.path).unwrap(), before);
    let bag = t.saves.join("mods/My_mod.bag");
    assert!(bag.is_dir() && fs::read_dir(&bag).unwrap().next().is_none());
    // and it can be saved again once the folder is gone
    fs::remove_dir(&blocked).unwrap();
    s.save().unwrap();
    assert!(blocked.is_file() && bag.join("slots-save2.bin").is_file());
}

#[test]
fn dates_follow_the_players_clock() {
    let t = setup();
    let mut s = t.open();
    let day = |minutes: i64| civil((now() as i64 + minutes * 60).div_euclid(86400));
    for minutes in [840, -720, 60] {
        s.set_clock(minutes);
        assert_eq!(s.today, day(minutes.into()));
    }
    s.set_clock(840);
    add(&mut s, P0, SLOW, 5);
    assert_eq!(see(&s, P0).met_date, Some(day(840)));
}

#[test]
fn trainer_values_have_the_games_limits() {
    let t = setup();
    let mut s = t.open();
    let mut try_set = |set: TrainerSet| s.change(&Change::Trainer { set });
    assert!(try_set(TrainerSet { money: Some(MONEY_MAX + 1), ..Default::default() }).is_err());
    assert!(try_set(TrainerSet { hours: Some(1000), ..Default::default() }).is_err());
    assert!(try_set(TrainerSet { minutes: Some(60), ..Default::default() }).is_err());
    assert!(try_set(TrainerSet { name: Some("Eightchr".into()), ..Default::default() }).is_err());
    assert!(try_set(TrainerSet { name: Some("  ".into()), ..Default::default() }).is_err());
    assert!(!s.dirty());
}

#[test]
fn a_new_name_and_id_reach_the_trainers_own_pokemon() {
    let t = setup();
    let mut s = t.open();
    add(&mut s, P0, SMALL, 5);
    add(&mut s, B0, SMALL, 5);
    set(&mut s, P0, |m| m.shiny = Some(true)).unwrap();
    set(&mut s, B0, |m| m.ot_name = Some("Other".into())).unwrap();
    assert_eq!(s.view().trainer.own, 1);
    let name = |follow| TrainerSet { name: Some("Ada".into()), id: Some(7), female: Some(true), follow, ..Default::default() };
    s.change(&Change::Trainer { set: name(true) }).unwrap();
    let a = see(&s, P0);
    assert_eq!((a.ot_name.as_str(), a.ot_id, a.ot_female, a.shiny), ("Ada", 7, true, true));
    assert_eq!(see(&s, B0).ot_name, "Other");
    s.change(&Change::Trainer { set: TrainerSet { name: Some("Bob".into()), ..Default::default() } }).unwrap();
    assert_eq!(see(&s, P0).ot_name, "Ada");
}

#[test]
fn a_new_pokemon_is_made_as_the_game_makes_one() {
    let t = setup();
    let mut s = t.open();
    add(&mut s, P0, SMALL, 10);
    let m = see(&s, P0);
    assert_eq!((m.level, m.exp, m.friendship, m.ball, m.met_level), (10, 1000, 70, 4, 10));
    assert_eq!((m.nickname.as_str(), m.nicknamed, m.ot_name.as_str(), m.ot_id), ("Small", false, "Tess", 0x5678));
    assert_eq!(m.moves.iter().map(|m| (m.id, m.pp)).collect::<Vec<_>>(), [(1, 5), (2, 10), (3, 15), (4, 20)]);
    assert_eq!(m.met_place_name, "Town");
    let raw = Mon::read(&s.m()[s.at(P0).unwrap()]);
    let tail = raw.tail.unwrap();
    assert_eq!(tail[4], 10);
    assert_eq!(get16(&tail, 6), m.stats[0]);
    assert_eq!(tail[0x14 + 7], 0xFF);
    assert_eq!(s.m()[PARTY_FLAGS], 1);
    // in the Pokedex once saved
    assert!(!s.dex_seen(SMALL));
    s.save().unwrap();
    assert!(s.dex_bit(0, SMALL) && s.has_language(SMALL, 2) && !s.dex_seen(SLOW));
    assert!(nds::save::read(&fs::read(&t.path).unwrap()).unwrap().unwrap().party[0].level == 10);
}

#[test]
fn linked_values_follow() {
    let t = setup();
    let mut s = t.open();
    add(&mut s, P0, SMALL, 20);
    // Ability, gender and colour share the PV and hold together
    for (g, sh, ab) in [(0, true, 1), (1, true, 0), (1, false, 1), (0, true, 2), (0, false, 0)] {
        set(&mut s, P0, |m| (m.gender, m.shiny, m.ability_slot) = (Some(g), Some(sh), Some(ab))).unwrap();
        let m = see(&s, P0);
        assert_eq!((m.gender, m.shiny, m.ability_slot, m.ability), (g, sh, Some(ab), ab as u16 + 1));
    }
    assert!(set(&mut s, P0, |m| m.gender = Some(2)).is_err());
    // another species: the level stays, its values change
    let hp = see(&s, P0).stats[0];
    set(&mut s, P0, |m| m.species = Some(SLOW)).unwrap();
    let m = see(&s, P0);
    assert_eq!((m.level, m.exp, m.nickname.as_str(), m.gender, m.ability), (20, 16000, "Slow", 0, 4));
    assert!(m.stats[0] > hp);
    let tail = Mon::read(&s.m()[s.at(P0).unwrap()]).tail.unwrap();
    assert_eq!((0..6).map(|i| get16(&tail, 8 + i * 2)).collect::<Vec<_>>(), m.stats);
    // a nickname of its own stays
    set(&mut s, P0, |m| m.nickname = Some("Zed".into())).unwrap();
    set(&mut s, P0, |m| m.species = Some(SMALL)).unwrap();
    assert_eq!(see(&s, P0).nickname, "Zed");
    set(&mut s, P0, |m| m.nickname = Some(String::new())).unwrap();
    let m = see(&s, P0);
    assert_eq!((m.nickname.as_str(), m.nicknamed), ("Small", false));
    // nature: Attack up, Defense down
    set(&mut s, P0, |m| (m.nature, m.ivs, m.evs) = (Some(1), Some([31; 6]), Some([0; 6]))).unwrap();
    let st = see(&s, P0).stats;
    let plain = (50 * 2 + 31) * 20 / 100 + 5;
    assert_eq!((st[1], st[2], st[3]), (plain * 110 / 100, plain * 90 / 100, plain));
    set(&mut s, P0, |m| m.exp = Some(26_999)).unwrap();
    assert_eq!(see(&s, P0).level, 29);
}

#[test]
fn what_the_game_cannot_hold_is_refused() {
    let t = setup();
    let mut s = t.open();
    add(&mut s, P0, SMALL, 5);
    let before = s.m().to_vec();
    assert!(set(&mut s, P0, |m| m.level = Some(101)).is_err());
    assert!(set(&mut s, P0, |m| m.exp = Some(1_000_001)).is_err());
    assert!(set(&mut s, P0, |m| m.ivs = Some([32, 0, 0, 0, 0, 0])).is_err());
    assert!(set(&mut s, P0, |m| m.evs = Some([255, 255, 1, 0, 0, 0])).is_err());
    assert!(set(&mut s, P0, |m| m.species = Some(FORM_SLOT)).is_err());
    assert!(set(&mut s, P0, |m| m.species = Some(700)).is_err());
    assert!(set(&mut s, P0, |m| m.item = Some(3)).is_err());
    assert!(set(&mut s, P0, |m| m.item = Some(137)).is_err());
    assert!(set(&mut s, P0, |m| m.ball = Some(27)).is_err());
    assert!(set(&mut s, P0, |m| m.met_date = Some(Date { year: 2001, month: 2, day: 29 })).is_err());
    assert!(set(&mut s, P0, |m| m.mv = Some(MoveSet { slot: 1, id: Some(1), ..Default::default() })).is_err());
    assert!(set(&mut s, P0, |m| m.mv = Some(MoveSet { slot: 0, pp: Some(99), ..Default::default() })).is_err());
    assert!(set(&mut s, P0, |m| m.nickname = Some("Elevenchars".into())).is_err());
    assert!(s.change(&Change::Remove { at: P0 }).is_err());
    assert!(set(&mut s, P0, |m| m.egg = Some(true)).is_err());
    assert_eq!(s.m(), before);
}

#[test]
fn moves_and_pp() {
    let t = setup();
    let mut s = t.open();
    add(&mut s, P0, SMALL, 5);
    let mv = |s: &mut Session, m: MoveSet| set(s, P0, |x| x.mv = Some(m));
    mv(&mut s, MoveSet { slot: 3, id: Some(6), ups: Some(3), ..Default::default() }).unwrap();
    let last = see(&s, P0).moves.pop().unwrap();
    assert_eq!((last.id, last.pp, last.max_pp, last.ups), (6, 48, 48, 3));
    mv(&mut s, MoveSet { slot: 0, id: Some(0), ..Default::default() }).unwrap();
    assert_eq!(see(&s, P0).moves.iter().map(|m| m.id).collect::<Vec<_>>(), [2, 3, 6]);
}

#[test]
fn forms_past_the_records_room_go_to_the_mods_file() {
    let t = setup();
    let mut s = t.open();
    add(&mut s, P0, SLOW, 5);
    set(&mut s, P0, |m| m.form = Some(35)).unwrap();
    assert_eq!(see(&s, P0).form, 35);
    s.save().unwrap();
    let file = t.saves.join("mods/My_mod.dex/slots-save2.bin");
    let raw = fs::read(&file).unwrap();
    let d = DexFile::read(ExtFile::payload(&raw).unwrap()).unwrap();
    assert_eq!(d.mons.values().next(), Some(&(SLOW, 35, 0)));
    assert_eq!(d.write(), ExtFile::payload(&raw).unwrap());
    let mut s = t.open();
    assert_eq!(see(&s, P0).form, 35);
    // a new PV keeps the form
    set(&mut s, P0, |m| m.shiny = Some(true)).unwrap();
    assert_eq!(see(&s, P0).form, 35);
    set(&mut s, P0, |m| m.form = Some(1)).unwrap();
    assert_eq!((see(&s, P0).form, see(&s, P0).ability), (1, 5));
}

#[test]
fn abilities_past_a_byte() {
    let t = setup();
    let mut s = t.open();
    let at = Place::Party { index: 0 };
    add(&mut s, at, 800, 10);
    let v = see(&s, at);
    assert_eq!((v.ability, v.ability_name.as_str(), v.ability_slot), (300, "A300", Some(0)));
    assert_eq!(v.abilities.iter().map(|a| a.id).collect::<Vec<_>>(), [300, 301]);
    set(&mut s, at, |m| m.ability_slot = Some(2)).unwrap();
    assert_eq!(see(&s, at).ability, 301);
    let m = s.mon(at).unwrap().unwrap();
    assert_eq!((m.data[A + 0xD], m.data[B + 0x1C], m.data[B + 0x1D]), (45, 1, 0));
    // back to one of the game's: nothing of the other stays
    set(&mut s, at, |m| m.species = Some(1)).unwrap();
    let m = s.mon(at).unwrap().unwrap();
    assert_eq!((m.data[A + 0xD], m.data[B + 0x1C]), (3, 0));
    // a form's own line, and a form without one
    let at = Place::Party { index: 1 };
    add(&mut s, at, SLOW, 10);
    set(&mut s, at, |m| m.form = Some(33)).unwrap();
    assert_eq!(see(&s, at).ability, 302);
    set(&mut s, at, |m| m.form = Some(0)).unwrap();
    assert_eq!(see(&s, at).ability, 4);
    assert!(s.data.lists().abilities.iter().any(|a| a.id == 302 && a.name == "A302"));
}

#[test]
fn a_save_that_needs_a_mod() {
    use crate::gamedata::needs;
    let t = setup();
    let mut s = t.open();
    let layers = s.data.layers.clone();
    add(&mut s, Place::Party { index: 0 }, 1, 10);
    s.save().unwrap();
    let plain = fs::read(&t.path).unwrap();
    assert_eq!(needs(plain, &[], &[], Game::Black), None);
    add(&mut s, Place::Box { number: 3, index: 4 }, 800, 10);
    s.save().unwrap();
    let raw = fs::read(&t.path).unwrap();
    assert_eq!(needs(raw.clone(), &layers, &[], Game::Black), None);
    let n = needs(raw.clone(), &[], &[], Game::Black).unwrap();
    assert_eq!((n.count, n.names, n.from.as_str()), (1, vec!["Added".to_string()], ""));
    let off = [("Other".to_string(), t._dir.path().join("none")), ("My mod".to_string(), layers[0].root.clone())];
    assert_eq!(needs(raw.clone(), &[], &off, Game::Black).unwrap().from, "My mod");
    assert_eq!(needs(vec![1; 9], &[], &[], Game::Black), None);
    // a mod with the whole archive: nobody can tell, so it is not said
    let whole = t._dir.path().join("whole");
    fs::create_dir_all(whole.join("a/0/1")).unwrap();
    fs::write(whole.join("a/0/1/6"), b"x").unwrap();
    let whole = crate::gamedata::Layer { root: whole, name: "whole".into() };
    assert_eq!(needs(raw, &[whole], &[], Game::Black), None);
}

#[test]
fn eggs() {
    let t = setup();
    let mut s = t.open();
    add(&mut s, P0, SMALL, 5);
    add(&mut s, P1, SMALL, 1);
    set(&mut s, P1, |m| m.egg = Some(true)).unwrap();
    let e = see(&s, P1);
    assert_eq!((e.egg, e.friendship, e.nickname.as_str(), e.egg_place), (true, 20, "Egg", DAYCARE_PLACE));
    assert!(s.change(&Change::Remove { at: P0 }).is_err());
    set(&mut s, P1, |m| m.egg = Some(false)).unwrap();
    let e = see(&s, P1);
    assert_eq!((e.egg, e.friendship, e.nickname.as_str(), e.nicknamed), (false, 120, "Small", false));
}

#[test]
fn moving_between_the_party_and_the_boxes() {
    let t = setup();
    let mut s = t.open();
    add(&mut s, P0, SMALL, 5);
    add(&mut s, P1, SLOW, 9);
    assert!(s.change(&Change::Move { from: P0, to: B0 }).is_ok());
    let v = s.view();
    assert_eq!(v.party.iter().flatten().map(|p| p.species).collect::<Vec<_>>(), [SLOW]);
    assert_eq!(v.boxes[0].slots[0].as_ref().unwrap().species, SMALL);
    assert!(s.change(&Change::Move { from: P0, to: Place::Box { number: 0, index: 1 } }).is_err());
    // a swap
    s.change(&Change::Move { from: B0, to: P0 }).unwrap();
    assert_eq!((see(&s, P0).species, see(&s, B0).species), (SMALL, SLOW));
    let tail = Mon::read(&s.m()[s.at(P0).unwrap()]).tail.unwrap();
    assert_eq!(tail[4], 5);
    // an empty place is the bytes the game leaves
    s.change(&Change::Remove { at: B0 }).unwrap();
    assert_eq!(s.m()[s.at(B0).unwrap()], blank()[BOXES..BOXES + BOX_MON]);
    // the boxes the game does not show yet are not there
    assert!(s.change(&Change::Add { at: Place::Box { number: 8, index: 0 }, species: 1, level: 1 }).is_err());
    let d = Place::Daycare { index: 1 };
    add(&mut s, d, SMALL, 7);
    assert_eq!(see(&s, d).level, 7);
    s.change(&Change::Remove { at: d }).unwrap();
    assert!(s.mon_view(d).unwrap().is_none());
}

/// A Bad Egg's bytes are what the game repairs it from: they stay the same
/// when Pokemon around it change, whatever is wrong with them.
#[test]
fn a_bad_egg_keeps_its_bytes() {
    let t = setup();
    let mut s = t.open();
    for (i, level) in [(0, 10), (1, 20), (2, 30), (3, 40)] {
        add(&mut s, Place::Party { index: i }, SMALL, level);
    }
    let rec = |s: &Session, i: usize| s.image.main[PARTY + 8 + i * PARTY_MON..][..PARTY_MON].to_vec();
    // one with a wrong checksum, one the game marked
    s.image.main[PARTY + 8 + 2 * PARTY_MON + 6] ^= 0x55;
    s.image.main[PARTY + 8 + 3 * PARTY_MON + 4] |= 4;
    let (wrong, marked) = (rec(&s, 2), rec(&s, 3));
    assert!(see(&s, Place::Party { index: 2 }).bad && see(&s, Place::Party { index: 3 }).bad);
    s.change(&Change::Remove { at: P1 }).unwrap();
    let set = TrainerSet { name: Some("Zed".into()), id: Some(5), follow: true, ..Default::default() };
    s.change(&Change::Trainer { set }).unwrap();
    s.save().unwrap();
    let s = t.open();
    assert_eq!(s.party_count(), 3);
    assert_eq!((rec(&s, 1), rec(&s, 2)), (wrong, marked));
}

#[test]
fn the_bag() {
    let t = setup();
    let mut s = t.open();
    let item = |s: &mut Session, item, count| s.change(&Change::Item { item, count });
    item(&mut s, 150, 3).unwrap();
    item(&mut s, 149, 999).unwrap();
    item(&mut s, 2, 1).unwrap();
    let berries = s.pocket(BERRY_POCKET);
    assert_eq!(berries, [(149, 999), (150, 3)]);
    assert!(item(&mut s, 149, 1000).is_err());
    assert!(item(&mut s, 0x148, 2).is_err());
    assert!(item(&mut s, 400, 1).is_err());
    // the game's machine in the save, a mod's in the mod's file
    item(&mut s, MOD_TM, 1).unwrap();
    item(&mut s, 0x148, 1).unwrap();
    assert_eq!(s.pocket(TM_POCKET), [(0x148, 1), (MOD_TM, 1)]);
    assert_eq!(get16(s.m(), BAG + POCKETS[TM_POCKET].0 + 4), 0);
    s.save().unwrap();
    let mut s = t.open();
    assert_eq!(s.pocket(TM_POCKET), [(0x148, 1), (MOD_TM, 1)]);
    item(&mut s, 149, 0).unwrap();
    item(&mut s, MOD_TM, 0).unwrap();
    s.save().unwrap();
    let s = t.open();
    assert_eq!((s.pocket(BERRY_POCKET), s.pocket(TM_POCKET)), (vec![(150, 3)], vec![(0x148, 1)]));
}

#[test]
fn the_pokedex() {
    let t = setup();
    let mut s = t.open();
    let dex = |s: &mut Session, species, set| s.change(&Change::Dex { species, set });
    dex(&mut s, SMALL, DexSet { caught: Some(true), ..Default::default() }).unwrap();
    assert!(s.dex_seen(SMALL) && s.dex_bit(5, SMALL) && s.has_language(SMALL, 2));
    dex(&mut s, SMALL, DexSet { row: Some((3, true)), ..Default::default() }).unwrap();
    dex(&mut s, SMALL, DexSet { row: Some((0, false)), ..Default::default() }).unwrap();
    // the picture shown is one that was seen
    assert!(!s.dex_bit(5, SMALL) && s.dex_bit(8, SMALL));
    dex(&mut s, SMALL, DexSet { row: Some((3, false)), ..Default::default() }).unwrap();
    assert!(!s.dex_seen(SMALL) && !s.dex_bit(0, SMALL) && !s.has_language(SMALL, 2));
    // forms a mod adds, and a species past the save's room
    dex(&mut s, SLOW, DexSet { form: Some((12, true, true)), ..Default::default() }).unwrap();
    let d = s.dex_detail(SLOW).unwrap();
    assert_eq!((d.forms.len(), d.forms[12].shiny, d.forms[12].seen, d.seen), (40, true, false, [false, false, true, false]));
    assert!(s.dex().species.iter().any(|r| r.id == 800));
    assert!(!s.game_has(MOD_MON));
    dex(&mut s, 800, DexSet { caught: Some(true), ..Default::default() }).unwrap();
    s.save().unwrap();
    let mut s = t.open();
    assert!(s.dex_bit(0, 800) && s.dex_form(false, true, SLOW, 12));
    s.change(&Change::DexNone).unwrap();
    assert!(s.dex().species.iter().all(|r| !r.seen && !r.caught));
    s.change(&Change::DexAll { caught: true }).unwrap();
    assert!(s.dex().species.iter().all(|r| r.seen && r.caught));
}

impl Session {
    fn game_has(&self, species: u16) -> bool {
        self.data.is_species(species)
    }
}

#[path = "save_edit_black2_tests.rs"]
mod black2;

// ----------------------------------------------------------------------
// Real files
// ----------------------------------------------------------------------

fn real() -> Option<(Arc<GameData>, Vec<PathBuf>)> {
    let (rom, dir) = (std::env::var_os("NDS_ROM")?, std::env::var_os("EIDOS_EDIT_SAVES")?);
    let game = GameData::open(Path::new(&rom), Vec::new(), "en").unwrap();
    let mut list: Vec<PathBuf> = fs::read_dir(dir).unwrap().flatten().map(|e| e.path()).collect();
    list.sort();
    Some((Arc::new(game), list.into_iter().filter(|p| p.extension().is_some_and(|e| e == "sav")).collect()))
}

/// Every record written back is the bytes it was read from, and a save
/// opened and saved without a change is not touched.
#[test]
fn real_saves_round_trip() {
    let Some((game, list)) = real() else { return };
    let (mut files, mut mons, mut bad, mut refused) = (0, 0, 0, 0);
    for p in &list {
        let raw = fs::read(p).unwrap();
        let img = match Image::open(raw.clone()) {
            Ok(i) => i,
            Err(e) => {
                eprintln!("{}: {e}", p.display());
                refused += 1;
                continue;
            }
        };
        assert_eq!(img.build(), raw);
        let s = match Session::open(p.parent().unwrap(), p, game.clone()) {
            Ok(s) => s,
            Err(e) => {
                eprintln!("{}: {e}", p.display());
                refused += 1;
                continue;
            }
        };
        files += 1;
        s.view();
        s.dex();
        for at in Session::places() {
            let Ok(Some(m)) = s.mon(at) else { continue };
            s.mon_view(at).unwrap();
            if m.bad {
                bad += 1;
                continue;
            }
            mons += 1;
            let r = s.at(at).unwrap();
            let mut again = s.m()[r.clone()].to_vec();
            m.write(&mut again);
            assert_eq!(again, s.m()[r], "{} {at:?}", p.display());
        }
    }
    eprintln!("{files} saves, {mons} Pokemon, {bad} Bad Eggs, {refused} refused");
}

/// Edits on a copy of every save: what is not edited stays, and both
/// readers accept the result.
#[test]
fn real_saves_edited() {
    let Some((game, list)) = real() else { return };
    let mut done = 0;
    for p in &list {
        let t = tempfile::tempdir().unwrap();
        let path = t.path().join("pokeblack.sav");
        fs::copy(p, &path).unwrap();
        let old = fs::read(&path).unwrap();
        let Ok(mut s) = Session::open(t.path(), &path, game.clone()) else { continue };
        let v = s.view();
        let trainer = TrainerSet { money: Some(v.trainer.money ^ 1), ..Default::default() };
        if s.change(&Change::Trainer { set: trainer }).is_err() {
            continue;
        }
        let spot = (0..BOX_ROOM).map(|index| Place::Box { number: 0, index }).find(|&b| s.mon(b).unwrap().is_none());
        if let Some(at) = spot {
            add(&mut s, at, 25, 50);
            set_ok(&mut s, at);
        }
        let first = s.mon(P0).unwrap().filter(|m| !m.bad && !m.egg() && s.game_has(m.species()));
        if first.is_some() {
            let keep = see(&s, P0);
            set(&mut s, P0, |m| m.friendship = Some(!keep.friendship)).unwrap();
            let after = see(&s, P0);
            assert_eq!((keep.level, keep.ability, keep.stats, keep.shiny), (after.level, after.ability, after.stats, after.shiny));
        }
        s.save().unwrap();
        let new = fs::read(&path).unwrap();
        let img = Image::open(new.clone()).unwrap();
        let l = img.lay;
        assert_eq!(get32(&img.main, l.footer()), get32(&old, l.footer()).max(get32(&old, l.copy + l.footer())) + 1);
        // only these blocks changed; the extra saves did not
        let base = Image::open(old.clone()).unwrap().main;
        for (i, &(o, n)) in l.blocks.iter().enumerate() {
            if ![BOXES, PARTY, l.money, l.dex].contains(&o) {
                assert_eq!(img.main[o..o + n + 4], base[o..o + n + 4], "{} block {i}", p.display());
            }
        }
        assert_eq!(new[l.copy + l.size..], old[l.copy + l.size..]);
        assert_eq!(new[l.size..l.copy], old[l.size..l.copy]);
        let read = match l.sequel {
            None => nds::save::read(&new).unwrap().unwrap(),
            Some(_) => sequel::read(&new).unwrap().0,
        };
        let sound = v.party.iter().flatten().filter(|m| !m.bad).count();
        assert!((sound..=v.party.iter().flatten().count()).contains(&read.party.len()));
        done += 1;
    }
    eprintln!("{done} saves edited");
}

fn set_ok(s: &mut Session, at: Place) {
    set(s, at, |m| {
        m.species = Some(479);
        m.form = Some(2);
        m.shiny = Some(true);
        m.nickname = Some("Zappy".into());
        m.item = Some(1);
        m.level = Some(100);
        m.evs = Some([252, 252, 6, 0, 0, 0]);
        m.mv = Some(MoveSet { slot: 0, id: Some(57), ups: Some(3), ..Default::default() });
    })
    .unwrap();
    let m = see(s, at);
    assert_eq!((m.species, m.form, m.shiny, m.level, m.moves[0].id), (479, 2, true, 100, 57));
}

/// A real mod (`EIDOS_EDIT_MOD`, a mod folder that adds species) over the ROM:
/// its species goes into a real save and comes back, its Pokedex marks go to
/// the mod's own file, and without the mod nothing of it is lost. The mod is
/// found as the launcher finds it, in a profile's folder. `EIDOS_EDIT_KEEP`:
/// a new folder that gets the first such profile, to start the game with.
#[test]
fn real_mod() {
    let (Some((plain, list)), Some(root), Some(rom)) =
        (real(), std::env::var_os("EIDOS_EDIT_MOD"), std::env::var_os("NDS_ROM"))
    else {
        return;
    };
    let profile = tempfile::tempdir().unwrap();
    crate::profile::copy_dir(Path::new(&root), &profile.path().join("mods/mod")).unwrap();
    let find = || crate::gamedata::layers(profile.path(), &profile.path().join("saves"), "black");
    let layers = find();
    assert_eq!(layers.iter().map(|l| l.name.as_str()).collect::<Vec<_>>(), ["mod"]);
    crate::mods::set_enabled(profile.path(), "mod", false).unwrap();
    assert!(find().is_empty());
    crate::mods::set_enabled(profile.path(), "mod", true).unwrap();
    let game = Arc::new(GameData::open(Path::new(&rom), layers, "en").unwrap());
    let new = game.lists().species.last().unwrap().clone();
    assert!(new.id >= FORM_SLOT, "the mod adds no species");
    eprintln!("{} {}: icon {}, front {}", new.id, new.name, game.icon(new.id, 0, false, false).is_some(),
        game.front(new.id, 0, false, false, false).is_some());
    let mut done = 0;
    for p in &list {
        let t = tempfile::tempdir().unwrap();
        let path = t.path().join("pokeblack.sav");
        fs::copy(p, &path).unwrap();
        let Ok(mut s) = Session::open(t.path(), &path, game.clone()) else { continue };
        let spot = (0..BOX_ROOM).map(|index| Place::Box { number: 0, index }).find(|&b| s.mon(b).unwrap().is_none());
        let Some(at) = spot else { continue };
        add(&mut s, at, new.id, 50);
        s.save().unwrap();
        let again = Session::open(t.path(), &path, game.clone()).unwrap();
        assert_eq!(see(&again, at).species_name, new.name);
        let marks = |s: &Session| s.dex().species.iter().find(|d| d.id == new.id).map(|d| (d.seen, d.caught));
        assert_eq!(marks(&again), Some((true, true)));

        // the mod is off: the species is only a number, another edit keeps it
        let files = |dir: &Path| -> Vec<Vec<u8>> {
            let mut v: Vec<PathBuf> = fs::read_dir(dir.join("mods")).unwrap().flatten().map(|e| e.path()).collect();
            v.sort();
            v.iter().map(|d| fs::read(d.join("pokeblack.bin")).unwrap()[8..].to_vec()).collect()
        };
        let kept = files(t.path()).len();
        let mut off = Session::open(t.path(), &path, plain.clone()).unwrap();
        assert!(!see(&off, at).known);
        let money = off.view().trainer.money ^ 1;
        off.change(&Change::Trainer { set: TrainerSet { money: Some(money), ..Default::default() } }).unwrap();
        off.save().unwrap();
        assert_eq!(files(t.path()).len(), kept);
        let back = Session::open(t.path(), &path, game.clone()).unwrap();
        assert_eq!(see(&back, at).species, new.id);
        assert_eq!(marks(&back), Some((true, true)));
        if let Some(keep) = std::env::var_os("EIDOS_EDIT_KEEP").map(PathBuf::from).filter(|k| !k.exists()) {
            let mut s = back;
            s.change(&Change::Move { from: at, to: P0 }).unwrap();
            s.save().unwrap();
            crate::profile::copy_dir(t.path(), &keep).unwrap();
        }
        done += 1;
    }
    eprintln!("{done} saves with the mod's species");
}

/// The player characters' names in each language, from the ROMs in the
/// folder `EIDOS_EDIT_ROMS` (black.nds, black_de.nds, ...).
#[test]
fn real_player_names() {
    let Some(dir) = std::env::var_os("EIDOS_EDIT_ROMS") else { return };
    for (file, lang, want) in [
        ("black", "en", ["Hilbert", "Hilda"]),
        ("black_de", "de", ["Warren", "Lotta"]),
        ("black_es", "es", ["Lucho", "Liza"]),
        ("black_fr", "fr", ["Ludwig", "Ludvina"]),
        ("black_it", "it", ["Alcide", "Anita"]),
        ("black_ja", "en", ["\u{30c8}\u{30a6}\u{30e4}", "\u{30c8}\u{30a6}\u{30b3}"]),
    ] {
        for game in [file.to_string(), file.replace("black", "white")] {
            let rom = Path::new(&dir).join(format!("{game}.nds"));
            assert_eq!(GameData::open(&rom, Vec::new(), lang).unwrap().lists().players, want, "{game}");
        }
    }
}

/// The backend of the browser preview (npm run dev, lib/mock.ts): answers
/// the editor's commands on 127.0.0.1:EIDOS_EDIT_SERVE for a copy of the
/// save EIDOS_EDIT_SAVE, with NDS_ROM's data. Names in the copy are
/// replaced, so a picture never shows a player's.
#[test]
fn preview_server() {
    use std::io::{BufRead, BufReader, Read};
    let var = std::env::var_os;
    let (Some(port), Some(save), Some(rom)) = (var("EIDOS_EDIT_SERVE"), var("EIDOS_EDIT_SAVE"), var("NDS_ROM")) else {
        return;
    };
    let game = Arc::new(GameData::open(Path::new(&rom), Vec::new(), "en").unwrap());
    let t = tempfile::tempdir().unwrap();
    let path = t.path().join("pokeblack.sav");
    // `fresh` starts again, from another copy when it names one
    let fresh = |from: Option<&str>| {
        fs::copy(from.map_or(Path::new(&save), Path::new), &path).unwrap();
        let mut s = Session::open(t.path(), &path, game.clone()).unwrap();
        let name = game.lists().players[0].clone();
        let set = TrainerSet { name: Some(name.clone()), follow: true, ..Default::default() };
        s.change(&Change::Trainer { set }).unwrap();
        let v = s.view();
        let boxes = (0..v.boxes.len()).flat_map(|n| (0..BOX_ROOM).map(move |index| Place::Box { number: n, index }));
        for at in (0..6).map(|index| Place::Party { index }).chain(boxes) {
            if s.mon_view(at).unwrap().is_some_and(|m| m.known && !m.bad && m.ot_name != name) {
                let _ = s.change(&Change::Mon {
                    at,
                    set: Box::new(MonSet { ot_name: Some("Cheren".into()), ..Default::default() }),
                });
            }
        }
        s.save().unwrap();
    };
    fresh(None);
    let mut open: Option<Session> = None;
    let listener = std::net::TcpListener::bind(format!("127.0.0.1:{}", port.to_string_lossy())).unwrap();
    for stream in listener.incoming() {
        let Ok(mut stream) = stream else { continue };
        let mut r = BufReader::new(stream.try_clone().unwrap());
        let mut len = 0;
        let mut line = String::new();
        while r.read_line(&mut line).is_ok_and(|n| n > 2) {
            if let Some(v) = line.to_lowercase().strip_prefix("content-length:") {
                len = v.trim().parse().unwrap_or(0);
            }
            line.clear();
        }
        let mut body = vec![0; len];
        let _ = r.read_exact(&mut body);
        let q: serde_json::Value = serde_json::from_slice(&body).unwrap_or_default();
        let a = &q["args"];
        let answer = answer(q["cmd"].as_str().unwrap_or(""), a, &mut open, &|| {
            Session::open(t.path(), &path, game.clone())
        });
        if q["cmd"] == "fresh" {
            fresh(a["save"].as_str());
        }
        let out = match answer {
            Ok(v) => serde_json::json!({ "ok": v }),
            Err(e) => serde_json::json!({ "err": e }),
        }
        .to_string();
        let _ = write!(
            stream,
            "HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{out}",
            out.len()
        );
    }
}

fn answer(
    cmd: &str,
    a: &serde_json::Value,
    open: &mut Option<Session>,
    start: &dyn Fn() -> R<Session>,
) -> R<serde_json::Value> {
    use serde_json::{from_value, json};
    let bad = |e: serde_json::Error| e.to_string();
    if cmd == "edit_open" {
        *open = Some(start()?);
    }
    if cmd == "edit_close" || cmd == "fresh" {
        *open = None;
        return Ok(json!(null));
    }
    let s = open.as_mut().ok_or("No save is open in the editor.")?;
    Ok(match cmd {
        "edit_open" => json!({ "view": s.view(), "lists": s.data.lists() }),
        "edit_change" => {
            s.change(&from_value(a["change"].clone()).map_err(bad)?)?;
            json!(s.view())
        }
        "edit_mon" => json!(s.mon_view(from_value(a["at"].clone()).map_err(bad)?)?),
        "edit_dex" => json!(s.dex()),
        "edit_dex_detail" => json!(s.dex_detail(from_value(a["species"].clone()).map_err(bad)?)?),
        "edit_save" => {
            s.save()?;
            json!(s.view())
        }
        "edit_art" => {
            let flag = |k: &str| a[k].as_bool().unwrap_or(false);
            let (id, form) = (a["id"].as_u64().unwrap_or(0) as u16, a["form"].as_u64().unwrap_or(0) as u8);
            let img = match a["kind"].as_str().unwrap_or("") {
                "icon" => s.data.icon(id, form, flag("female"), flag("egg")),
                "front" => s
                    .data
                    .front(id, form, flag("female"), flag("shiny"), flag("egg"))
                    .map(|i| crate::square_crop(&i)),
                _ => s.data.item_icon(id).map(|i| crate::centre(&i)),
            };
            json!(img.filter(|i| i.width > 0).map(|i| nds::image::encode_png(&i)))
        }
        _ => return Err(format!("no command {cmd}")),
    })
}
