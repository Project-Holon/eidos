//! A game's logo for any ground.
//!
//! The cartridge draws its logo with whole dots whose outline is already
//! mixed with its own title's ground (black or white), which shows as a
//! fringe on any other. `logo_edge.txt` says for each logo how much of an
//! outline dot is logo and where its colour comes from; every colour is the
//! player's own picture's. The drawing and the numbers are the game's own
//! (engine/ui/title/logo_edge.c, which says how the numbers are read). The
//! result has 3 x 3 dots for each of the cartridge's.
//!
//! A line of `logo_edge.txt`: cartridge, the picture's key, its ground, the
//! outline's numbers, the exact part's (`-`: none).

use nds::image::Rgba;

const SUB: usize = 3;
/// Dots round the logo that get a part of its outline.
const EDGE: usize = 3;
/// Dots round the logo that the filters look at.
const PAD: usize = 6;

const CLEAR: u8 = 25;
const LINE: u8 = 26;
const PLATE: u8 = 27;
const FILL: u8 = 28;

const NONE: u8 = 0;
const RIM: u8 = 1;
const OWN: u8 = 3;
const OWN_FAR: u8 = 4;

#[derive(Clone, Default)]
struct Dot {
    own: [u8; 3],
    there: bool,
    /// Of 255 how much is logo.
    part: u8,
    kind: u8,
    way: u8,
    /// How many dots from the outside.
    deep: u8,
    exact: u8,
    have: u8,
    rgb: [f32; 3],
}

impl Dot {
    fn most(&self) -> u8 {
        self.own.into_iter().max().unwrap_or(0)
    }
    fn dark(&self) -> bool {
        self.most() < 118
    }
}

struct Edge {
    dot: Vec<Dot>,
    w: usize,
    h: usize,
    ground: u8,
}

/// The picture's own number: a changed logo has another, and no outline.
fn key(img: &Rgba) -> u32 {
    let mut h = 2166136261u32;
    for q in img.pixels.chunks_exact(4) {
        let five = |c: u8| (c as u32 * 31 + 127) / 255;
        let v = if q[3] != 0 { 0x8000 | five(q[0]) | five(q[1]) << 5 | five(q[2]) << 10 } else { 0 };
        h = (h ^ (v & 0xFF)).wrapping_mul(16777619);
        h = (h ^ (v >> 8)).wrapping_mul(16777619);
    }
    h
}

/// The logo with a clean outline, cut to its size; none for a picture
/// without numbers.
pub fn clean(img: &Rgba) -> Option<Rgba> {
    let k = format!("{:08X}", key(img));
    let mut line = include_str!("logo_edge.txt").lines().map(|l| l.split(' ')).find(|l| l.clone().nth(1) == Some(&k))?.skip(2);
    let ground = line.next()?.parse().ok()?;
    let (outline, exact) = (line.next()?, line.next()?);
    let (x0, y0, x1, y1) = bounds(img)?;
    Some(draw(img, (x0, y0, x1, y1), outline, exact, ground))
}

fn bounds(img: &Rgba) -> Option<(usize, usize, usize, usize)> {
    let mut b = (img.width, img.height, 0, 0);
    for (i, q) in img.pixels.chunks_exact(4).enumerate() {
        if q[3] != 0 {
            let (x, y) = (i % img.width, i / img.width);
            b = (b.0.min(x), b.1.min(y), b.2.max(x + 1), b.3.max(y + 1));
        }
    }
    (b.0 < b.2).then_some(b)
}

fn number(c: u8) -> Option<u8> {
    match c {
        b'0'..=b'9' => Some(c - b'0'),
        b'A'..=b'Z' => Some(c - b'A' + 10),
        _ => b"!#$%&'()+,-./:;<=>@[]^_`{|}~".iter().position(|&m| m == c).map(|i| i as u8 + 36),
    }
}

fn weights<const N: usize>(i: usize, of: impl Fn(f32) -> f32) -> [f32; N] {
    let mid = (i as f32 + 0.5) / SUB as f32 - 0.5;
    std::array::from_fn(|j| of((j as f32 - (N / 2) as f32 - mid).abs()))
}

struct Filter {
    cubic: [[f32; 5]; SUB],
    line: [[f32; 3]; SUB],
    soft: [[f32; 7]; SUB],
}

fn filters() -> Filter {
    Filter {
        cubic: std::array::from_fn(|i| {
            weights(i, |t| match t {
                t if t < 1.0 => (1.5 * t - 2.5) * t * t + 1.0,
                t if t < 2.0 => ((-0.5 * t + 2.5) * t - 4.0) * t + 2.0,
                _ => 0.0,
            })
        }),
        line: std::array::from_fn(|i| weights(i, |t| (1.0 - t).max(0.0))),
        soft: std::array::from_fn(|i| {
            let w: [f32; 7] = std::array::from_fn(|j| {
                (0..SUB)
                    .map(|k| {
                        let t = ((j as i32 - 3) * SUB as i32 + k as i32 - i as i32) as f32 / (SUB as f32 * 0.75);
                        (-0.5 * t * t).exp()
                    })
                    .sum()
            });
            let all: f32 = w.iter().sum();
            w.map(|v| v / all)
        }),
    }
}

