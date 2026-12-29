//! The banner of a game: its title scene and its logo, both from the
//! player's own ROM. Nothing of them ships with the launcher.
//!
//! The logo is a picture in the cartridge (a/0/2/6: characters, screen,
//! palette). The title scene is 3D, so the installed eidos draws it once: a
//! hidden run with game data, settings and a profile of its own, all in
//! `launcher/title-work`, which goes when the picture is there. The picture
//! stays in `launcher/title/<cartridge>.png`.

use std::collections::HashSet;
use std::fs;
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::time::{Duration, Instant};

use nds::image::{render_screen, Rgba, Zero};
use nds::lz::decompress_if_compressed;
use nds::narc::Narc;
use nds::ncgr::Ncgr;
use nds::nclr::Palette;
use nds::nscr::Nscr;
use nds::rom::Rom;

use crate::game::Game;
use crate::layout::Layout;
use crate::{launch, versions};

/// The first released version that can draw the scene without its interface.
const FIRST: &str = "0.3.1";
/// How long the run may take: the game data is made for it first.
const TIME: Duration = Duration::from_secs(150);

/// Whether a version can draw the title scene.
pub fn knows(id: &str) -> bool {
    id == versions::LOCAL || versions::compare(id, FIRST) != std::cmp::Ordering::Less
}

/// The game's logo as the title screen has it, cut to its size.
pub fn logo(rom: &Rom) -> Result<Rgba, String> {
    let a = Narc::parse(rom.file("a/0/2/6").map_err(|e| e.to_string())?).map_err(|e| e.to_string())?;
    let member = |i: usize| {
        a.raw(i).map(|raw| decompress_if_compressed(raw).into_owned()).map_err(|e| e.to_string())
    };
    let tiles = Ncgr::parse(&member(0)?).map_err(|e| e.to_string())?;
    let screen = Nscr::parse(&member(1)?).map_err(|e| e.to_string())?;
    let palette = Palette::parse(&member(2)?).map_err(|e| e.to_string())?;
    let mut img = render_screen(&screen, &tiles, &palette, Zero::Transparent);
    // the DS shows the first 192 rows of it
    img.height = img.height.min(192);
    img.pixels.truncate(img.width * img.height * 4);
    Ok(img)
}

fn file(layout: &Layout, code: &str) -> PathBuf {
    layout.launcher().join("title").join(format!("{code}.png"))
}

/// The title scene drawn before.
pub fn kept(layout: &Layout, code: &str) -> Option<Vec<u8>> {
    fs::read(file(layout, code)).ok().filter(|b| b.starts_with(b"\x89PNG"))
}

/// One run at a time; what failed is not tried again before the next start.
static WORK: Mutex<Option<HashSet<(String, String)>>> = Mutex::new(None);

/// Draws the title scene with the game program `v` and keeps it.
pub fn draw(layout: &Layout, v: &versions::Resolved, game: Game, code: &str, rom: &Path) -> Option<Vec<u8>> {
    let mut failed = WORK.lock().unwrap_or_else(|e| e.into_inner());
    // the run this one waited for may have drawn it
    if let Some(png) = kept(layout, code) {
        return Some(png);
    }
    let key = (code.to_string(), v.id.clone());
    if !knows(&v.id) || failed.get_or_insert_with(HashSet::new).contains(&key) {
        return None;
    }
    let work = layout.launcher().join("title-work");
    let _ = fs::remove_dir_all(&work);
    let png = run(&v.exe, game, rom, &work);
    let _ = fs::remove_dir_all(&work);
    match png {
        Ok(png) => {
            let to = file(layout, code);
            let tmp = to.with_extension("tmp");
            let _ = fs::create_dir_all(to.parent()?);
            let _ = fs::write(&tmp, &png).and_then(|_| fs::rename(&tmp, &to));
            Some(png)
        }
        Err(why) => {
            eprintln!("title scene of {code}: {why}");
            failed.get_or_insert_with(HashSet::new).insert(key);
            None
        }
    }
}

