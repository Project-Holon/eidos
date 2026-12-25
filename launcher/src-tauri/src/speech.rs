//! Speech in the game, for players who use a screen reader
//! (docs/accessibility.md): where the speech library lies, which versions
//! take the switch, and whether a screen reader runs now.

use std::cmp::Ordering;
use std::path::{Path, PathBuf};

use crate::layout::Layout;
use crate::versions;

/// The library's name on this system (host/speech.c).
pub const PRISM_FILE: &str = if cfg!(windows) {
    "prism.dll"
} else if cfg!(target_os = "macos") {
    "libprism.dylib"
} else {
    "libprism.so"
};
/// Tells the game where it is.
pub const PRISM_ENV: &str = "EIDOS_PRISM";

/// The first released version that knows `--speech`.
const FIRST: &str = "0.3.1";

/// Whether the version takes `--speech`: an older one refuses to start with it.
pub fn knows(id: &str) -> bool {
    id == versions::LOCAL || versions::compare(id, FIRST) != Ordering::Less
}

/// Whether the version brings the library inside its AppImage, where only the
/// game itself finds it (tools/package_release.py). A Windows version has it
/// beside the program: `library` finds that one.
pub fn inside(id: &str) -> bool {
    cfg!(target_os = "linux") && id != versions::LOCAL && knows(id)
}

/// The library: the file the player's own EIDOS_PRISM names, else in the
/// eidos folder or its `launcher` folder (an update of the game or of the
/// launcher leaves both alone), else beside the launcher, else beside the
/// game `exe`.
pub fn library(layout: &Layout, exe: &Path) -> Option<PathBuf> {
    let named = std::env::var_os(PRISM_ENV).filter(|v| !v.is_empty()).map(PathBuf::from);
    if let Some(file) = named {
        return file.is_file().then_some(file);
    }
    let mut dirs = vec![layout.root.clone(), layout.launcher()];
    // an AppImage runs from a place of its own: the file is beside the image
    dirs.extend(std::env::var_os("APPIMAGE").and_then(|p| PathBuf::from(p).parent().map(Path::to_path_buf)));
    dirs.extend(std::env::current_exe().ok().and_then(|p| p.parent().map(Path::to_path_buf)));
    dirs.extend(exe.parent().map(Path::to_path_buf));
    find(&dirs)
}

fn find(dirs: &[PathBuf]) -> Option<PathBuf> {
    dirs.iter()
        .filter(|d| d.is_absolute())
        .map(|d| d.join(PRISM_FILE))
        .find(|f| f.is_file())
}

/// Whether a screen reader runs. Not known counts as no.
pub fn screen_reader() -> bool {
    reader::running()
}

#[cfg(target_os = "linux")]
mod reader {
    use std::collections::HashMap;

    use zbus::blocking::{connection, Connection, Proxy};

    pub fn running() -> bool {
        ask().unwrap_or(false)
    }

    /// The desktop's own word, `org.a11y.Status ScreenReaderEnabled`. It is
    /// off where the reader was not started by the desktop, and at-spi2-core
    /// 2.62 has it no more: then, whether a program listens to the text caret
    /// and to the focus of every application, as a screen reader does.
    fn ask() -> zbus::Result<bool> {
        let session = Connection::session()?;
        let status = Proxy::new(&session, "org.a11y.Bus", "/org/a11y/bus", "org.a11y.Status")?;
        if status.get_property::<bool>("ScreenReaderEnabled").unwrap_or(false) {
            return Ok(true);
        }
        let bus = Proxy::new(&session, "org.a11y.Bus", "/org/a11y/bus", "org.a11y.Bus")?;
        let address: String = bus.call("GetAddress", &())?;
        let a11y = connection::Builder::address(address.as_str())?.build()?;
        let registry = Proxy::new(
            &a11y,
            "org.a11y.atspi.Registry",
            "/org/a11y/atspi/registry",
            "org.a11y.atspi.Registry",
        )?;
        let events: Vec<(String, String)> = registry.call("GetRegisteredEvents", &())?;
        Ok(listens_like_a_reader(&events))
    }

    /// `events`: the program and the event, "Object:TextCaretMoved:".
    pub fn listens_like_a_reader(events: &[(String, String)]) -> bool {
        let mut who: HashMap<&str, (bool, bool)> = HashMap::new();
        for (program, event) in events {
            let e = event.to_ascii_lowercase().replace('-', "");
            let has = who.entry(program).or_default();
            has.0 |= e.starts_with("object:textcaretmoved");
            has.1 |= e.starts_with("object:statechanged") || e.starts_with("focus:");
        }
        who.values().any(|&(caret, focus)| caret && focus)
    }
}

#[cfg(windows)]
mod reader {
    use std::ffi::c_void;

    #[link(name = "user32")]
    extern "system" {
        fn SystemParametersInfoW(action: u32, param: u32, out: *mut c_void, ini: u32) -> i32;
    }
    const SPI_GETSCREENREADER: u32 = 0x0046;

    pub fn running() -> bool {
        let mut on: i32 = 0;
        // SAFETY: the call writes one BOOL to `on`, which outlives it.
        let ok = unsafe { SystemParametersInfoW(SPI_GETSCREENREADER, 0, (&mut on as *mut i32).cast(), 0) };
        ok != 0 && on != 0
    }
}

#[cfg(not(any(windows, target_os = "linux")))]
mod reader {
    pub fn running() -> bool {
        false
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn versions_with_the_switch() {
        assert!(knows(versions::LOCAL));
        assert!(knows("0.3.1"));
        assert!(knows("0.10.0"));
        assert!(!knows("0.3.0"));
        assert!(!knows("0.1.9"));
    }

    #[test]
    fn the_first_folder_with_the_library() {
        let t = tempfile::tempdir().unwrap();
        let (a, b) = (t.path().join("a"), t.path().join("b"));
        for d in [&a, &b] {
            std::fs::create_dir(d).unwrap();
        }
        let dirs = [PathBuf::new(), a.clone(), b.clone()];
        assert_eq!(find(&dirs), None);
        std::fs::write(b.join(PRISM_FILE), "x").unwrap();
        assert_eq!(find(&dirs), Some(b.join(PRISM_FILE)));
        std::fs::write(a.join(PRISM_FILE), "x").unwrap();
        assert_eq!(find(&dirs), Some(a.join(PRISM_FILE)));
        // a folder of that name is no library
        std::fs::remove_file(a.join(PRISM_FILE)).unwrap();
        std::fs::create_dir(a.join(PRISM_FILE)).unwrap();
        assert_eq!(find(&dirs), Some(b.join(PRISM_FILE)));
    }

    #[cfg(target_os = "linux")]
    #[test]
    fn who_listens() {
        let ev = |l: &[(&str, &str)]| -> Vec<(String, String)> {
            l.iter().map(|(a, b)| (a.to_string(), b.to_string())).collect()
        };
        let reader = reader::listens_like_a_reader;
        assert!(reader(&ev(&[(":1.6", "Object:StateChanged:"), (":1.6", "Object:TextCaretMoved:")])));
        assert!(reader(&ev(&[(":1.6", "focus:"), (":1.6", "object:text-caret-moved")])));
        // two programs with one each, a window manager's helper, nobody
        assert!(!reader(&ev(&[(":1.6", "Object:StateChanged:"), (":1.7", "Object:TextCaretMoved:")])));
        assert!(!reader(&ev(&[(":1.7", "Window:Activate:"), (":1.7", "Object:StateChanged:")])));
        assert!(!reader(&[]));
    }
}