impl Edge {
    fn at(&self, x: usize, y: usize, dx: i32, dy: i32) -> &Dot {
        &self.dot[(y as i32 + dy) as usize * self.w + (x as i32 + dx) as usize]
    }

    /// The dots of the result, in this frame.
    fn inner(&self) -> impl Iterator<Item = (usize, usize)> {
        let (a, r, b) = (PAD - EDGE, self.w - PAD + EDGE, self.h - PAD + EDGE);
        (a..b).flat_map(move |y| (a..r).map(move |x| (x, y)))
    }

    fn read_numbers(&mut self, s: &str, exact: bool) {
        let (w, h) = (self.w - 2 * PAD + 2 * EDGE, self.h - 2 * PAD + 2 * EDGE);
        let s = s.as_bytes();
        let (mut p, mut i) = (0, 0);
        while p < s.len() && i < w * h {
            let Some(part) = number(s[p]) else {
                i += if s[p] == b'*' { 200 } else { (s[p] - b'a') as usize + 1 };
                p += 1;
                continue;
            };
            let Some(second) = s.get(p + 1).and_then(|&c| number(c)) else {
                return;
            };
            let d = &mut self.dot[(i / w + PAD - EDGE) * self.w + i % w + PAD - EDGE];
            let part = ((part as u32 * 255 + 31) / 63) as u8;
            if exact {
                (d.exact, d.way) = (part, second);
            } else {
                (d.part, d.kind) = (part, second);
            }
            p += 2;
            i += 1;
        }
    }

    /// The colour of an outline dot.
    fn outline_colour(&self, x: usize, y: usize) -> [f32; 3] {
        let d = self.at(x, y, 0, 0);
        let own = d.own.map(f32::from);
        match d.kind {
            k if k < CLEAR => self.at(x, y, k as i32 % 5 - 2, k as i32 / 5 - 2).own.map(f32::from),
            // the ground taken out of it
            CLEAR if d.part == 0 => [0.0; 3],
            CLEAR => {
                let a = d.part as f32 / 255.0;
                own.map(|c| ((c - (1.0 - a) * self.ground as f32) / a.max(0.05)).clamp(0.0, 255.0))
            }
            // the line that closes the drawing gets one even colour
            LINE if d.dark() => {
                let (mut sum, mut n) = ([0.0; 3], 0.0f32);
                for (dx, dy) in (-3..=3).flat_map(|dy| (-3..=3).map(move |dx| (dx, dy))) {
                    let q = self.at(x, y, dx, dy);
                    if q.there && q.deep == d.deep && q.dark() {
                        (0..3).for_each(|i| sum[i] += q.own[i] as f32);
                        n += 1.0;
                    }
                }
                if n > 0.0 { sum.map(|c| c / n) } else { own }
            }
            PLATE => [if self.ground != 0 { 60.0 } else { 235.0 }; 3],
            // a small gap between two parts of the drawing
            FILL if d.most() >= 235 => [222.0, 205.0, 196.0],
            _ => own,
        }
    }

    /// The nearest full dot's colour goes under the outline, up to four dots
    /// far.
    fn spread(&mut self) {
        for turn in 1..=4u8 {
            for (x, y) in self.inner().collect::<Vec<_>>() {
                if self.at(x, y, 0, 0).have != 0 {
                    continue;
                }
                let (mut sum, mut n) = ([0.0f32; 3], 0.0);
                for (dx, dy) in [(0, 1), (1, 0), (0, -1), (-1, 0)] {
                    let q = self.at(x, y, dx, dy);
                    if q.have != 0 && q.have <= turn {
                        (0..3).for_each(|i| sum[i] += q.rgb[i]);
                        n += 1.0;
                    }
                }
                if n > 0.0 {
                    let d = &mut self.dot[y * self.w + x];
                    for i in 0..3 {
                        d.rgb[i] = if d.part > 76 { 0.5 * d.rgb[i] + 0.5 * sum[i] / n } else { sum[i] / n };
                    }
                    d.have = turn + 1;
                }
            }
        }
    }

    fn prepare(&mut self) {
        for turn in 0..3u8 {
            for y in 1..self.h - 1 {
                for x in 1..self.w - 1 {
                    let near = [(-1, 0), (1, 0), (0, -1), (0, 1)].map(|(dx, dy)| self.at(x, y, dx, dy).deep);
                    let d = &mut self.dot[y * self.w + x];
                    if d.there && d.deep == 9 && near.into_iter().min() == Some(turn) {
                        d.deep = turn + 1;
                    }
                }
            }
        }
        for (x, y) in self.inner().collect::<Vec<_>>() {
            let rgb = self.outline_colour(x, y);
            let d = &mut self.dot[y * self.w + x];
            (d.rgb, d.have) = (rgb, (d.part >= 230) as u8);
        }
        self.spread();
    }

