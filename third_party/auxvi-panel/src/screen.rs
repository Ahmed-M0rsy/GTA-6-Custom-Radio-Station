//! What the panel looks like: under the radio wheel, in the room the wheel leaves empty, with what is playing on its
//! left and the library on its right (Home: shelves of covers; a kind's covers in a grid; the songs of a source). It is
//! painted here into a picture and laid out as sprites; the game draws those itself.

use std::time::{Duration, Instant};

use crate::browse::{Browser, COLUMNS, Detail, GRID_ROWS, Kind, LIST_ROWS, Library, SHELF, Shelf, Song, Source, Stop, shelf_of};
use crate::covers::{Cover, Covers};
use crate::paint::{Canvas, Color, Face, Fonts, WHITE, clock};

/// The screen as it is laid out here; the game stretches it over its own.
pub const WIDTH: f32 = 1920.0;
pub const HEIGHT: f32 = 1080.0;

const GREY: Color = [179, 179, 179, 255];
const BLACK: Color = [0, 0, 0, 255];
const CHIP: Color = [48, 45, 58, 255];
const EDGE: Color = [62, 58, 74, 255];
const NO_COVER: Color = [44, 41, 54, 255];
const BAR: Color = [104, 100, 116, 255];
/// The panel itself, over the wheel's blurred world: the tone of the mod's own boxes.
const GROUND: Color = [20, 18, 28, 236];
/// What lies under the cover or row the listener is on.
const FOCUS: Color = [255, 255, 255, 40];

/// The panel on the screen, under the wheel's tiles and its lines of text.
const PANEL_AT: [f32; 2] = [180.0, 296.0];
const PANEL: [u32; 2] = [1560, 756];
/// What is playing, on the left: the block the listener can be on, and the cover in it.
const NOW: [i32; 4] = [16, 24, 348, 636];
const NOW_PAD: i32 = 16;
const NOW_COVER: u32 = 316;
const NOW_COVER_TOP: i32 = NOW[1] + 44;
const NOW_BAR: i32 = NOW_COVER_TOP + NOW_COVER as i32 + 136;
/// The volume bar, this far under the song's bar (under its time).
const VOLUME_BELOW: i32 = 48;
/// The library, on the right.
const LEFT: i32 = 388;
const RIGHT: i32 = 1544;
const TAB_TOP: i32 = 24;
const TAB_HEIGHT: i32 = 40;
const PAGE_TOP: i32 = 84;
const CARD: [i32; 2] = [220, 272];
const CARD_GAP: [i32; 2] = [14, 10];
const CARD_PAD: i32 = 10;
const COVER: u32 = 200;
const HEAD_COVER: u32 = 112;
const BUTTON: [i32; 2] = [150, 46];
const BUTTON_TOP: i32 = 34;
const LIST_TOP: i32 = 152;
const ROW: i32 = 68;
const THUMB: u32 = 48;
/// Home: a shelf's title, a cover of it with its two lines, the room under it.
const SHELF_HEAD: i32 = 42;
const SHELF_CARD: [i32; 2] = [184, 234];
const SHELF_COVER: u32 = 168;
const SHELF_PAD: i32 = 8;
const SHELF_UNDER: i32 = 12;
const HINTS_TOP: i32 = 672;
/// A page ends here; what goes on below thins out over the last of it.
const VIEW_BOTTOM: i32 = HINTS_TOP - 6;
const FADE: i32 = 56;
/// The tint behind the head of a page, of its first cover's colour.
const WASH: [i32; 4] = [376, 8, 1176, 250];
const WASH_ALPHA: u8 = 150;
/// The foot: the line of buttons, the small line under it, and whose library this is.
const FOOT_LEFT: f32 = 40.0;
const NOTE_BASE: f32 = (HINTS_TOP + 74) as f32;
const NOTE_SIZE: f32 = 14.0;
const CREDIT: [&str; 2] = ["Library by ", "AuxVI"];

/// The picture of small pieces the panel is put together with: a plain block, a rounded block and a rounded outline to
/// be stretched by their middles, the round play button, and the digits of the clock.
const PARTS: [u32; 2] = [256, 128];
const BLOCK: [f32; 4] = [4.0, 4.0, 24.0, 24.0];
const SLICE: f32 = 48.0;
const CORNER: f32 = 16.0;
const ROUND_AT: [f32; 2] = [48.0, 0.0];
const RING_AT: [f32; 2] = [112.0, 0.0];
const DISC_AT: [f32; 2] = [176.0, 8.0];
const DISC: f32 = 48.0;
const DIGITS_AT: [f32; 2] = [0.0, 64.0];
const DIGIT: [f32; 2] = [11.0, 26.0];
const DIGIT_LETTERS: &str = "0123456789:";

/// Covers arrive one by one: the panel is painted again for them this often at most.
const COVERS_EVERY: Duration = Duration::from_millis(250);

const PAGE: usize = 0;
const PIECES: usize = 1;
/// The songs of an opened source: a tall picture of many rows, of which the panel shows a part. Moving through the list
/// slides the part shown, smoothly, and paints nothing anew: only nearing the end of the rows it holds is it painted
/// again, further on (and the covers of the songs coming are asked for then, before they are in view).
const LIST: usize = 2;
/// (30 rows are 2040 pixels: VISE draws pictures of up to 2048 a side.)
const STRIP_ROWS: usize = 30;
/// Painted anew when the view, going that way, comes to fewer rows than this from the picture's end.
const STRIP_AHEAD: usize = 6;
/// Rows kept above the view when it is painted anew going down (and below going up): what the slide still passes.
const STRIP_BEHIND: usize = 4;
/// How quickly the list slides to where the listener is: the part left goes by e in this long.
const SLIDE: f32 = 0.055;

/// A picture the game is to hold. `version` goes up when it was painted anew.
pub struct Layer {
    pub canvas: Canvas,
    pub version: u32,
}

/// A part of a layer, drawn somewhere on the screen with a tint.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Sprite {
    pub layer: usize,
    /// Left, top, width, height on the 1920 x 1080 screen.
    pub area: [f32; 4],
    pub color: Color,
    /// Left, top, right, bottom of the part, 0 to 1.
    pub part: [f32; 4],
}

/// What the station plays.
#[derive(Debug, Clone, Default, PartialEq)]
pub struct Playing {
    pub title: String,
    pub by: String,
    /// The source it comes from, by name.
    pub from: String,
    pub song: String,
    pub cover: String,
    pub seconds: f64,
    pub length: f64,
    pub paused: bool,
    pub shuffle: bool,
    pub repeat: bool,
    /// The station's volume, 0 to 1; below 0 not shown.
    pub volume: f32,
}

impl Playing {
    fn is_empty(&self) -> bool {
        self.title.is_empty() && self.by.is_empty()
    }

    /// How it plays, in a word or two; nothing when it just plays.
    fn state(&self) -> String {
        [(self.paused, "Paused"), (self.shuffle, "Shuffle on"), (self.repeat, "Repeat on")].into_iter().filter(|(on, _)| *on).map(|(_, word)| word).collect::<Vec<_>>().join("  \u{2022}  ")
    }
}

/// What the listener holds, for the names of its buttons.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub enum Names {
    #[default]
    PlayStation,
    Xbox,
    Keyboard,
}

impl Names {
    /// By the header's `AUXVI_PLAYSTATION`, `AUXVI_XBOX` and `AUXVI_KEYBOARD`.
    pub fn of(number: i32) -> Names {
        match number {
            1 => Names::Xbox,
            2 => Names::Keyboard,
            _ => Names::PlayStation,
        }
    }
}

/// What the foot of the panel says.
#[derive(Debug, Clone, Default, PartialEq)]
pub struct Foot {
    /// The listener is in the panel; else the wheel is held open, and how to go in is said.
    pub inside: bool,
    /// B lowers the volume (as on the wheel) wherever the listener is but in a source's songs; held, it closes.
    pub quieter: bool,
    /// A source is open.
    pub in_source: bool,
    pub names: Names,
    /// What the wheel's own buttons do in this mod: the action, then the buttons.
    pub wheel: Vec<[String; 2]>,
    /// What was just done, said in place of the buttons for a moment.
    pub said: String,
}

