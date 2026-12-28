//! Pictures of ours drawn by the game itself, as its scripts draw theirs: a picture is given to the game through VISE
//! (it becomes a texture of the game's), and drawn each frame with the game's script sprite call. Nothing is laid over
//! the game from outside, so frame generation sees it as any other game UI.

use std::ffi::CString;
use std::sync::atomic::{AtomicU32, Ordering};
use std::time::{Duration, Instant};

use crate::Host;

/// Every painting is given to the game under a name never used before. A picture given again under its own name can go
/// on showing its old painting for a while (the game keeps what it resolved the name to), and a picture drawn in a new
/// place of the screen can show what was drawn there before: either way an older page under the new one. Under a
/// fresh name the game has nothing old to show. The pictures left behind are given back to VISE once the game stops
/// holding them (VISE's table of pictures is shared by every mod).
static PAINTED: AtomicU32 = AtomicU32::new(0);
/// Most pictures of one kind held at once: the one drawn from, and those still to be given back.
const MOST: usize = 4;
/// A picture no longer drawn from is given back after this long; one the game still holds, later.
const RELEASE_AFTER: Duration = Duration::from_millis(400);
/// The pictures to give back are looked at this often.
const TIDY_EVERY: Duration = Duration::from_millis(250);

/// A picture the game holds: its key at VISE and its name's hash, as the sprite call takes them.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Picture {
    key: u64,
    name: u32,
}

struct Held {
    picture: Picture,
    drawn: Option<Instant>,
    /// Given back as far as the panel is concerned (VISE may still be asked again): never drawn from.
    gone: bool,
}

/// The pictures of one kind (the page, the songs, the pieces): the latest is the one drawn from.
pub struct Pictures {
    host: Host,
    name: &'static str,
    held: Vec<Held>,
    looked: Option<Instant>,
}

impl Pictures {
    pub fn new(host: Host, name: &'static str) -> Pictures {
        Pictures { host, name, held: Vec::new(), looked: None }
    }

    /// Gives the game a new painting, the one to draw from now on. False: not taken now (offered again later); what
    /// is drawn stays good to draw.
    pub fn set(&mut self, width: u32, height: u32, pixels: &[u8]) -> bool {
        if pixels.len() != width as usize * height as usize * 4 {
            return false;
        }
        self.give_back(Instant::now());
        if self.held.len() >= MOST {
            return false;
        }
        let number = PAINTED.fetch_add(1, Ordering::Relaxed) + 1;
        let name = format!("{}_{number}", self.name);
        let Ok(text) = CString::new(name.as_str()) else {
            return false;
        };
        let key = (self.host.picture)(self.host.ctx, text.as_ptr(), width, height, pixels.as_ptr(), pixels.len());
        if key == 0 {
            return false;
        }
        self.held.push(Held { picture: Picture { key, name: name_hash(&name) }, drawn: None, gone: false });
        true
    }

    /// The picture to draw from in this frame.
    pub fn current(&mut self) -> Option<Picture> {
        let latest = self.held.last_mut().filter(|held| !held.gone)?;
        latest.drawn = Some(Instant::now());
        Some(latest.picture)
    }

    /// Each frame: the pictures no longer drawn from are given back.
    pub fn tidy(&mut self) {
        let now = Instant::now();
        if self.looked.is_some_and(|at| now.duration_since(at) < TIDY_EVERY) {
            return;
        }
        self.looked = Some(now);
        self.give_back(now);
    }

    /// Nothing is drawn for a good while: every picture is given back (the ones the game still holds, later).
    pub fn rest(&mut self) {
        self.held.iter_mut().for_each(|held| held.gone = true);
        self.give_back(Instant::now());
    }

    fn give_back(&mut self, now: Instant) {
        let last = self.held.len().saturating_sub(1);
        let host = self.host;
        let mut at = 0;
        self.held.retain(|held| {
            let spare = held.gone || at != last;
            at += 1;
            let rested = held.drawn.is_none_or(|drawn| now.duration_since(drawn) >= RELEASE_AFTER);
            !(spare && rested && (host.release)(host.ctx, held.picture.key))
        });
    }
}

impl Drop for Pictures {
    fn drop(&mut self) {
        for held in &self.held {
            (self.host.release)(self.host.ctx, held.picture.key);
        }
    }
}