    /// How much of a third of dot (x, y) is logo.
    fn strength(&self, wx: &[f32], wy: &[f32], x: usize, y: usize) -> f32 {
        let reach = (wx.len() / 2) as i32;
        let row = |dy: i32| -> f32 {
            (-reach..=reach).map(|dx| wx[(dx + reach) as usize] * self.at(x, y, dx, dy).part as f32).sum()
        };
        (-reach..=reach).map(|dy| wy[(dy + reach) as usize] * row(dy).clamp(0.0, 255.0)).sum::<f32>() / 255.0
    }

    /// The part both versions draw alike: strength and colour are known.
    fn exact_third(&self, wx: &[f32; 3], wy: &[f32; 3], x: usize, y: usize) -> [u8; 4] {
        let (mut a, mut c) = (0.0f32, 0.0f32);
        for (dx, dy) in (-1..=1).flat_map(|dy| (-1..=1).map(move |dx| (dx, dy))) {
            let d = self.at(x, y, dx, dy);
            let w = wx[(dx + 1) as usize] * wy[(dy + 1) as usize];
            let plain = d.there && (d.way == NONE || d.way == OWN_FAR);
            let grey = d.own.iter().map(|&c| c as f32).sum::<f32>() / 3.0;
            a += w * if plain { 255.0 } else { d.exact as f32 };
            c += w * if plain { 40.0 } else { grey.min(d.exact as f32) };
        }
        let v = ((255.0 * c / a.max(5.0)).clamp(0.0, 255.0) + 0.5) as u8;
        [v, v, v, (a.clamp(0.0, 255.0) + 0.5) as u8]
    }

    fn third(&self, f: &Filter, x: usize, y: usize, i: usize, j: usize) -> [u8; 4] {
        let d = self.at(x, y, 0, 0);
        if d.kind == PLATE {
            let v = d.rgb[0] as u8;
            return [v, v, v, d.part];
        }
        if d.way == RIM {
            return self.exact_third(&f.line[i], &f.line[j], x, y);
        }
        if d.way >= OWN {
            return [d.own[0], d.own[1], d.own[2], 255];
        }
        let near = |r: i32| (-r..=r).flat_map(move |dy| (-r..=r).map(move |dx| (dx, dy)));
        let whole = near(1).all(|(dx, dy)| self.at(x, y, dx, dy).part >= 253);
        let s = if whole {
            1.0
        } else if near(2).any(|(dx, dy)| self.at(x, y, dx, dy).kind == LINE) {
            (self.strength(&f.soft[i], &f.soft[j], x, y) - 0.44) * 3.2 + 0.5
        } else {
            (self.strength(&f.cubic[i], &f.cubic[j], x, y) - 0.5) * 1.9 + 0.5
        };
        let [r, g, b] = d.rgb.map(|c| (c + 0.5) as u8);
        [r, g, b, (s.clamp(0.0, 1.0) * 255.0 + 0.5) as u8]
    }
}

fn draw(img: &Rgba, (x0, y0, x1, y1): (usize, usize, usize, usize), outline: &str, exact: &str, ground: u8) -> Rgba {
    let (w, h) = (x1 - x0 + 2 * PAD, y1 - y0 + 2 * PAD);
    let mut e = Edge { dot: vec![Dot { own: [ground; 3], kind: 12, ..Dot::default() }; w * h], w, h, ground };
    for y in y0..y1 {
        for x in x0..x1 {
            let q = &img.pixels[(y * img.width + x) * 4..][..4];
            if q[3] != 0 {
                let d = &mut e.dot[(y - y0 + PAD) * w + x - x0 + PAD];
                d.own.copy_from_slice(&q[..3]);
                (d.there, d.part, d.deep) = (true, 255, 9);
            }
        }
    }
    e.read_numbers(outline, false);
    if exact != "-" {
        e.read_numbers(exact, true);
    }
    e.prepare();
    let f = filters();
    let wide = (w - 2 * PAD + 2 * EDGE) * SUB;
    let mut out = Rgba { width: wide, height: (h - 2 * PAD + 2 * EDGE) * SUB, pixels: Vec::new() };
    out.pixels = vec![0; out.width * out.height * 4];
    for (x, y) in e.inner() {
        for (i, j) in (0..SUB).flat_map(|j| (0..SUB).map(move |i| (i, j))) {
            let at = (((y + EDGE - PAD) * SUB + j) * wide + (x + EDGE - PAD) * SUB + i) * 4;
            out.pixels[at..at + 4].copy_from_slice(&e.third(&f, x, y, i, j));
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn every_line_can_be_read() {
        let lines: Vec<Vec<&str>> = include_str!("logo_edge.txt").lines().map(|l| l.split(' ').collect()).collect();
        assert_eq!(lines.len(), 16);
        for l in lines {
            assert_eq!(l.len(), 5, "{}", l[0]);
            assert!(u32::from_str_radix(l[1], 16).is_ok() && matches!(l[2], "0" | "255"));
            assert!(l[3..].iter().all(|s| s.bytes().all(|c| c == b'*' || c.is_ascii_lowercase() || number(c).is_some())));
        }
    }

    #[test]
    fn another_picture_stays_as_it_is() {
        assert!(clean(&Rgba { width: 1, height: 1, pixels: vec![1, 2, 3, 255] }).is_none());
    }
}