pub struct Screen {
    fonts: Fonts,
    pub layers: [Layer; 3],
    /// The version of each layer the game holds now (set when it took a painting).
    pub given: [u32; 3],
    /// What the songs' picture was last painted for, and whether a cover in it was still on its way.
    list_for: String,
    list_waiting: bool,
    /// Whether a cover on the page was still on its way.
    page_waiting: bool,
    /// The paintings of the songs' picture of late: its version, the source, and the first row it holds.
    list_windows: Vec<(u32, String, usize)>,
    /// The browser's first row in view when the songs' picture was last looked at.
    list_last_first: usize,
    /// The first row in view, sliding to the browser's, and for which source; when the slide was last moved on.
    shown: f32,
    shown_source: String,
    slid_at: Instant,
    /// What the panel was last painted for.
    painted_for: String,
    covers_seen: u32,
    covers_at: Instant,
    /// The page's paintings of late: their version, the source open in them, and their page. What the game holds
    /// decides where the focus goes and whether the songs are drawn, so that nothing is laid over another page.
    page_paintings: Vec<(u32, Option<String>, Option<Kind>)>,
    /// What the latest painting of the page shows: each has pictures of its own at the game.
    pub page_view: String,
}

/// Who paints: the picture, the letters, the covers, and the listener's colour.
struct Brush<'a> {
    canvas: &'a mut Canvas,
    fonts: &'a mut Fonts,
    covers: &'a mut Covers,
    accent: Color,
    /// A cover painted was still on its way: painted again when covers come.
    waiting: bool,
}

impl Screen {
    /// None when the PC has no font we know.
    pub fn new() -> Option<Screen> {
        let mut fonts = Fonts::load()?;
        let mut pieces = Canvas::new(PARTS[0], PARTS[1]);
        paint_pieces(&mut pieces, &mut fonts);
        let page = Canvas { width: PANEL[0], height: PANEL[1], pixels: Vec::new() };
        let list = Canvas { width: (RIGHT - LEFT) as u32, height: STRIP_ROWS as u32 * ROW as u32, pixels: Vec::new() };
        Some(Screen {
            fonts,
            layers: [Layer { canvas: page, version: 0 }, Layer { canvas: pieces, version: 1 }, Layer { canvas: list, version: 0 }],
            given: [0; 3],
            list_for: String::new(),
            list_waiting: false,
            page_waiting: false,
            list_windows: Vec::new(),
            list_last_first: 0,
            shown: 0.0,
            shown_source: String::new(),
            slid_at: Instant::now(),
            painted_for: String::new(),
            covers_seen: 0,
            covers_at: Instant::now(),
            page_paintings: Vec::new(),
            page_view: String::new(),
        })
    }

    /// The panel is put away for a while: its page is let go and painted anew when it is next shown.
    pub fn rest(&mut self) {
        self.layers[PAGE].canvas.rest();
        self.layers[LIST].canvas.rest();
        self.painted_for.clear();
        self.list_for.clear();
        self.list_windows.clear();
        self.given = [0; 3];
    }

    /// The panel under the wheel, painted and drawn at once (the game taking every painting).
    #[cfg(test)]
    pub fn panel(&mut self, browser: &Browser, library: &Library, playing: &Playing, foot: &Foot, covers: &mut Covers, accent: Color) -> Vec<Sprite> {
        self.paint(browser, library, playing, foot, covers, accent);
        self.given = [self.layers[0].version, self.layers[1].version, self.layers[2].version];
        self.sprites(browser, library, playing, foot, accent)
    }

    /// The first row of the songs' picture the game holds now, if it holds one of this source.
    fn given_window(&self, source: &str) -> Option<usize> {
        self.list_windows.iter().find(|(version, of, _)| *version == self.given[LIST] && of == source).map(|(.., first)| *first)
    }

    /// Paints what changed: the page when what it shows changed, the songs' picture when the listener nears its end.
    /// Moving within what is in view paints nothing anew.
    pub fn paint(&mut self, browser: &Browser, library: &Library, playing: &Playing, foot: &Foot, covers: &mut Covers, accent: Color) {
        let shelves = if browser.page.is_none() { library.home() } else { Vec::new() };
        let cards = library.cards(browser.page);
        let (on_shelf, _) = shelf_of(&shelves, browser.at);
        let scroll = scrolled(&shelves, on_shelf);
        // In a source the page holds its head, not its songs: what is known of them is only counted.
        let view = match &browser.detail {
            Some(detail) => format!("{} {:?} {:?}", detail.source, library.songs(&detail.source).map(<[Song]>::len), library.source(&detail.source)),
            None if browser.page.is_none() => format!("home {scroll} {}", library.version),
            None => format!("{:?} {} {}", browser.page, browser.first_row, library.version),
        };
        let take = browser.take_word(playing.paused);
        let painted_for = format!("{view} {:?} {foot:?} {take} {} {accent:?}", (&playing.title, &playing.by, &playing.from, &playing.cover, playing.shuffle, playing.state()), browser.back_word());
        // Covers that arrived are painted now and then, not one by one, and only where one was missing.
        let arrived = covers.version != self.covers_seen && self.covers_at.elapsed() >= COVERS_EVERY;
        if arrived {
            (self.covers_seen, self.covers_at) = (covers.version, Instant::now());
        }
        if painted_for != self.painted_for || (arrived && self.page_waiting) {
            self.painted_for = painted_for;
            covers.begin_for(0);
            self.page_view = match &browser.detail {
                Some(detail) => format!("source {}", detail.source),
                None => format!("page {:?}", browser.page),
            };
            let Layer { canvas, version } = &mut self.layers[PAGE];
            canvas.clear();
            let mut brush = Brush { canvas, fonts: &mut self.fonts, covers, accent, waiting: false };
            brush.now(playing);
            match browser.detail.as_ref().and_then(|detail| Some((detail, library.source(&detail.source)?))) {
                Some((detail, source)) => brush.detail(detail, source, library, playing),
                None => {
                    let first = cards.get(if browser.page.is_none() { 0 } else { browser.first_row * COLUMNS }).or(cards.first());
                    if let Some(first) = first {
                        brush.wash(&library.sources[*first], if browser.page.is_none() { SHELF_COVER } else { COVER });
                    }
                    brush.tabs(&library.pages(), browser.page);
                    match browser.page {
                        _ if cards.is_empty() => brush.nothing(),
                        None => brush.home(&shelves, scroll, library),
                        Some(_) => brush.grid(browser.first_row, &cards, library),
                    }
                }
            }
            brush.foot(foot, take, browser.back_word());
            self.page_waiting = brush.waiting;
            *version += 1;
            self.page_paintings.push((*version, browser.detail.as_ref().map(|detail| detail.source.clone()), browser.page));
            if self.page_paintings.len() > 32 {
                self.page_paintings.remove(0);
            }
        }
        self.paint_list(browser, library, playing, covers, accent, arrived);
    }

    /// The songs' picture: painted anew for another source or list, for the song playing, for covers that came, and
    /// when the listener's view nears either end of the rows it holds (then from further on).
    fn paint_list(&mut self, browser: &Browser, library: &Library, playing: &Playing, covers: &mut Covers, accent: Color, arrived: bool) {
        let Some(detail) = &browser.detail else {
            return;
        };
        let Some(songs) = library.songs(&detail.source).filter(|songs| !songs.is_empty()) else {
            return;
        };
        let count = songs.len();
        let last_first = count.saturating_sub(STRIP_ROWS);
        let first = detail.first;
        // Only the end the view goes to is looked at: painted anew, the picture has few rows behind the view.
        let last = std::mem::replace(&mut self.list_last_first, first);
        let held = self.list_windows.last().filter(|(_, of, _)| *of == detail.source).map(|(.., at)| *at);
        let window = match held {
            Some(at) if first < at || first + LIST_ROWS > at + STRIP_ROWS => first.saturating_sub(STRIP_BEHIND).min(last_first),
            Some(at) if first > last && first + LIST_ROWS + STRIP_AHEAD > at + STRIP_ROWS && at < last_first => first.saturating_sub(STRIP_BEHIND).min(last_first),
            Some(at) if first < last && first < at + STRIP_AHEAD && at > 0 => (first + LIST_ROWS + STRIP_BEHIND).saturating_sub(STRIP_ROWS).min(last_first),
            Some(at) => at,
            None => first.saturating_sub(STRIP_BEHIND).min(last_first),
        };
        let moved = held != Some(window);
        let list_for = format!("{} {window} {} {} {accent:?}", detail.source, library.songs_version(), playing.song);
        if list_for == self.list_for && !(arrived && self.list_waiting) {
            return;
        }
        self.list_for = list_for;
        // The covers of rows gone by need not come now: those of the rows coming do (and the page's still do).
        if moved { covers.begin_for(1) } else { covers.paint_for(1) }
        let Layer { canvas, version } = &mut self.layers[LIST];
        canvas.clear();
        let mut brush = Brush { canvas, fonts: &mut self.fonts, covers, accent, waiting: false };
        brush.rows(&songs[window..(window + STRIP_ROWS).min(count)], playing);
        self.list_waiting = brush.waiting;
        *version += 1;
        self.list_windows.push((*version, detail.source.clone(), window));
        if self.list_windows.len() > 8 {
            self.list_windows.remove(0);
        }
    }

