//! Starting eidos: the arguments for a normal start and for an invite link.

use std::ffi::{OsStr, OsString};
use std::fs::{self, File};
use std::io;
use std::path::Path;
use std::process::{Child, Command, ExitStatus};
use std::time::Duration;

const INVITE_PREFIX: &str = "eidos://join/";
const CODE_MAX: usize = 64;

/// The join code in an `eidos://join/<code>` link, or None when the text is
/// not such a link. The code is letters, digits, `-` and `_` only, because it
/// is handed to a program as an argument.
pub fn parse_invite(url: &str) -> Option<String> {
    let url = url.trim();
    let head = url.get(..INVITE_PREFIX.len())?;
    if !head.eq_ignore_ascii_case(INVITE_PREFIX) {
        return None;
    }
    let code = url[INVITE_PREFIX.len()..].trim_end_matches('/');
    let ok = !code.is_empty()
        && code.len() <= CODE_MAX
        && code
            .chars()
            .all(|c| c.is_ascii_alphanumeric() || c == '-' || c == '_');
    ok.then(|| code.to_string())
}

/// The invite link for a code.
pub fn invite_url(code: &str) -> String {
    format!("{INVITE_PREFIX}{code}")
}

/// The screen layout a start asks for. Classic adds `--two-screens` (the
/// saved two-screen arrangement, never the one screen); One adds `--layout one`.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
pub enum Layout {
    #[default]
    Classic,
    One,
}

impl Layout {
    /// "classic" or "one"; anything else is refused.
    pub fn parse(text: &str) -> Option<Layout> {
        match text {
            "classic" => Some(Layout::Classic),
            "one" => Some(Layout::One),
            _ => None,
        }
    }
}

/// The arguments for eidos: the profile folder, `--window` (eidos runs
/// headless when it gets arguments other than the profile and the invite),
/// the game data folder when the profile sets one, `--two-screens` or
/// `--layout one`, `--speech on` or `off` for a version that knows it, and
/// for a join the invite link (eidos opens Multiplayer and joins).
pub fn eidos_args(
    profile_dir: &Path,
    data_root: &str,
    join: Option<&str>,
    layout: Layout,
    speech: Option<bool>,
) -> Vec<OsString> {
    let mut args = vec![
        OsString::from("--profile-dir"),
        profile_dir.into(),
        OsString::from("--window"),
    ];
    if !data_root.is_empty() {
        args.push("--data-root".into());
        args.push(data_root.into());
    }
    match layout {
        Layout::Classic => args.push("--two-screens".into()),
        Layout::One => {
            args.push("--layout".into());
            args.push("one".into());
        }
    }
    if let Some(on) = speech {
        args.push("--speech".into());
        args.push(if on { "on" } else { "off" }.into());
    }
    if let Some(code) = join {
        args.push(invite_url(code).into());
    }
    args
}

/// The arguments for the program of Black 2 or White 2 (games/bw2/boot.c):
/// its game data folder is always said, for both games would else share one
/// place.  The ROM only while there is no game data: the program checks a
/// ROM it is given from end to end, seconds at each start.
pub fn sequel_args(profile_dir: &Path, data_root: &str, rom: &Path, layout: Layout) -> Vec<OsString> {
    let mut args: Vec<OsString> = vec![
        "--profile-dir".into(),
        profile_dir.into(),
        "--data-root".into(),
        data_root.into(),
        "--layout".into(),
        if layout == Layout::One { "one" } else { "vertical" }.into(),
        "--window".into(),
        "on".into(),
    ];
    if !Path::new(data_root).join("eidos_manifest.json").is_file() {
        args.extend(["--rom".into(), rom.into()]);
    }
    args
}

/// Variables an AppImage's start script sets for its own program, whatever
/// their value was before.
const APPIMAGE_VARS: [&str; 6] =
    ["APPDIR", "APPIMAGE", "ARGV0", "OWD", "GTK_THEME", "PYTHONDONTWRITEBYTECODE"];