const SETTINGS: &str = "[Display]\nmode = windowed\nvsync = off\n[Layout]\narrangement = one\nui_theme = kosmos\n[Extras]\nupdate_check = off\ndiscord_status = off\n";

/// The steps to the title scene: START skips the opening films. The figure
/// turns, and each game's picture is taken where it stands well.
fn steps(game: Game) -> String {
    match game {
        Game::Black => "frames 400\nkey START\nframes 420\nshot title\nquit\n",
        Game::White => "frames 400\nkey START\nframes 240\nshot title\nquit\n",
        Game::Black2 | Game::White2 => "wait 700\nmash START 200\nwait 360\nshot title\nquit\n",
    }
    .to_string()
}

fn run(exe: &Path, game: Game, rom: &Path, work: &Path) -> Result<Vec<u8>, String> {
    let at = |n: &str| work.join(n);
    for d in ["profile/saves", "shots", "user", "tmp"] {
        fs::create_dir_all(at(d)).map_err(|e| e.to_string())?;
    }
    fs::write(at("profile/settings.ini"), SETTINGS).map_err(|e| e.to_string())?;
    fs::write(at("steps.txt"), steps(game)).map_err(|e| e.to_string())?;
    let log = fs::File::create(at("log.txt")).map_err(|e| e.to_string())?;
    let mut cmd = launch::command(exe);
    cmd.arg("--profile-dir").arg(at("profile"));
    cmd.arg("--data-root").arg(at("data")).arg("--rom").arg(rom);
    if game.sequel() {
        cmd.args(["--window", "on", "--layout", "one", "--watchdog", "60", "--shot-dir"]).arg(at("shots"));
        cmd.arg("--live").arg(at("steps.txt"));
    } else {
        cmd.args(["--window", "--layout", "one", "--frames", "9000", "--watchdog", "60", "--screenshot-dir"]);
        cmd.arg(at("shots")).env("EIDOS_UI_SCRIPT", at("steps.txt"));
    }
    cmd.env("EIDOS_UI_BARE", "1")
        .env("EIDOS_WINDOW_HIDDEN", "1")
        .env("EIDOS_WINDOW_SIZE", "1920x1080")
        .env("EIDOS_UI_THEME", if game.sequel() { "achroma" } else { "kosmos" })
        .env("SDL_AUDIODRIVER", "dummy")
        .stdout(log.try_clone().map_err(|e| e.to_string())?)
        .stderr(log);
    // its own user folder: the player's settings and game data stay out
    for k in ["APPDATA", "LOCALAPPDATA", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "HOME"] {
        cmd.env(k, at("user"));
    }
    // Windows names the folder of the settings itself, whatever LOCALAPPDATA
    // says: without these the run would write its own data folder into the
    // player's config.txt, and the next start would find no game data.
    for k in ["EIDOS_HOME", "EIDOS_USER_DIR"] {
        cmd.env(k, at("user"));
    }
    for k in ["TEMP", "TMP", "TMPDIR"] {
        cmd.env(k, at("tmp"));
    }
    if let Some(dir) = exe.parent() {
        cmd.current_dir(dir);
    }
    let mut child = cmd.spawn().map_err(|e| e.to_string())?;
    let began = Instant::now();
    let status = loop {
        match child.try_wait().map_err(|e| e.to_string())? {
            Some(s) => break s,
            None if began.elapsed() > TIME => {
                let _ = child.kill();
                let _ = child.wait();
                return Err("it took too long".into());
            }
            None => std::thread::sleep(Duration::from_millis(100)),
        }
    };
    let shot = fs::read_dir(at("shots"))
        .map_err(|e| e.to_string())?
        .flatten()
        .map(|e| e.path())
        .find(|p| p.is_file())
        .ok_or_else(|| {
            let text = fs::read(at("log.txt")).unwrap_or_default();
            let text = String::from_utf8_lossy(&text);
            format!("no picture ({status}): {}", text.lines().last().unwrap_or(""))
        })?;
    let bytes = fs::read(&shot).map_err(|e| e.to_string())?;
    let img = if bytes.starts_with(b"\x89PNG") {
        return Ok(bytes);
    } else {
        bmp(&bytes).ok_or("the picture is of an unknown kind")?
    };
    // a black picture is a run that ended elsewhere
    let bright = img.pixels.chunks_exact(4).filter(|p| p[0] as u32 + p[1] as u32 + p[2] as u32 > 60).count();
    if bright * 20 < img.width * img.height {
        return Err("the picture is black".into());
    }
    Ok(nds::image::encode_png(&img))
}