    /// The sprites of this frame, of the paintings the game holds.
    pub fn sprites(&mut self, browser: &Browser, library: &Library, playing: &Playing, foot: &Foot, accent: Color) -> Vec<Sprite> {
        let shelves = if browser.page.is_none() { library.home() } else { Vec::new() };
        let (on_shelf, on_slot) = shelf_of(&shelves, browser.at);
        let scroll = scrolled(&shelves, on_shelf);
        let now = Instant::now();
        let elapsed = now.duration_since(self.slid_at).as_secs_f32().min(0.25);
        self.slid_at = now;
        // The page the game shows now: the source open in it and its page (as the browser has them, if not known).
        // (Not known: nothing is laid over it.)
        let drawn = self.page_paintings.iter().find(|(version, ..)| *version == self.given[PAGE]);
        let known = drawn.is_some();
        let (drawn_source, drawn_page) = drawn.map_or((None, None), |(_, source, page)| (source.clone(), *page));
        let same_source = known && browser.detail.as_ref().is_some_and(|detail| drawn_source.as_deref() == Some(detail.source.as_str()));
        let same_page = known && browser.detail.is_none() && drawn_source.is_none() && drawn_page == browser.page;
        // The list slides to where the listener is; another source starts where it is.
        let shown = match browser.detail.as_ref().filter(|_| same_source) {
            Some(detail) => {
                let target = detail.first as f32;
                if self.shown_source != detail.source || (self.shown - target).abs() > 2.0 * STRIP_ROWS as f32 {
                    self.shown_source.clone_from(&detail.source);
                    self.shown = target;
                }
                self.shown += (target - self.shown) * (1.0 - (-elapsed / SLIDE).exp());
                if (target - self.shown).abs() < 0.01 {
                    self.shown = target;
                }
                // Only what the picture the game holds has can be shown.
                let window = self.given_window(&detail.source);
                let count = library.songs(&detail.source).map_or(0, <[Song]>::len);
                window.map(|at| {
                    let room = count.min(at + STRIP_ROWS).saturating_sub(at).saturating_sub(LIST_ROWS) as f32;
                    (at, self.shown.clamp(at as f32, at as f32 + room.max(0.0)), count)
                })
            }
            None => {
                self.shown_source.clear();
                None
            }
        };

        let on_screen = |[x, y, w, h]: [f32; 4]| [PANEL_AT[0] + x, PANEL_AT[1] + y, w, h];
        let whole = on_screen([0.0, 0.0, PANEL[0] as f32, PANEL[1] as f32]);
        let mut sprites = nine(ROUND_AT, whole, GROUND);
        let mut over = Vec::new();
        if foot.inside {
            match browser.stop() {
                Stop::Now => sprites.extend(nine(ROUND_AT, on_screen(NOW.map(|value| value as f32)), FOCUS)),
                Stop::Tab if known && drawn_source.is_none() => over.extend(nine(RING_AT, on_screen(grown(tab_rect(&mut self.fonts, &library.pages(), drawn_page), 5)), WHITE)),
                Stop::Button(button) if same_source => over.extend(nine(RING_AT, on_screen(grown(button_rect(button), 5)), WHITE)),
                Stop::Row(row) if same_source => {
                    let first = shown.map_or(browser.detail.as_ref().map_or(0.0, |detail| detail.first as f32), |(_, first, _)| first);
                    let [x, y, w, h] = row_at(row as f32 - first);
                    let (top, bottom) = (y.max(LIST_TOP as f32), (y + h).min((LIST_TOP + LIST_ROWS as i32 * ROW) as f32));
                    if bottom - top >= 8.0 {
                        sprites.extend(nine(ROUND_AT, on_screen([x, top, w, bottom - top]), FOCUS));
                    }
                }
                Stop::Card(at) if same_page => {
                    // At the foot of the cover: what A does here.
                    let ([x, y, w, h], pad, cover) = match browser.page {
                        None => (home_rect(&shelves, on_shelf, on_slot, scroll), SHELF_PAD as f32, SHELF_COVER as f32),
                        Some(_) => (card_rect(at - browser.first_row * COLUMNS), CARD_PAD as f32, COVER as f32),
                    };
                    sprites.extend(nine(ROUND_AT, on_screen([x, y, w, h]), FOCUS));
                    over.push(piece([DISC_AT[0], DISC_AT[1], DISC, DISC], on_screen([x + pad + cover - 52.0, y + pad + cover - 52.0, 44.0, 44.0]), accent));
                }
                // The painting of where the listener is has not reached the game yet: no focus on another page.
                _ => {}
            }
        }
        sprites.push(Sprite { layer: PAGE, area: whole, color: WHITE, part: [0.0, 0.0, 1.0, 1.0] });
        if let Some((at, first, count)) = shown {
            // The part of the songs' picture in view, and a bar at its right of where that is in the list.
            let height = STRIP_ROWS as f32 * ROW as f32;
            let view = (LIST_ROWS as i32 * ROW) as f32;
            let top = (first - at as f32) * ROW as f32 / height;
            sprites.push(Sprite { layer: LIST, area: on_screen([LEFT as f32, LIST_TOP as f32, (RIGHT - LEFT) as f32, view]), color: WHITE, part: [0.0, top, 1.0, top + view / height] });
            if count > LIST_ROWS {
                let track = view - 4.0;
                let thumb = (track * LIST_ROWS as f32 / count as f32).max(28.0);
                let along = (first / (count - LIST_ROWS) as f32).clamp(0.0, 1.0);
                sprites.push(piece(BLOCK, on_screen([(RIGHT + 5) as f32, LIST_TOP as f32, 3.0, track]), CHIP));
                sprites.push(piece(BLOCK, on_screen([(RIGHT + 5) as f32, LIST_TOP as f32 + (track - thumb) * along, 3.0, thumb]), GREY));
            }
        }
        sprites.extend(over);
        if !playing.is_empty() && playing.length > 0.0 {
            let [x, y, w, _] = on_screen([(NOW[0] + NOW_PAD) as f32, NOW_BAR as f32, NOW_COVER as f32, 0.0]);
            sprites.extend(progress(playing, [x, y, w], accent));
        }
        if playing.volume >= 0.0 {
            let [x, y, w, _] = on_screen([(NOW[0] + NOW_PAD) as f32, (NOW_BAR + VOLUME_BELOW) as f32, NOW_COVER as f32, 0.0]);
            sprites.extend(volume_bar(playing.volume, [x, y, w], accent));
        }
        sprites
    }
}

/// The bar of how far the song is, with its two clocks under its ends.
fn progress(playing: &Playing, [x, y, width]: [f32; 3], accent: Color) -> Vec<Sprite> {
    let done = (playing.seconds / playing.length).clamp(0.0, 1.0) as f32;
    let mut sprites = vec![piece(BLOCK, [x, y, width, 4.0], BAR), piece(BLOCK, [x, y, width * done, 4.0], accent)];
    sprites.extend(nine(ROUND_AT, [x + width * done - 6.0, y - 4.0, 12.0, 12.0], WHITE));
    let (elapsed, length) = (clock(playing.seconds.min(playing.length)), clock(playing.length));
    sprites.extend(digits(&elapsed, x, y + 12.0));
    sprites.extend(digits(&length, x + width - length.len() as f32 * DIGIT[0], y + 12.0));
    sprites
}