/// What a variable is outside the AppImage mounted at `appdir`: None leaves
/// it alone, Some(None) unsets it, Some(Some(v)) sets it to `v`. A list keeps
/// the entries that are not the AppImage's (LD_LIBRARY_PATH, PATH,
/// XDG_DATA_DIRS and the like).
fn outside_appimage(key: &str, value: &str, appdir: &str) -> Option<Option<String>> {
    if APPIMAGE_VARS.contains(&key) {
        return Some(None);
    }
    let ours = |p: &str| p == appdir || p.strip_prefix(appdir).is_some_and(|r| r.starts_with('/'));
    if !value.split(':').any(ours) {
        return None;
    }
    let kept: Vec<&str> = value.split(':').filter(|p| !p.is_empty() && !ours(p)).collect();
    Some((!kept.is_empty()).then(|| kept.join(":")))
}

/// A command for a program that is not the launcher's own. The launcher's
/// AppImage points the library, GTK and Python paths at the files it brings,
/// which are older than the system's: another program must not load those.
pub fn command(program: impl AsRef<OsStr>) -> Command {
    let mut cmd = Command::new(program);
    if cfg!(target_os = "linux") {
        if let Some(appdir) = std::env::var("APPDIR").ok().filter(|d| d.starts_with('/')) {
            for (key, value) in std::env::vars_os() {
                let (Some(k), Some(v)) = (key.to_str(), value.to_str()) else {
                    continue;
                };
                match outside_appimage(k, v, appdir.trim_end_matches('/')) {
                    None => {}
                    Some(None) => {
                        cmd.env_remove(k);
                    }
                    Some(Some(new)) => {
                        cmd.env(k, new);
                    }
                }
            }
        }
    }
    cmd
}

/// How long an opener has to fail. One still running after it has the file
/// manager open.
const OPEN_TIME: Duration = Duration::from_secs(3);

/// Opens `path` with the system's opener and reports an opener that ends with
/// an error. Not on Windows: explorer ends with 1 when it worked.
pub fn open_with(opener: &str, path: &Path) -> Result<(), String> {
    let mut child = command(opener).arg(path).spawn().map_err(|e| format!("{opener}: {e}"))?;
    if cfg!(windows) {
        return Ok(());
    }
    let start = std::time::Instant::now();
    while start.elapsed() < OPEN_TIME {
        match child.try_wait().map_err(|e| e.to_string())? {
            Some(s) if s.success() => return Ok(()),
            Some(s) => return Err(format!("{opener} ended with an error ({s})")),
            None => std::thread::sleep(Duration::from_millis(50)),
        }
    }
    // Collects the opener's end, whenever that is.
    std::thread::spawn(move || child.wait());
    Ok(())
}

/// How soon an end with an error counts as a start that failed.
const START_TIME: Duration = Duration::from_secs(20);

/// What to tell the player when the game ended by itself with an error right
/// after its start. `log`: what the game wrote, its last line is the reason.
pub fn start_failure(status: ExitStatus, after: Duration, log: Option<&Path>) -> Option<String> {
    if status.success() || after > START_TIME {
        return None;
    }
    let text = log.and_then(|f| fs::read(f).ok()).unwrap_or_default();
    let text = String::from_utf8_lossy(&text);
    let last = text.lines().map(str::trim).rfind(|l| !l.is_empty()).unwrap_or("");
    Some(if last.is_empty() {
        format!("eidos closed right after the start ({status}).")
    } else {
        format!("eidos closed right after the start ({status}): {last}")
    })
}

