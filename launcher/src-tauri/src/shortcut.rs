//! A shortcut on the desktop that starts a profile's game: it runs the
//! launcher with `--play NAME`, so the version, the ROM and the mods are the
//! profile's of that day.

use std::path::{Path, PathBuf};

/// The argument the shortcut starts the launcher with.
pub const PLAY: &str = "--play";

/// The profile named after `--play`.
pub fn wanted(args: &[String]) -> Option<String> {
    let at = args.iter().position(|a| a == PLAY)?;
    args.get(at + 1).filter(|n| !n.is_empty()).cloned()
}

/// Writes the shortcut into `desktop`; its path. One the launcher made
/// before for the same profile is written again.
pub fn create(desktop: &Path, launcher: &Path, profile: &str) -> Result<PathBuf, String> {
    let file = desktop.join(format!("eidos {profile}.{EXTENSION}"));
    write(&file, launcher, profile).map_err(|e| format!("Could not write {}: {e}", file.display()))?;
    Ok(file)
}

#[cfg(windows)]
const EXTENSION: &str = "lnk";
#[cfg(target_os = "macos")]
const EXTENSION: &str = "command";
#[cfg(not(any(windows, target_os = "macos")))]
const EXTENSION: &str = "desktop";

/// A profile name between quotes: a name holds no quote (profile.rs,
/// validate_name).
#[cfg(windows)]
fn write(file: &Path, launcher: &Path, profile: &str) -> Result<(), String> {
    use windows::core::{Interface, HSTRING};
    use windows::Win32::System::Com::{
        CoCreateInstance, CoInitializeEx, CoUninitialize, IPersistFile, CLSCTX_INPROC_SERVER,
        COINIT_APARTMENTTHREADED,
    };
    use windows::Win32::UI::Shell::{IShellLinkW, ShellLink};

    let make = || -> windows::core::Result<()> {
        unsafe {
            let link: IShellLinkW = CoCreateInstance(&ShellLink, None, CLSCTX_INPROC_SERVER)?;
            link.SetPath(&HSTRING::from(launcher))?;
            link.SetArguments(&HSTRING::from(format!("{PLAY} \"{profile}\"")))?;
            link.SetDescription(&HSTRING::from(format!("Play {profile}")))?;
            if let Some(dir) = launcher.parent() {
                link.SetWorkingDirectory(&HSTRING::from(dir))?;
            }
            link.cast::<IPersistFile>()?.Save(&HSTRING::from(file), true)
        }
    };
    // a thread of its own: COM is set up for it alone
    std::thread::scope(|s| {
        s.spawn(|| {
            unsafe { CoInitializeEx(None, COINIT_APARTMENTTHREADED) }.ok().map_err(|e| e.message())?;
            let out = make().map_err(|e| e.message());
            unsafe { CoUninitialize() };
            out
        })
        .join()
        .map_err(|_| "the shortcut could not be made".to_string())?
    })
}

#[cfg(not(windows))]
fn write(file: &Path, launcher: &Path, profile: &str) -> Result<(), String> {
    use std::os::unix::fs::PermissionsExt;
    std::fs::write(file, text(&launcher.to_string_lossy(), profile)).map_err(|e| e.to_string())?;
    std::fs::set_permissions(file, std::fs::Permissions::from_mode(0o755)).map_err(|e| e.to_string())
}

/// A shell script for macOS.
#[cfg(target_os = "macos")]
fn text(launcher: &str, profile: &str) -> String {
    let q = |s: &str| format!("'{}'", s.replace('\'', "'\\''"));
    format!("#!/bin/sh\nexec {} {PLAY} {}\n", q(launcher), q(profile))
}

/// A desktop entry; in its Exec line a quoted argument escapes `"`, `` ` ``,
/// `$` and `\`, a backslash twice (the file's own strings escape it too), and
/// `%` stands for itself doubled.
#[cfg(not(any(windows, target_os = "macos")))]
fn text(launcher: &str, profile: &str) -> String {
    let q = |s: &str| {
        let mut out = String::from("\"");
        for c in s.chars() {
            match c {
                '\\' => out.push_str("\\\\\\\\"),
                '"' | '`' | '$' => {
                    out.push_str("\\\\");
                    out.push(c);
                }
                '%' => out.push_str("%%"),
                c => out.push(c),
            }
        }
        out + "\""
    };
    format!(
        "[Desktop Entry]\nType=Application\nName=eidos {profile}\nExec={} {PLAY} {}\nTerminal=false\nCategories=Game;\n",
        q(launcher),
        q(profile)
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_profile_of_a_start() {
        let a = |v: &[&str]| v.iter().map(|s| s.to_string()).collect::<Vec<_>>();
        assert_eq!(wanted(&a(&["x.exe", "--play", "Black 2"])).as_deref(), Some("Black 2"));
        assert_eq!(wanted(&a(&["x.exe", "--play"])), None);
        assert_eq!(wanted(&a(&["x.exe", "eidos://join/AB"])), None);
    }

    #[test]
    fn a_shortcut_is_written_and_written_again() {
        let t = tempfile::tempdir().unwrap();
        let exe = std::env::current_exe().unwrap();
        for _ in 0..2 {
            let f = create(t.path(), &exe, "Pokémon é").unwrap();
            assert!(std::fs::metadata(&f).unwrap().len() > 20);
        }
        assert_eq!(std::fs::read_dir(t.path()).unwrap().count(), 1);
        assert!(create(&t.path().join("none"), &exe, "x").is_err());
    }
}