/// Draws the part `uv` (left, top, right, bottom, 0 to 1) of `picture` in `area` (left, top, width, height, as parts of
/// the screen), tinted with `color`. For this frame only.
pub fn draw(host: &Host, picture: Picture, [x, y, w, h]: [f32; 4], color: [u8; 4], uv: [f32; 4]) {
    let real = |value: f32| u64::from(value.to_bits());
    let [r, g, b, a] = color.map(u64::from);
    let cells = [
        picture.key,
        u64::from(picture.name),
        real(x + w / 2.0),
        real(y + h / 2.0),
        real(w),
        real(h),
        real(0.0),
        r,
        g,
        b,
        a,
        real(uv[0]),
        real(uv[1]),
        real(uv[2]),
        real(uv[3]),
    ];
    (host.sprite)(host.ctx, cells.as_ptr(), cells.len() as i32);
}

/// The game's hash of a name.
fn name_hash(name: &str) -> u32 {
    let mut hash = 0u32;
    for byte in name.bytes() {
        hash = hash.wrapping_add(u32::from(byte.to_ascii_lowercase()));
        hash = hash.wrapping_add(hash << 10);
        hash ^= hash >> 6;
    }
    hash = hash.wrapping_add(hash << 3);
    hash ^= hash >> 11;
    hash.wrapping_add(hash << 15)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::cell::RefCell;
    use std::ffi::{c_char, c_void};
    use std::collections::HashSet;

    thread_local! {
        static LIVE: RefCell<HashSet<u64>> = RefCell::new(HashSet::new());
        static BUSY: RefCell<HashSet<u64>> = RefCell::new(HashSet::new());
        static NAMES: RefCell<Vec<String>> = const { RefCell::new(Vec::new()) };
    }

    extern "C" fn picture(_: *mut c_void, name: *const c_char, _: u32, _: u32, _: *const u8, _: usize) -> u64 {
        let name = unsafe { std::ffi::CStr::from_ptr(name) }.to_string_lossy().into_owned();
        let key = u64::from(name_hash(&name)) | 1 << 40;
        NAMES.with(|names| names.borrow_mut().push(name));
        LIVE.with(|live| live.borrow_mut().insert(key));
        key
    }
    extern "C" fn sprite(_: *mut c_void, _: *const u64, _: i32) {}
    extern "C" fn log(_: *mut c_void, _: *const c_char) {}
    extern "C" fn release(_: *mut c_void, key: u64) -> bool {
        !BUSY.with(|busy| busy.borrow().contains(&key)) && LIVE.with(|live| live.borrow_mut().remove(&key))
    }

    fn host() -> Host {
        Host { ctx: std::ptr::null_mut(), picture, sprite, log, release }
    }

    #[test]
    fn every_painting_has_a_name_of_its_own_and_the_ones_left_behind_are_given_back() {
        let mut pictures = Pictures::new(host(), "test_page");
        let pixels = [0u8; 16];
        assert!(pictures.set(2, 2, &pixels));
        let first = pictures.current().unwrap();
        assert!(pictures.set(2, 2, &pixels));
        let second = pictures.current().unwrap();
        assert_ne!(first, second);
        // The first was drawn a moment ago: kept until the game is done with it, then given back.
        pictures.give_back(Instant::now());
        assert!(LIVE.with(|live| live.borrow().contains(&first.key)));
        pictures.give_back(Instant::now() + RELEASE_AFTER);
        assert!(LIVE.with(|live| !live.borrow().contains(&first.key) && live.borrow().contains(&second.key)));
        // One the game still holds is asked for again later; with as many held as may be, a painting waits.
        BUSY.with(|busy| busy.borrow_mut().insert(second.key));
        for _ in 0..MOST - 1 {
            assert!(pictures.set(2, 2, &pixels));
            pictures.current();
        }
        assert!(!pictures.set(2, 2, &pixels));
        // Resting gives back all, the one drawn from too: nothing is drawn after it.
        BUSY.with(|busy| busy.borrow_mut().clear());
        pictures.rest();
        assert!(pictures.current().is_none());
        pictures.give_back(Instant::now() + RELEASE_AFTER);
        assert!(pictures.held.is_empty());
        let names = NAMES.with(|names| names.borrow().clone());
        assert_eq!(names.iter().collect::<HashSet<_>>().len(), names.len(), "never the same name twice");
    }
}