/// The volume under the song's time: the same bar as the song's (its width, its line, its knob), the level in the
/// listener's colour and the number at the right. A speaker sign stands at the left in place of a time.
fn volume_bar(level: f32, [x, y, width]: [f32; 3], accent: Color) -> Vec<Sprite> {
    let level = level.clamp(0.0, 1.0);
    let mut sprites = vec![piece(BLOCK, [x, y, width, 4.0], BAR), piece(BLOCK, [x, y, width * level, 4.0], accent)];
    sprites.extend(nine(ROUND_AT, [x + width * level - 6.0, y - 4.0, 12.0, 12.0], WHITE));
    let number = format!("{}", (level * 100.0).round() as i32);
    sprites.extend(digits(&number, x + width - number.len() as f32 * DIGIT[0], y + 12.0));
    // A small speaker: its box and its cone, then two lines of sound.
    sprites.push(piece(BLOCK, [x, y + 20.0, 5.0, 8.0], GREY));
    sprites.push(piece(BLOCK, [x + 5.0, y + 17.0, 4.0, 14.0], GREY));
    sprites.push(piece(BLOCK, [x + 12.0, y + 20.0, 2.0, 8.0], GREY));
    sprites.push(piece(BLOCK, [x + 16.0, y + 18.0, 2.0, 12.0], GREY));
    sprites
}

fn digits(text: &str, x: f32, y: f32) -> Vec<Sprite> {
    let cell = |letter| DIGIT_LETTERS.find(letter).map(|cell| [DIGITS_AT[0] + cell as f32 * DIGIT[0], DIGITS_AT[1], DIGIT[0], DIGIT[1]]);
    text.chars().enumerate().filter_map(|(at, letter)| Some(piece(cell(letter)?, [x + at as f32 * DIGIT[0], y, DIGIT[0], DIGIT[1]], GREY))).collect()
}

/// A part of the picture of pieces.
fn piece([x, y, w, h]: [f32; 4], area: [f32; 4], color: Color) -> Sprite {
    let [width, height] = PARTS.map(|side| side as f32);
    Sprite { layer: PIECES, area, color, part: [x / width, y / height, (x + w) / width, (y + h) / height] }
}

/// A rounded piece stretched over `area` by its middle, so that its corners keep their size.
fn nine(at: [f32; 2], [x, y, w, h]: [f32; 4], color: Color) -> Vec<Sprite> {
    let corner = CORNER.min(w / 2.0).min(h / 2.0);
    let from = [0.0, CORNER, SLICE - CORNER, SLICE];
    let (to_x, to_y) = ([0.0, corner, w - corner, w], [0.0, corner, h - corner, h]);
    // Half a pixel in from the piece's edges, so that its neighbours do not bleed in.
    let inset = |low: f32, high: f32| (low + 0.5, high - low - 1.0);
    let mut sprites = Vec::with_capacity(9);
    for row in 0..3 {
        for column in 0..3 {
            let area = [x + to_x[column], y + to_y[row], to_x[column + 1] - to_x[column], to_y[row + 1] - to_y[row]];
            if area[2] > 0.0 && area[3] > 0.0 {
                let ((left, wide), (top, tall)) = (inset(from[column], from[column + 1]), inset(from[row], from[row + 1]));
                sprites.push(piece([at[0] + left, at[1] + top, wide, tall], area, color));
            }
        }
    }
    sprites
}

fn grown([x, y, w, h]: [f32; 4], by: i32) -> [f32; 4] {
    let by = by as f32;
    [x - by, y - by, w + 2.0 * by, h + 2.0 * by]
}

fn paint_pieces(canvas: &mut Canvas, fonts: &mut Fonts) {
    canvas.fill([0, 0, 32, 32], WHITE);
    canvas.round([ROUND_AT[0] as i32, ROUND_AT[1] as i32, SLICE as i32, SLICE as i32], CORNER, WHITE);
    canvas.ring([RING_AT[0] as i32, RING_AT[1] as i32, SLICE as i32, SLICE as i32], CORNER, 3.0, WHITE);
    // White, to take the listener's colour as its tint; the sign stays black under any tint.
    canvas.circle(DISC_AT[0] + DISC / 2.0, DISC_AT[1] + DISC / 2.0, DISC / 2.0 - 0.5, WHITE);
    canvas.play_sign(DISC_AT[0] + DISC / 2.0 - 8.4, DISC_AT[1] + DISC / 2.0 - 10.0, 20.0, BLACK);
    for (at, letter) in DIGIT_LETTERS.chars().enumerate() {
        let middle = DIGITS_AT[0] + (at as f32 + 0.5) * DIGIT[0];
        canvas.text_mid(fonts, Face::Regular, 19.0, middle, DIGITS_AT[1] + 20.0, WHITE, &letter.to_string());
    }
}

/// Where the cover numbered `slot` of those in view is in the panel (0 is the top left one).
fn card_rect(slot: usize) -> [f32; 4] {
    let (column, row) = ((slot % COLUMNS) as i32, (slot / COLUMNS) as i32);
    [(LEFT + column * (CARD[0] + CARD_GAP[0])) as f32, (PAGE_TOP + row * (CARD[1] + CARD_GAP[1])) as f32, CARD[0] as f32, CARD[1] as f32]
}

const SHELF_STEP: i32 = SHELF_HEAD + SHELF_CARD[1] + SHELF_UNDER;

/// How far down Home is scrolled with the listener on the shelf numbered `on`: the one before it leads the view, so
/// that where they came from stays in sight.
fn scrolled(shelves: &[Shelf], on: usize) -> i32 {
    if shelves.len() <= 2 { 0 } else { on.saturating_sub(1) as i32 * SHELF_STEP }
}

/// Where the card numbered `slot` of the shelf numbered `shelf` of Home is in the panel.
fn home_rect(shelves: &[Shelf], shelf: usize, slot: usize, scroll: i32) -> [f32; 4] {
    debug_assert!(shelf < shelves.len());
    let top = PAGE_TOP + shelf as i32 * SHELF_STEP - scroll;
    let step = (RIGHT - LEFT - SHELF_CARD[0]) as f32 / (SHELF - 1) as f32;
    [LEFT as f32 + (slot as f32 * step).round(), (top + SHELF_HEAD) as f32, SHELF_CARD[0] as f32, SHELF_CARD[1] as f32]
}

#[cfg(test)]
fn row_rect(slot: usize) -> [f32; 4] {
    row_at(slot as f32)
}

/// A row that may be between two places, as the list slides.
fn row_at(slot: f32) -> [f32; 4] {
    [LEFT as f32, LIST_TOP as f32 + slot * ROW as f32, (RIGHT - LEFT) as f32, (ROW - 4) as f32]
}

fn page_name(page: Option<Kind>) -> &'static str {
    page.map_or("Home", Kind::name)
}

fn tab_rect(fonts: &mut Fonts, pages: &[Option<Kind>], page: Option<Kind>) -> [f32; 4] {
    let mut wide = |page: Option<Kind>| fonts.width(Face::Bold, 19.0, page_name(page)).round() + 44.0;
    let x: f32 = pages.iter().take_while(|other| **other != page).map(|other| wide(*other) + 10.0).sum();
    [LEFT as f32 + x, TAB_TOP as f32, wide(page), TAB_HEIGHT as f32]
}

/// Play (0) and Shuffle (1), at the right of what was opened.
fn button_rect(button: usize) -> [f32; 4] {
    [(RIGHT - (2 - button as i32) * BUTTON[0] - (1 - button as i32) * 14) as f32, BUTTON_TOP as f32, BUTTON[0] as f32, BUTTON[1] as f32]
}

fn rect(area: [f32; 4]) -> [i32; 4] {
    area.map(|value| value.round() as i32)
}

/// "12 songs", "1 song", or nothing while that is not known.
fn counted(count: u32) -> String {
    match count {
        0 => String::new(),
        1 => "1 song".into(),
        count => format!("{count} songs"),
    }
}