/// Starts the program in its own folder (its libraries are beside it).
/// `prism`: the speech library, for a game that is to speak (src/speech.rs).
/// `log`: the file that takes what the game writes to its error output.
pub fn spawn(exe: &Path, args: &[OsString], prism: Option<&Path>, log: Option<&Path>) -> io::Result<Child> {
    let mut cmd = command(exe);
    cmd.args(args);
    if let Some(file) = log.and_then(|f| File::create(f).ok()) {
        cmd.stderr(file);
    }
    if let Some(file) = prism {
        cmd.env(crate::speech::PRISM_ENV, file);
    }
    if let Some(dir) = exe.parent() {
        cmd.current_dir(dir);
    }
    cmd.spawn()
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::path::PathBuf;

    #[test]
    fn invite_links() {
        assert_eq!(parse_invite("eidos://join/ABCD-12").as_deref(), Some("ABCD-12"));
        assert_eq!(parse_invite("EIDOS://join/xy9/").as_deref(), Some("xy9"));
        assert_eq!(parse_invite("  eidos://join/Q  ").as_deref(), Some("Q"));
        assert_eq!(parse_invite("eidos://join/"), None);
        assert_eq!(parse_invite("eidos://host/ABC"), None);
        assert_eq!(parse_invite("https://join/ABC"), None);
        assert_eq!(parse_invite("eidos://join/a b"), None);
        assert_eq!(parse_invite("eidos://join/a\"b"), None);
        assert_eq!(parse_invite("eidos://join/--x y"), None);
        assert_eq!(parse_invite(&format!("eidos://join/{}", "a".repeat(65))), None);
        assert_eq!(parse_invite("é"), None);
    }

    #[test]
    fn appimage_variables_stay_inside() {
        let out = |k: &str, v: &str| outside_appimage(k, v, "/tmp/.mount_eidosX");
        let list = "/tmp/.mount_eidosX/usr/lib/:/tmp/.mount_eidosX/lib/:";
        assert_eq!(out("LD_LIBRARY_PATH", list), Some(None));
        assert_eq!(out("LD_LIBRARY_PATH", &format!("{list}/opt/x")), Some(Some("/opt/x".into())));
        assert_eq!(out("PATH", "/tmp/.mount_eidosX/usr/bin/:/usr/bin:/bin"), Some(Some("/usr/bin:/bin".into())));
        assert_eq!(out("GTK_PATH", "/tmp/.mount_eidosX//usr/lib/gtk-3.0"), Some(None));
        assert_eq!(out("APPIMAGE", "/home/a/eidos.AppImage"), Some(None));
        // another AppImage's folder, and what has nothing to do with it
        assert_eq!(out("PATH", "/tmp/.mount_eidosXY/bin:/bin"), None);
        assert_eq!(out("DBUS_SESSION_BUS_ADDRESS", "unix:path=/run/user/1000/bus"), None);
    }

    #[cfg(any(unix, windows))]
    #[test]
    fn a_start_that_fails_is_told() {
        #[cfg(unix)]
        use std::os::unix::process::ExitStatusExt;
        #[cfg(windows)]
        use std::os::windows::process::ExitStatusExt;
        #[cfg(unix)]
        let bad = ExitStatus::from_raw(127 << 8);
        #[cfg(windows)]
        let bad = ExitStatus::from_raw(127);
        let t = tempfile::tempdir().unwrap();
        let log = t.path().join("last-start.txt");
        fs::write(&log, "eidos: one\nlibX.so: not found\n\n").unwrap();
        let soon = Duration::from_secs(1);
        assert!(start_failure(bad, soon, Some(&log)).unwrap().ends_with(": libX.so: not found"));
        assert!(start_failure(bad, soon, None).unwrap().ends_with("127)."));
        assert_eq!(start_failure(bad, Duration::from_secs(60), Some(&log)), None);
        assert_eq!(start_failure(ExitStatus::from_raw(0), soon, Some(&log)), None);
    }

    #[test]
    fn play_arguments() {
        let dir = PathBuf::from("/u/profiles/Default");
        let a = eidos_args(&dir, "", None, Layout::Classic, None);
        assert_eq!(
            a,
            [
                OsString::from("--profile-dir"),
                dir.clone().into(),
                OsString::from("--window"),
                OsString::from("--two-screens")
            ]
        );
        let j = eidos_args(&dir, "", Some("ABC123"), Layout::Classic, None);
        assert_eq!(
            j,
            [
                OsString::from("--profile-dir"),
                dir.into(),
                OsString::from("--window"),
                OsString::from("--two-screens"),
                OsString::from("eidos://join/ABC123")
            ]
        );
    }

    #[test]
    fn data_root_goes_before_the_invite() {
        let dir = PathBuf::from("/u/profiles/Default");
        let a = eidos_args(&dir, "/games/eidos", Some("ABC123"), Layout::Classic, None);
        assert_eq!(
            a,
            [
                OsString::from("--profile-dir"),
                dir.into(),
                OsString::from("--window"),
                OsString::from("--data-root"),
                OsString::from("/games/eidos"),
                OsString::from("--two-screens"),
                OsString::from("eidos://join/ABC123")
            ]
        );
    }

    #[test]
    fn one_screen_layout() {
        let dir = PathBuf::from("/u/profiles/Default");
        let a = eidos_args(&dir, "/games/eidos", Some("ABC123"), Layout::One, None);
        assert_eq!(
            a,
            [
                OsString::from("--profile-dir"),
                dir.clone().into(),
                OsString::from("--window"),
                OsString::from("--data-root"),
                OsString::from("/games/eidos"),
                OsString::from("--layout"),
                OsString::from("one"),
                OsString::from("eidos://join/ABC123")
            ]
        );
        let b = eidos_args(&dir, "", None, Layout::One, None);
        assert_eq!(b.len(), 5);
        assert!(!eidos_args(&dir, "", None, Layout::Classic, None).iter().any(|x| x == "--layout"));
    }

    #[test]
    fn speech_goes_before_the_invite() {
        let dir = PathBuf::from("/u/profiles/Default");
        let a = eidos_args(&dir, "", Some("ABC123"), Layout::One, Some(true));
        assert_eq!(a[a.len() - 3..], ["--speech", "on", "eidos://join/ABC123"].map(OsString::from));
        let b = eidos_args(&dir, "", None, Layout::One, Some(false));
        assert_eq!(b[b.len() - 2..], ["--speech", "off"].map(OsString::from));
        assert!(!eidos_args(&dir, "", None, Layout::One, None).iter().any(|x| x == "--speech"));
    }

    #[test]
    fn layout_names() {
        assert_eq!(Layout::parse("classic"), Some(Layout::Classic));
        assert_eq!(Layout::parse("one"), Some(Layout::One));
        assert_eq!(Layout::parse("One"), None);
        assert_eq!(Layout::parse("--x"), None);
        assert_eq!(Layout::default(), Layout::Classic);
    }

    /// Runs a real eidos with a hidden window for a few frames. Needs
    /// `LAUNCHER_TEST_EXE`; run with `cargo test -- --ignored`.
    #[test]
    #[ignore]
    fn starts_a_real_eidos() {
        let Ok(exe) = std::env::var("LAUNCHER_TEST_EXE") else {
            return;
        };
        let scratch = tempfile::tempdir().unwrap();
        let dir = scratch.path().join("profile");
        let mut args = eidos_args(&dir, "", Some("TEST42"), Layout::Classic, None);
        args.extend(["--frames".into(), "300".into()]);
        std::env::set_var("EIDOS_WINDOW_HIDDEN", "1");
        let status = spawn(Path::new(&exe), &args, None, None).unwrap().wait().unwrap();
        println!("exit: {status}");
        assert!(dir.join("saves").is_dir() && dir.join("mods").is_dir());
    }

    #[test]
    fn a_sequel_gets_its_rom_until_it_has_its_data() {
        let t = tempfile::tempdir().unwrap();
        let data = t.path().to_string_lossy().into_owned();
        let has = || sequel_args(Path::new("P"), &data, Path::new("R.nds"), Layout::One).contains(&"--rom".into());
        assert!(has());
        std::fs::write(t.path().join("eidos_manifest.json"), "{}").unwrap();
        assert!(!has());
    }
}