/// A BMP of 24 or 32 bits a dot, as the game writes its pictures.
fn bmp(b: &[u8]) -> Option<Rgba> {
    let u32_at = |at: usize| Some(u32::from_le_bytes(b.get(at..at + 4)?.try_into().ok()?));
    if !b.starts_with(b"BM") {
        return None;
    }
    let (start, w, h) = (u32_at(10)? as usize, u32_at(18)? as i32, u32_at(22)? as i32);
    let bytes = (u32_at(28)? & 0xFFFF) as usize / 8;
    let (w, rows) = (usize::try_from(w).ok()?, h.unsigned_abs() as usize);
    if !(3..=4).contains(&bytes) || w == 0 || rows == 0 || w > 8192 || rows > 8192 {
        return None;
    }
    let pitch = (w * bytes).div_ceil(4) * 4;
    let mut out = Rgba::new(w, rows);
    for y in 0..rows {
        let from = start + pitch * if h > 0 { rows - 1 - y } else { y };
        let row = b.get(from..from + w * bytes)?;
        for (x, p) in row.chunks_exact(bytes).enumerate() {
            let d = (y * w + x) * 4;
            out.pixels[d..d + 4].copy_from_slice(&[p[2], p[1], p[0], 255]);
        }
    }
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_bmp_is_read_from_the_bottom() {
        let mut b = vec![0u8; 54];
        b[..2].copy_from_slice(b"BM");
        b[10] = 54;
        b[18] = 1;
        b[22] = 2;
        b[28] = 24;
        b.extend([1, 2, 3, 0, 4, 5, 6, 0]);
        let i = bmp(&b).unwrap();
        assert_eq!((i.width, i.height), (1, 2));
        assert_eq!(i.pixels, [6, 5, 4, 255, 3, 2, 1, 255]);
        assert!(bmp(&b[..58]).is_none());
        assert!(bmp(b"GIF").is_none());
    }

    #[test]
    fn only_versions_that_can() {
        assert!(!knows("0.3.0"));
        assert!(knows("0.3.1") && knows("0.10.0") && knows(versions::LOCAL));
    }

    /// With EIDOS_TITLE_EXE a program, EIDOS_TITLE_ROM its ROM and
    /// EIDOS_MOCK_OUT the folder for the pictures.
    #[test]
    fn real_title() {
        let var = |n: &str| std::env::var_os(n).map(PathBuf::from);
        let (Some(rom), Some(out)) = (var("EIDOS_TITLE_ROM"), var("EIDOS_MOCK_OUT")) else {
            return;
        };
        let r = Rom::open(&rom).unwrap();
        let code = r.header().unwrap()[12..16].iter().map(|&b| b as char).collect::<String>();
        fs::write(out.join(format!("logo_{code}.png")), nds::image::encode_png(&logo(&r).unwrap())).unwrap();
        let clean = crate::logoedge::clean(&logo(&r).unwrap()).unwrap();
        fs::write(out.join(format!("clean_{code}.png")), nds::image::encode_png(&clean)).unwrap();
        if let Some(exe) = var("EIDOS_TITLE_EXE") {
            let work = out.join(format!("work-{code}"));
            let png = run(&exe, Game::from_code(&code).unwrap(), &rom, &work).unwrap();
            fs::write(out.join(format!("title_{code}.png")), png).unwrap();
            fs::remove_dir_all(work).unwrap();
        }
    }
}