/// The colour a cover is of on the whole, made lively enough to tint a page with and never glaring.
fn tone(image: &Canvas) -> [u8; 3] {
    let mut sum = [0u64; 3];
    for pixel in image.pixels.as_chunks::<4>().0 {
        sum.iter_mut().zip(pixel).for_each(|(sum, channel)| *sum += u64::from(*channel));
    }
    let count = (image.pixels.len() as u64 / 4).max(1);
    let mean = sum.map(|sum| (sum / count) as f32);
    let grey = (mean[0] + mean[1] + mean[2]) / 3.0;
    let lively = mean.map(|channel| (grey + (channel - grey) * 1.5).max(0.0));
    let most = lively.iter().fold(1.0f32, |most, channel| most.max(*channel));
    let scale = (150.0 / most).clamp(0.5, 2.5);
    lively.map(|channel| (channel * scale).min(255.0) as u8)
}

/// A calm colour of its own for a name that has no picture: always the same one.
fn own_colour(name: &str) -> [u8; 3] {
    let hash = name.bytes().fold(2_166_136_261u32, |hash, byte| (hash ^ u32::from(byte)).wrapping_mul(16_777_619));
    let turn = (hash % 360) as f32 / 60.0;
    [5.0f32, 3.0, 1.0].map(|shift| {
        let k = (shift + turn) % 6.0;
        ((0.42 - 0.42 * 0.5 * k.min(4.0 - k).clamp(0.0, 1.0)) * 255.0) as u8
    })
}

/// The letters that stand for a name: the first of its first two words.
fn initials(name: &str) -> String {
    name.split(|letter: char| !letter.is_alphanumeric()).filter_map(|word| word.chars().next()).take(2).flat_map(char::to_uppercase).collect()
}

impl Brush<'_> {
    /// The cover called `key` as a square of `size`: a plain square until it has come, and for `name` that has none a
    /// square of its own colour with its letters.
    fn cover(&mut self, key: &str, name: &str, x: i32, y: i32, size: u32, radius: f32) {
        let side = size as i32;
        match self.covers.get(key, size) {
            Cover::Here(image) => self.canvas.image(&image, x, y, radius),
            Cover::Coming => {
                self.waiting = true;
                self.canvas.round([x, y, side, side], radius, NO_COVER);
            }
            Cover::None => {
                let [r, g, b] = own_colour(name);
                self.canvas.round([x, y, side, side], radius, [r, g, b, 255]);
                let letters = initials(name);
                let letters: String = if size < 64 { letters.chars().take(1).collect() } else { letters };
                let height = size as f32 * 0.38;
                self.canvas.text_mid(self.fonts, Face::Bold, height, (x + side / 2) as f32, (y + side / 2) as f32 + height * 0.36, [255, 255, 255, 215], &letters);
            }
        }
    }

    /// The tint behind the head of a page: the colour of a cover it shows, in the size it shows it.
    fn wash(&mut self, of: &Source, size: u32) {
        let colour = match self.covers.get(&of.cover, size) {
            Cover::Here(image) => tone(&image),
            Cover::None => own_colour(&of.name),
            Cover::Coming => [83, 80, 96],
        };
        self.canvas.wash(WASH, 12.0, colour, WASH_ALPHA);
    }

    /// What is playing: its cover, its name, who it is by, where it comes from, and whether it is paused. The bar of how
    /// far it is and the clocks are sprites laid over this.
    fn now(&mut self, playing: &Playing) {
        let (x, room) = (NOW[0] + NOW_PAD, NOW_COVER as f32);
        let (left, middle) = (x as f32, x as f32 + room / 2.0);
        let under = (NOW_COVER_TOP + NOW_COVER as i32) as f32;
        self.canvas.text(self.fonts, Face::Bold, 14.0, left, (NOW_COVER_TOP - 14) as f32, GREY, "NOW PLAYING");
        if playing.is_empty() {
            self.canvas.round([x, NOW_COVER_TOP, NOW_COVER as i32, NOW_COVER as i32], 10.0, NO_COVER);
            self.canvas.play_sign(middle - 30.0, (NOW_COVER_TOP + NOW_COVER as i32 / 2) as f32 - 36.0, 72.0, BAR);
            self.canvas.text(self.fonts, Face::Bold, 24.0, left, under + 40.0, WHITE, "Nothing is playing");
            self.canvas.text(self.fonts, Face::Regular, 18.0, left, under + 70.0, GREY, "Pick something on the right");
            return;
        }
        self.cover(&playing.cover, if playing.from.is_empty() { &playing.title } else { &playing.from }, x, NOW_COVER_TOP, NOW_COVER, 10.0);
        self.canvas.text_in(self.fonts, Face::Bold, 24.0, left, under + 40.0, room, WHITE, &playing.title);
        self.canvas.text_in(self.fonts, Face::Regular, 18.0, left, under + 70.0, room, WHITE, &playing.by);
        self.canvas.text_in(self.fonts, Face::Regular, 15.0, left, under + 98.0, room, GREY, &playing.from);
        // Under the song's time and the volume bar (sprites, drawn each frame).
        self.canvas.text_mid(self.fonts, Face::Bold, 15.0, middle, (NOW_BAR + 104) as f32, if playing.paused { WHITE } else { self.accent }, &playing.state());
    }

    /// The pages along the top: the one in view filled in the listener's colour with dark letters and a bar under it;
    /// the others only their names, dimmed, so which page is open can be told at a glance.
    fn tabs(&mut self, pages: &[Option<Kind>], chosen: Option<Kind>) {
        for page in pages {
            let area = tab_rect(self.fonts, pages, *page);
            let middle = area[0] + area[2] / 2.0;
            if *page == chosen {
                self.canvas.round(rect(area), TAB_HEIGHT as f32 / 2.0, self.accent);
                self.canvas.text_mid(self.fonts, Face::Bold, 19.0, middle, area[1] + 27.0, BLACK, page_name(*page));
                let bar = [area[0] + 14.0, area[1] + area[3] + 6.0, area[2] - 28.0, 4.0];
                self.canvas.round(rect(bar), 2.0, self.accent);
            } else {
                self.canvas.round(rect(area), TAB_HEIGHT as f32 / 2.0, CHIP);
                self.canvas.text_mid(self.fonts, Face::Regular, 19.0, middle, area[1] + 27.0, GREY, page_name(*page));
            }
        }
    }

    /// Said in the middle of the page when the station has no music of its own.
    fn nothing(&mut self) {
        let middle = (LEFT + RIGHT) as f32 / 2.0;
        self.canvas.text_mid(self.fonts, Face::Bold, 26.0, middle, 340.0, WHITE, "Your music goes here");
        self.canvas.text_mid(self.fonts, Face::Regular, 18.0, middle, 374.0, GREY, "Put songs in the music folder, or links in youtube.txt.");
    }

    fn card(&mut self, source: &Source, x: i32, y: i32, cover: u32, sizes: [f32; 2]) {
        let (left, under, room) = (x as f32, (y + cover as i32) as f32, cover as f32);
        self.cover(&source.cover, &source.name, x, y, cover, 7.0);
        self.canvas.text_in(self.fonts, Face::Bold, sizes[0], left, under + sizes[0] * 1.5, room, WHITE, &source.name);
        let about = [source.kind.one().to_string(), counted(source.count)].into_iter().filter(|part| !part.is_empty()).collect::<Vec<_>>().join(" \u{2022} ");
        self.canvas.text_in(self.fonts, Face::Regular, sizes[1], left, under + sizes[0] * 1.5 + sizes[1] * 1.45, room, GREY, &about);
    }

    /// Home: shelves of covers under their titles. `scroll` is how far down the page the view begins; a shelf that goes
    /// on below it thins out.
    fn home(&mut self, shelves: &[Shelf], scroll: i32, library: &Library) {
        for (number, shelf) in shelves.iter().enumerate() {
            let top = PAGE_TOP + number as i32 * SHELF_STEP - scroll;
            if !(PAGE_TOP..VIEW_BOTTOM).contains(&top) {
                continue;
            }
            self.canvas.text(self.fonts, Face::Bold, 24.0, LEFT as f32, (top + 30) as f32, WHITE, shelf.title);
            for (slot, card) in shelf.cards.iter().enumerate() {
                let [x, y, ..] = rect(home_rect(shelves, number, slot, scroll));
                self.card(&library.sources[*card], x + SHELF_PAD, y + SHELF_PAD, SHELF_COVER, [16.0, 14.0]);
            }
            if top + SHELF_STEP - SHELF_UNDER > VIEW_BOTTOM {
                self.canvas.fade([LEFT - 12, VIEW_BOTTOM - FADE, RIGHT - LEFT + 24, FADE]);
            }
        }
        self.canvas.erase([LEFT - 12, VIEW_BOTTOM, RIGHT - LEFT + 24, PANEL[1] as i32 - VIEW_BOTTOM]);
    }

    /// The covers of a kind, two rows of them.
    fn grid(&mut self, first_row: usize, cards: &[usize], library: &Library) {
        let (first, most) = (first_row * COLUMNS, GRID_ROWS * COLUMNS);
        if cards.len() > most {
            let words = format!("{} - {} of {}", first + 1, (first + most).min(cards.len()), cards.len());
            self.canvas.text_right(self.fonts, Face::Regular, 18.0, RIGHT as f32, (TAB_TOP + 27) as f32, GREY, &words);
        }
        for (slot, card) in cards.iter().skip(first).take(most).enumerate() {
            let [x, y, ..] = rect(card_rect(slot));
            self.card(&library.sources[*card], x + CARD_PAD, y + CARD_PAD, COVER, [18.0, 15.0]);
        }
    }

    /// A source, opened: its head with Play and Shuffle, and its songs.
    fn detail(&mut self, detail: &Detail, source: &Source, library: &Library, playing: &Playing) {
        self.wash(source, HEAD_COVER);
        let left = (LEFT + HEAD_COVER as i32 + 20) as f32;
        let play = rect(button_rect(0));
        let room = play[0] as f32 - 24.0 - left;
        self.cover(&source.cover, &source.name, LEFT, 24, HEAD_COVER, 8.0);
        let kind = if source.kind == Kind::Local { "MUSIC FOLDER".to_string() } else { format!("{} PLAYLIST", source.kind.name().to_uppercase()) };
        self.canvas.text(self.fonts, Face::Bold, 14.0, left, 46.0, GREY, &kind);
        let size = if self.fonts.width(Face::Bold, 38.0, &source.name) <= room { 38.0 } else { 28.0 };
        self.canvas.text_in(self.fonts, Face::Bold, size, left, 90.0, room, WHITE, &source.name);
        let songs = library.songs(&source.id);
        let count = songs.map_or(source.count, |songs| songs.len() as u32);
        self.canvas.text_in(self.fonts, Face::Regular, 18.0, left, 122.0, room, GREY, &counted(count));

        let (half, accent) = (BUTTON[1] as f32 / 2.0, self.accent);
        self.canvas.round(play, half, accent);
        self.canvas.play_sign(play[0] as f32 + 36.0, play[1] as f32 + 15.0, 16.0, BLACK);
        self.canvas.text(self.fonts, Face::Bold, 19.0, play[0] as f32 + 62.0, play[1] as f32 + 30.0, BLACK, "Play");
        let shuffle = rect(button_rect(1));
        self.canvas.round(shuffle, half, CHIP);
        // The shuffle of this source (each has its own), not of the one playing.
        let _ = playing;
        if source.shuffle {
            self.canvas.ring(shuffle, half, 2.0, accent);
        }
        let (ink, word) = if source.shuffle { (accent, "Shuffle on") } else { (WHITE, "Shuffle off") };
        self.canvas.text_mid(self.fonts, Face::Bold, 18.0, (shuffle[0] + BUTTON[0] / 2) as f32, shuffle[1] as f32 + 29.0, ink, word);

        let Some(songs) = songs.filter(|songs| !songs.is_empty()) else {
            let words = if songs.is_some() { "Nothing in here" } else { "Loading..." };
            return self.canvas.text_mid(self.fonts, Face::Regular, 22.0, (LEFT + RIGHT) as f32 / 2.0, (LIST_TOP + 120) as f32, GREY, words);
        };
        // The songs themselves are in a picture of their own (`rows`), slid as the listener moves.
        let _ = (detail, songs);
    }

    /// Songs one under the other from the top of the songs' picture, as many as it holds.
    fn rows(&mut self, songs: &[Song], playing: &Playing) {
        let accent = self.accent;
        for (slot, song) in songs.iter().take(STRIP_ROWS).enumerate() {
            let (x, y, w) = (0, slot as i32 * ROW, RIGHT - LEFT);
            let ink = if !song.id.is_empty() && song.id == playing.song { accent } else { WHITE };
            self.cover(&song.cover, &song.title, x + 12, y + 8, THUMB, 4.0);
            let mut right = (x + w - 20) as f32;
            if song.seconds > 0.0 {
                right = self.canvas.text_right(self.fonts, Face::Regular, 17.0, right, (y + 39) as f32, GREY, &clock(f64::from(song.seconds))) - 30.0;
            }
            let text = (x + 76) as f32;
            // A song nobody is known for has its name in the middle of the row.
            let base = if song.by.is_empty() { 38 } else { 28 };
            self.canvas.text_in(self.fonts, Face::Bold, 19.0, text, (y + base) as f32, right - text, ink, &song.title);
            self.canvas.text_in(self.fonts, Face::Regular, 15.0, text, (y + 51) as f32, right - text, GREY, &song.by);
        }
    }

    /// The foot of the panel. With the wheel held open: how to go in, and what the wheel's own buttons do. Inside: what
    /// the buttons do here, `take` and `back` being what A and B do where the listener is.
    fn foot(&mut self, foot: &Foot, take: &str, back: &str) {
        self.canvas.fill([24, HINTS_TOP, PANEL[0] as i32 - 48, 1], EDGE);
        let right = PANEL[0] as f32 - FOOT_LEFT;
        let name = self.canvas.text_right(self.fonts, Face::Bold, NOTE_SIZE, right, NOTE_BASE, WHITE, CREDIT[1]);
        let credit = self.canvas.text_right(self.fonts, Face::Regular, NOTE_SIZE, name, NOTE_BASE, GREY, CREDIT[0]);
        let note = match (foot.names, foot.inside) {
            (Names::Keyboard, true) => "Keep the wheel open while you browse. Close it and this goes away.",
            (Names::Keyboard, false) => "Keep the wheel open and press K to browse your music.",
            (_, true) => "Keep D-pad Left held while you browse. Let go of it and this goes away.",
            (_, false) => "Keep D-pad Left held and push the right stick down to browse your music.",
        };
        self.canvas.text_in(self.fonts, Face::Regular, NOTE_SIZE, FOOT_LEFT, NOTE_BASE, credit - 24.0 - FOOT_LEFT, GREY, note);
        if !foot.said.is_empty() {
            let said = self.fonts.fit(Face::Bold, 18.0, &foot.said, right - FOOT_LEFT);
            return self.canvas.text_mid(self.fonts, Face::Bold, 18.0, PANEL[0] as f32 / 2.0, (HINTS_TOP + 48) as f32, WHITE, &said);
        }
        let mut x = FOOT_LEFT;
        for (names, does) in entries(foot, take, back) {
            // One that does not fit any more is left out, and so are those after it.
            if x + self.entry_width(&names, &does) > right {
                break;
            }
            x = self.entry(x, &names, &does) + 30.0;
        }
    }

    fn entry_width(&mut self, names: &[String], does: &str) -> f32 {
        names.iter().map(|name| self.key_width(name) + 6.0).sum::<f32>() + 4.0 + self.fonts.width(Face::Bold, 17.0, does)
    }

    fn entry(&mut self, mut x: f32, names: &[String], does: &str) -> f32 {
        let (top, base) = ((HINTS_TOP + 28) as f32, (HINTS_TOP + 48) as f32);
        for name in names {
            self.key(name, x, top);
            x += self.key_width(name) + 6.0;
        }
        self.canvas.text(self.fonts, Face::Bold, 17.0, x + 4.0, base, WHITE, does)
    }

    fn key_width(&mut self, name: &str) -> f32 {
        match name {
            "A" | "B" | "X" | "Y" | "Cross" | "Circle" | "Square" | "Triangle" => 26.0,
            // A word between two buttons.
            "+" | "/" | "Hold" => self.fonts.width(Face::Regular, 16.0, name).round() + 2.0,
            _ => (self.fonts.width(Face::Bold, 15.0, name) + 16.0).round(),
        }
    }

    /// A button of the pad: a coloured disc with its letter, a PlayStation pad's sign, or a small plate with its name.
    fn key(&mut self, name: &str, x: f32, y: f32) {
        let (cx, cy) = (x + 13.0, y + 13.0);
        let letter = match name {
            "A" => Some([107, 190, 69, 255]),
            "B" => Some([228, 58, 47, 255]),
            "X" => Some([47, 127, 222, 255]),
            "Y" => Some([243, 183, 0, 255]),
            _ => None,
        };
        if let Some(colour) = letter {
            self.canvas.circle(cx, cy, 13.0, colour);
            return self.canvas.text_mid(self.fonts, Face::Bold, 17.0, cx, cy + 6.0, BLACK, name);
        }
        match name {
            "Cross" | "Circle" | "Square" | "Triangle" => {
                self.canvas.circle(cx, cy, 13.0, [230, 230, 230, 255]);
                self.sign(name, cx, cy);
            }
            "+" | "/" | "Hold" => {
                self.canvas.text(self.fonts, Face::Regular, 16.0, x, y + 20.0, GREY, name);
            }
            _ => {
                let wide = self.key_width(name);
                self.canvas.round([x as i32, y as i32, wide as i32, 26], 6.0, [230, 230, 230, 255]);
                self.canvas.text_mid(self.fonts, Face::Bold, 15.0, x + wide / 2.0, y + 19.0, BLACK, name);
            }
        }
    }

    /// A PlayStation pad's sign with its middle at `cx`, `cy`.
    fn sign(&mut self, name: &str, cx: f32, cy: f32) {
        let mut line = |from: [f32; 2], to: [f32; 2]| {
            for step in 0..=24 {
                let along = step as f32 / 24.0;
                self.canvas.circle(cx + from[0] + (to[0] - from[0]) * along, cy + from[1] + (to[1] - from[1]) * along, 1.1, BLACK);
            }
        };
        match name {
            "Cross" => {
                line([-5.0, -5.0], [5.0, 5.0]);
                line([-5.0, 5.0], [5.0, -5.0]);
            }
            "Triangle" => {
                line([0.0, -7.0], [6.4, 4.0]);
                line([6.4, 4.0], [-6.4, 4.0]);
                line([-6.4, 4.0], [0.0, -7.0]);
            }
            "Square" => self.canvas.ring([(cx - 6.0) as i32, (cy - 6.0) as i32, 12, 12], 1.5, 2.2, BLACK),
            _ => self.canvas.ring([(cx - 7.0) as i32, (cy - 7.0) as i32, 14, 14], 7.0, 2.2, BLACK),
        }
    }
}

/// The parts of the line of buttons: the buttons (and the words between them), then what they do.
fn entries(foot: &Foot, take: &str, back: &str) -> Vec<(Vec<String>, String)> {
    let part = |names: &[&str], does: &str| (names.iter().map(|name| name.to_string()).collect::<Vec<_>>(), does.to_string());
    let [a, b, x, y] = match foot.names {
        Names::Xbox => ["A", "B", "X", "Y"],
        Names::PlayStation => ["Cross", "Circle", "Square", "Triangle"],
        Names::Keyboard => ["Enter", "Backspace", "Space", "F"],
    };
    // The stick, down on it, and its ways as they stand after "Hold A +".
    let (stick, down, [left, right, up, lower]) = match foot.names {
        Names::Keyboard => ("I J K L", "K", ["J", "L", "I", "K"]),
        _ => ("R-stick", "R-stick \u{2193}", ["\u{2190}", "\u{2192}", "\u{2191}", "\u{2193}"]),
    };
    let _ = (x, y, left, right, up, lower);
    // Inside, the stick, A and B are the panel's; every other button does what the mod's controls say it does on the
    // wheel, so those are listed as the mod has them (the ones on A, B or the right stick can't be used in here).
    let mut entries = match foot.inside {
        // Out of a source B is the wheel's volume down, as the mod has it; held, it closes the library.
        true if foot.quieter && !foot.in_source => vec![part(&[stick], "Move"), part(&[a], take), part(&[b], "Volume down")],
        true => vec![part(&[stick], "Move"), part(&[a], take), part(&[b], back)],
        false => vec![part(&[down], "Browse")],
    };
    let taken = |buttons: &str| foot.inside && buttons.split(' ').any(|word| word == a || word == b || word.starts_with("R-stick") || word == "I" || word == "J" || word == "K" || word == "L");
    entries.extend(foot.wheel.iter().filter(|[_, buttons]| !taken(buttons)).map(|[does, buttons]| {
        // "RB + A" and "LB / RB" as their buttons, with the word between them.
        let mut names = Vec::new();
        for word in buttons.split(' ') {
            match (word, names.last_mut()) {
                ("+" | "/", _) => names.push(word.to_string()),
                (_, Some(last)) if last != "+" && last != "/" => {
                    last.push(' ');
                    last.push_str(word);
                }
                _ => names.push(word.to_string()),
            }
        }
        (names, does.clone())
    }));
    // Inside, the wheel's Y (volume up) comes right after A and B, so it is never the one left out for room.
    if foot.inside
        && let Some(at) = entries.iter().position(|(names, _)| names.len() == 1 && names[0] == y)
        && at > 3
    {
        let volume = entries.remove(at);
        entries.insert(3, volume);
    }
    entries
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::browse::tests::library;

    #[test]
    fn a_rounded_piece_keeps_its_corners_and_covers_the_whole_area() {
        let sprites = nine(ROUND_AT, [100.0, 200.0, 300.0, 80.0], WHITE);
        assert_eq!(sprites.len(), 9);
        assert_eq!([sprites[0].area, sprites[4].area, sprites[8].area], [[100.0, 200.0, 16.0, 16.0], [116.0, 216.0, 268.0, 48.0], [384.0, 264.0, 16.0, 16.0]]);
        assert_eq!(nine(ROUND_AT, [0.0, 0.0, 12.0, 12.0], WHITE).len(), 4);
    }

    #[test]
    fn everything_fits_in_the_panel_and_the_panel_on_the_screen() {
        let last = card_rect(GRID_ROWS * COLUMNS - 1);
        assert!(last[0] + last[2] <= RIGHT as f32 && last[1] + last[3] <= VIEW_BOTTOM as f32);
        let row = row_rect(LIST_ROWS - 1);
        assert!(row[1] + row[3] <= VIEW_BOTTOM as f32);
        assert!(button_rect(1)[0] + BUTTON[0] as f32 == RIGHT as f32 && button_rect(0)[0] + (BUTTON[0] as f32) < button_rect(1)[0]);
        assert!(NOW[1] + NOW[3] <= HINTS_TOP && NOW[0] + NOW[2] <= LEFT && NOW_BAR + 70 + 8 <= NOW[1] + NOW[3]);
        assert!(PANEL_AT[0] + PANEL[0] as f32 <= WIDTH && PANEL_AT[1] + PANEL[1] as f32 <= HEIGHT && NOTE_BASE + 6.0 <= PANEL[1] as f32);
        // Two shelves are whole on Home; of more, the one before the listener's leads and theirs is whole under it.
        let shelves = library(&[(Kind::Local, 9), (Kind::YouTube, 9), (Kind::Plex, 9), (Kind::Subsonic, 2)]).home();
        for on in 0..shelves.len() {
            let theirs = home_rect(&shelves, on, SHELF - 1, scrolled(&shelves, on));
            assert!(theirs[1] >= (PAGE_TOP + SHELF_HEAD) as f32 && theirs[1] + theirs[3] <= VIEW_BOTTOM as f32 && theirs[0] + theirs[2] <= RIGHT as f32);
        }
        assert_eq!((scrolled(&shelves[..2], 1), scrolled(&shelves, 1), scrolled(&shelves, 3)), (0, 0, 2 * SHELF_STEP));
        let mut fonts = Fonts::load().expect("a font");
        let pages: Vec<_> = std::iter::once(None).chain(crate::browse::KINDS.map(Some)).collect();
        let tab = tab_rect(&mut fonts, &pages, Some(Kind::Jellyfin));
        assert!(tab[0] + tab[2] <= RIGHT as f32 - 160.0);
    }

    #[test]
    fn the_foot_fits_with_every_kind_of_names_and_says_the_wheels_own_buttons() {
        let (mut fonts, mut covers, mut canvas) = (Fonts::load().expect("a font"), Covers::default(), Canvas::new(PANEL[0], PANEL[1]));
        let mut brush = Brush { canvas: &mut canvas, fonts: &mut fonts, covers: &mut covers, accent: WHITE, waiting: false };
        for names in [Names::Xbox, Names::PlayStation, Names::Keyboard] {
            for (take, back) in [("Play on", "Back"), ("Change", "Close")] {
                let foot = Foot { inside: true, names, ..Foot::default() };
                let wide: f32 = entries(&foot, take, back).iter().map(|(names, does)| brush.entry_width(names, does) + 30.0).sum();
                assert!(FOOT_LEFT + wide - 30.0 <= PANEL[0] as f32 - FOOT_LEFT, "{names:?} {wide}");
            }
        }
        let foot = Foot { wheel: vec![["Next song".into(), "D-pad Up / LB + A".into()]], ..Foot::default() };
        assert_eq!(entries(&foot, "", "")[1], (vec!["D-pad Up".into(), "/".into(), "LB".into(), "+".into(), "A".into()], "Next song".into()));
    }

    #[test]
    fn a_name_without_a_picture_has_a_colour_and_letters_of_its_own() {
        assert_eq!((initials("road trip 2"), initials("Synthwave"), initials("(deep) focus"), initials("")), ("RT".into(), "S".into(), "DF".into(), String::new()));
        let colours = ["Road Trip", "Focus", "Gym", "Late Night"].map(own_colour);
        assert!(colours.iter().all(|colour| colour.iter().all(|channel| (50..=110).contains(channel))), "{colours:?}");
        assert!(colours[0] != colours[1] && own_colour("Focus") == colours[1]);
        let red = Canvas { width: 2, height: 2, pixels: [200, 40, 40, 255].repeat(4) };
        let [r, g, b] = tone(&red);
        assert!((148..=150).contains(&r) && g == b && g < 12);
    }

    #[test]
    fn turning_shuffle_over_keeps_the_songs_covers() {
        let mut library = library(&[(Kind::YouTube, 1)]);
        let mut songs = crate::browse::tests::songs(12);
        songs.iter_mut().enumerate().for_each(|(at, song)| song.cover = format!("song{at}"));
        library.set_songs("YouTube0", 12, 0, songs);
        let (mut screen, mut covers) = (Screen::new().expect("a font"), Covers::default());
        let mut browser = Browser::default();
        browser.look();
        browser.step(crate::browse::Way::Down, &library);
        browser.take(&library);
        browser.step(crate::browse::Way::Right, &library);
        let foot = Foot { inside: true, names: Names::Xbox, ..Foot::default() };
        let playing = Playing::default();
        screen.panel(&browser, &library, &playing, &foot, &mut covers, WHITE);
        while let Some((key, size)) = covers.next() {
            covers.give(&key, size, Some(&vec![200u8; (size * size * 4) as usize]));
        }
        std::thread::sleep(COVERS_EVERY);
        screen.panel(&browser, &library, &playing, &foot, &mut covers, WHITE);
        let thumb = |screen: &Screen| {
            let canvas = &screen.layers[LIST].canvas;
            let at = ((8 + THUMB as usize / 2) * canvas.width as usize + 12 + THUMB as usize / 2) * 4;
            canvas.pixels[at..at + 4].to_vec()
        };
        assert_eq!(thumb(&screen), [200; 4], "the first song's cover is painted");
        let list = screen.layers[LIST].version;
        for shuffle in [true, false, true] {
            let mut sources = library.sources.clone();
            sources[0].shuffle = shuffle;
            library.set_sources(sources);
            screen.panel(&browser, &library, &playing, &foot, &mut covers, WHITE);
            assert!(library.songs("YouTube0").is_some(), "the songs are kept");
            assert_eq!(thumb(&screen), [200; 4], "the cover is still painted with shuffle {shuffle}");
            let again = covers.next();
            assert!(again.is_none(), "nothing is fetched again: {again:?}");
        }
        assert_eq!(screen.layers[LIST].version, list, "the songs are not painted anew for a setting");
    }

    #[test]
    fn going_down_a_long_list_slides_it_and_paints_it_anew_only_near_its_end() {
        let mut library = library(&[(Kind::Local, 1)]);
        library.set_songs("Local0", 200, 0, crate::browse::tests::songs(200));
        let (mut screen, mut covers) = (Screen::new().expect("a font"), Covers::default());
        let mut browser = Browser::default();
        browser.look();
        browser.step(crate::browse::Way::Down, &library);
        browser.take(&library);
        let foot = Foot { inside: true, names: Names::Xbox, ..Foot::default() };
        let playing = Playing::default();
        browser.step(crate::browse::Way::Down, &library);
        screen.panel(&browser, &library, &playing, &foot, &mut covers, WHITE);
        let (page, list) = (screen.layers[PAGE].version, screen.layers[LIST].version);
        for _ in 0..100 {
            browser.step(crate::browse::Way::Down, &library);
            let sprites = screen.panel(&browser, &library, &playing, &foot, &mut covers, WHITE);
            assert!(sprites.iter().any(|sprite| sprite.layer == LIST), "the songs are drawn");
            let window = screen.given_window("Local0").unwrap();
            let first = browser.detail.as_ref().unwrap().first;
            assert!(window <= first && first + LIST_ROWS <= window + STRIP_ROWS, "the view is in the picture");
        }
        assert_eq!(screen.layers[PAGE].version, page, "the page is not painted for moving");
        let paintings = screen.layers[LIST].version - list;
        assert!((4..=8).contains(&paintings), "the list was painted {paintings} times for 100 rows");
        // Back up a few rows: nothing is painted, then further up it is.
        let before = screen.layers[LIST].version;
        for _ in 0..3 {
            browser.step(crate::browse::Way::Up, &library);
            screen.panel(&browser, &library, &playing, &foot, &mut covers, WHITE);
        }
        assert_eq!(screen.layers[LIST].version, before);
    }

    #[test]
    fn moving_within_the_view_paints_nothing_anew_and_what_changes_does() {
        let mut library = library(&[(Kind::Local, 12), (Kind::YouTube, 3)]);
        library.set_songs("Local0", 30, 0, crate::browse::tests::songs(30));
        let (mut screen, mut covers) = (Screen::new().expect("a font"), Covers::default());
        let (mut browser, mut playing) = (Browser::default(), Playing { title: "Song".into(), length: 200.0, ..Playing::default() });
        browser.look();
        let foot = Foot { inside: true, names: Names::Xbox, ..Foot::default() };
        let accent = [253, 138, 180, 255];
        let mut paintings = |browser: &Browser, playing: &Playing| {
            let sprites = screen.panel(browser, &library, playing, &foot, &mut covers, accent);
            assert!(sprites.iter().all(|sprite| sprite.area[0] >= PANEL_AT[0] && sprite.area[1] >= PANEL_AT[1] && sprite.area[0] + sprite.area[2] <= PANEL_AT[0] + PANEL[0] as f32 && sprite.area[1] + sprite.area[3] <= PANEL_AT[1] + PANEL[1] as f32));
            (screen.layers[PAGE].version, sprites.len())
        };
        let (first, _) = paintings(&browser, &playing);
        playing.seconds = 12.0;
        assert_eq!(paintings(&browser, &playing).0, first, "the clock is no painting");
        browser.step(crate::browse::Way::Down, &library);
        let (second, _) = paintings(&browser, &playing);
        browser.step(crate::browse::Way::Right, &library);
        assert_eq!(paintings(&browser, &playing).0, second);
        playing.title = "Another".into();
        assert_eq!(paintings(&browser, &playing).0, second + 1);
        browser.take(&library);
        assert_eq!(paintings(&browser, &playing).0, second + 2);
    }
}
