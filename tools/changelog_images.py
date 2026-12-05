#!/usr/bin/env python3
"""A release's changelog section drawn as a few square images of one size,
for the Discord post (tools/discord_release.py), in the launcher's look:
morphe's colours, the striped backdrop, game windows with an outline and an
inner rim, small capital section labels, the "EIDOS" display title.

The page is HTML drawn by a headless Chrome (or Edge): the script lays the
notes into pages in the browser, reads how many it made, then takes the
picture and cuts it into one image a page.

    python tools/changelog_images.py 0.2.4 --out DIR [--theme day|night]
        [--design window|rows|bar] [--fonts DIR] [--label TEXT]

The theme follows the launcher: by default an even last version number
(0.2.4) is day (Reshiram's whites and reds), an odd one night (Zekrom's
black and blue).  --fonts names a folder with MarcellusSC-Regular.ttf and
Inter-Regular.ttf, Inter-SemiBold.ttf, Inter-Bold.ttf.  Needs Pillow.
"""

import argparse
import html
import os
import re
import shutil
import subprocess
import sys
import tempfile

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from release_notes import changelog_section  # noqa: E402

SIZE = 1200             # every image: SIZE x SIZE
MAX_PAGES = 10          # Discord takes 10 files a message

# morphe ui/theme.css, the launcher's colours
THEMES = {
    "night": dict(bg="#121419", stripe="rgba(255,255,255,0.025)", panel="#1c2028",
                  panel2="#242a34", panel3="#2d3440", outline="#07080a", rim="#3a4352",
                  ink="#f3f5f8", muted="#9aa4b4", faint="#6b7586", accent="#2f8fe8",
                  accent_dark="#1b64b0", accent_ink="#ffffff", gold="#f4c542"),
    "day": dict(bg="#eeeef5", stripe="rgba(74,74,106,0.045)", panel="#ffffff",
                panel2="#f2f2f8", panel3="#e2e2ee", outline="#4a4a6a", rim="#d6d6e6",
                ink="#23233a", muted="#5d6282", faint="#8a8fab", accent="#e0442c",
                accent_dark="#b8321e", accent_ink="#ffffff", gold="#f08a24"),
}

CSS = """
@font-face { font-family: Display; src: url("%(display)s"); }
@font-face { font-family: Body; src: url("%(regular)s"); font-weight: 400; }
@font-face { font-family: Body; src: url("%(semibold)s"); font-weight: 600; }
@font-face { font-family: Body; src: url("%(bold)s"); font-weight: 700; }
:root {
  --bg: %(bg)s; --stripe: %(stripe)s; --panel: %(panel)s; --panel-2: %(panel2)s;
  --panel-3: %(panel3)s; --outline: %(outline)s; --rim: %(rim)s; --ink: %(ink)s;
  --muted: %(muted)s; --faint: %(faint)s; --accent: %(accent)s;
  --accent-dark: %(accent_dark)s; --accent-ink: %(accent_ink)s; --gold: %(gold)s;
}
* { box-sizing: border-box; }
html, body { margin: 0; background: #000; }
body { font: 27px/1.42 Body, sans-serif; color: var(--ink); -webkit-font-smoothing: antialiased; }
.page {
  width: %(size)dpx; height: %(size)dpx; overflow: hidden; position: relative;
  padding: 44px 48px 64px;
  background-color: var(--bg);
  background-image: repeating-linear-gradient(135deg, var(--stripe) 0 2px, transparent 2px 8px);
  display: flex; flex-direction: column; gap: 26px;
}
.page > * { flex-shrink: 0; }
.window {
  background: var(--panel); border: 3px solid var(--outline); border-radius: 14px;
  box-shadow: inset 0 0 0 3px var(--rim);
}
.head { display: flex; align-items: baseline; gap: 22px; padding: 4px 6px 0; }
.head .display { font-family: Display, serif; letter-spacing: 0.08em; font-size: 78px; line-height: 1; }
.head .ver { font-size: 44px; font-weight: 700; }
.head .tag { margin-left: auto; align-self: center; font-size: 22px; font-weight: 700;
  padding: 4px 14px; border-radius: 6px; background: var(--accent); color: var(--accent-ink); }
.label { font-size: 21px; font-weight: 700; letter-spacing: 0.12em; text-transform: uppercase;
  color: var(--faint); margin: 0 0 10px 4px; }
.items { list-style: none; margin: 0; padding: 8px 10px; }
.items li { padding: 14px 16px; }
.items li + li { border-top: 2px solid var(--panel-3); }
.items b { font-weight: 700; color: var(--ink); }
.items .t { color: var(--muted); }
.items code { font: inherit; font-size: 0.9em; font-weight: 600; color: var(--ink);
  background: var(--panel-3); padding: 1px 9px; border-radius: 6px; white-space: nowrap; }
.d-window .items b.k::after, .d-bar .items b.k::after { content: ":"; }
/* an item's own items (a "  - " line under it): a list inside its row */
.items .sub { list-style: none; margin: 8px 0 0; padding: 0 0 0 18px;
  border-left: 3px solid var(--panel-3); }
.items .sub li { padding: 6px 0 6px 4px; border: 0; }
.items .sub li + li { border: 0; }
.foot { position: absolute; left: 48px; right: 48px; bottom: 20px; display: flex;
  justify-content: space-between; font-size: 20px; color: var(--faint); }
.foot .brand { font-family: Display, serif; letter-spacing: 0.08em; }

/* rows: each item a launcher row, its label a badge above the text */
.d-rows .items li { display: flex; flex-direction: column; gap: 6px; }
.d-rows .items b { align-self: flex-start; font-size: 21px; padding: 2px 12px; border-radius: 6px;
  background: var(--panel-3); color: var(--ink); }

/* bar: each section's title is the game's selection bar, items under it */
.d-bar .label { margin: 0; padding: 12px 22px; border-radius: 11px 11px 0 0;
  background: linear-gradient(90deg, var(--accent), var(--accent-dark));
  color: var(--accent-ink); letter-spacing: 0.1em; border-bottom: 3px solid var(--outline); }
.d-bar .sec.window { overflow: hidden; }
"""

SCRIPT = """
const W = %(size)d, MAX = %(max)d;
const data = JSON.parse(document.getElementById('data').textContent);
const design = document.body.dataset.design;
const root = document.getElementById('pages');
let pages = [];
function newPage(first) {
  const p = document.createElement('div');
  p.className = 'page';
  if (first) {
    const h = document.createElement('div');
    h.className = 'head';
    h.innerHTML = data.head;
    p.appendChild(h);
  }
  root.appendChild(p);
  pages.push(p);
  return p;
}
function section(page, title) {
  const s = document.createElement('div');
  s.className = 'sec' + (design === 'bar' ? ' window' : '');
  const l = document.createElement('div');
  l.className = 'label';
  l.textContent = title;
  const ul = document.createElement('ul');
  ul.className = 'items' + (design === 'bar' ? '' : ' window');
  s.appendChild(l);
  s.appendChild(ul);
  page.appendChild(s);
  return ul;
}
// a page's boxes end above the page number, with room to spare
const LIMIT = W - 84;
let cap = LIMIT;
function bottom(p) {
  const top = p.getBoundingClientRect().top;
  let b = 0;
  for (const c of p.children) {
    if (c.classList.contains('foot')) continue;
    b = Math.max(b, c.getBoundingClientRect().bottom - top);
  }
  return b;
}
// Every item in order, with its section.
const flat = [];
data.sections.forEach((sec, s) => sec.items.forEach((item) => flat.push({s, item})));
// One page of the items from..to-1, laid out for real (a section begun on
// an earlier page is "continued"); the page stays in the document.
function build(from, to) {
  const page = newPage(from === 0);
  let ul = null, s = -1;
  for (let k = from; k < to; k++) {
    if (flat[k].s !== s) {
      s = flat[k].s;
      const cont = k === from && k > 0 && flat[k - 1].s === s;
      ul = section(page, data.sections[s].title + (cont ? ' (continued)' : ''));
    }
    const li = document.createElement('li');
    li.innerHTML = flat[k].item;
    ul.appendChild(li);
  }
  return page;
}
// The pages' breaks: the fewest pages, then pages that end at about the
// same height (the sum of each page's empty room squared), then the fewest
// sections cut in two.  Each candidate page is measured as it is laid out.
function breaks() {
  const n = flat.length, PAGE = 1e9, CUT = 160 * 160;
  const best = new Array(n + 1).fill(Infinity), from = new Array(n + 1).fill(-1);
  best[0] = 0;
  for (let j = 0; j < n; j++) {
    if (best[j] === Infinity) continue;
    for (let i = j + 1; i <= n; i++) {
      const p = build(j, i), h = bottom(p);
      p.remove();
      pages.pop();
      if (h > LIMIT && i > j + 1) break;
      const room = LIMIT - Math.min(h, LIMIT);
      const cut = i < n && flat[i].s === flat[i - 1].s ? CUT : 0;
      const c = best[j] + PAGE + (i === n ? 0 : room * room) + cut;
      if (c < best[i]) { best[i] = c; from[i] = j; }
    }
  }
  const out = [];
  for (let i = n; i > 0; i = from[i]) out.unshift([from[i], i]);
  return out;
}
// Lay out only once every face is loaded: document.fonts.ready alone does
// not wait for a weight no box has asked for yet, so the bold labels were
// measured in a stand-in font and grew past the page when Inter Bold came.
Promise.all(['400 27px Body', '600 27px Body', '700 27px Body', '78px Display']
            .map((f) => document.fonts.load(f))).then(() => document.fonts.ready).then(() => {
  const plan = breaks();
  root.innerHTML = '';
  pages = [];
  for (const [a, b] of plan) build(a, b);
  let worst = 0;
  pages.forEach((p, i) => {
    worst = Math.max(worst, bottom(p));
    const f = document.createElement('div');
    f.className = 'foot';
    f.innerHTML = '<span class="brand">EIDOS ' + data.version + '</span><span>' +
      (i + 1) + ' / ' + pages.length + '</span>';
    p.appendChild(f);
  });
  document.body.dataset.worst = Math.ceil(worst);
  document.body.dataset.pages = pages.length;
});
"""


# One image: the whole changelog in a few columns of the same height.
COL_W = 1100            # a column as wide as a square image's text
CSS_ONE = """
.page.one { height: auto; overflow: visible; padding-bottom: 76px; }
.cols { display: flex; gap: 30px; align-items: stretch; }
.col { width: %(col)dpx; display: flex; flex-direction: column; gap: 26px; }
.col > .sec:last-child { flex-grow: 1; }
"""

SCRIPT_ONE = """
const COLS = %(cols)d;
const data = JSON.parse(document.getElementById('data').textContent);
const root = document.getElementById('pages');
const page = document.createElement('div');
page.className = 'page one';
page.innerHTML = '<div class="head">' + data.head + '</div><div class="cols"></div>';
root.appendChild(page);
const cols = page.querySelector('.cols');
const flat = [];
data.sections.forEach((sec, s) => sec.items.forEach((item) => flat.push({s, item})));
function section(col, title) {
  const s = document.createElement('div');
  s.className = 'sec window';
  s.innerHTML = '<div class="label"></div><ul class="items"></ul>';
  s.firstChild.textContent = title;
  col.appendChild(s);
  return s.lastChild;
}
// Columns filled in turn up to `cap` pixels: how many it takes.
function fill(cap) {
  cols.innerHTML = '';
  let col = null, ul = null, s = -1, n = 0;
  const open = () => { col = document.createElement('div'); col.className = 'col';
                       cols.appendChild(col); n++; s = -1; };
  open();
  for (let k = 0; k < flat.length; k++) {
    const li = document.createElement('li');
    li.innerHTML = flat[k].item;
    if (flat[k].s !== s) { s = flat[k].s; ul = section(col, data.sections[s].title); }
    ul.appendChild(li);
    if (col.scrollHeight > cap && col.querySelectorAll('li').length > 1) {
      ul.removeChild(li);
      if (!ul.children.length) ul.parentNode.remove();
      open();
      s = flat[k].s;
      const cont = k > 0 && flat[k - 1].s === s;
      ul = section(col, data.sections[s].title + (cont ? ' (continued)' : ''));
      ul.appendChild(li);
    }
  }
  return n;
}
Promise.all(['400 27px Body', '600 27px Body', '700 27px Body', '78px Display']
            .map((f) => document.fonts.load(f))).then(() => document.fonts.ready).then(() => {
  // the lowest column height that still fits in COLS columns
  let lo = 200, hi = fill(1e9) && cols.firstChild.scrollHeight;
  while (hi - lo > 4) {
    const mid = Math.floor((lo + hi) / 2);
    if (fill(mid) <= COLS) hi = mid; else lo = mid;
  }
  fill(hi);
  const f = document.createElement('div');
  f.className = 'foot';
  f.innerHTML = '<span class="brand">EIDOS ' + data.version + '</span><span>Changelog</span>';
  page.appendChild(f);
  document.body.dataset.height = Math.ceil(page.getBoundingClientRect().height);
  document.body.dataset.width = Math.ceil(page.getBoundingClientRect().width);
});
"""


def render_one(version, out, font_dir, label=None, theme=None, cols=3):
    """The whole changelog as one image of `cols` columns."""
    import json
    text = changelog_section(version)
    if text is None:
        sys.exit("CHANGELOG.md has no section for %s" % version)
    theme = theme or theme_of(version)
    shown = label or version
    head = ('<span class="display">EIDOS</span><span class="ver">%s</span>'
            '<span class="tag">What\'s new</span>' % html.escape(shown.split("-")[0]))
    data = {"head": head, "version": html.escape(shown),
            "sections": [{"title": t, "items": [item_html(i) for i in its]}
                         for t, its in sections(text)]}
    fonts = {k: file_url(os.path.join(font_dir, n)) for k, n in (
        ("display", "MarcellusSC-Regular.ttf"), ("regular", "Inter-Regular.ttf"),
        ("semibold", "Inter-SemiBold.ttf"), ("bold", "Inter-Bold.ttf"))}
    width = 96 + cols * COL_W + (cols - 1) * 30
    css = CSS % dict(THEMES[theme], size=width, **fonts) + CSS_ONE % dict(col=COL_W)
    page = ("<!doctype html><html><head><meta charset='utf-8'><style>%s</style></head>"
            "<body class='d-bar' data-design='bar'><div id='pages'></div>"
            "<script id='data' type='application/json'>%s</script><script>%s</script>"
            "</body></html>") % (css, json.dumps(data).replace("</", "<\\/"),
                                 SCRIPT_ONE % dict(cols=cols))
    tmp = tempfile.mkdtemp(prefix="eidos-cl-")
    src = os.path.join(tmp, "notes.html")
    open(src, "w", encoding="utf-8").write(page)
    common = [browser(), "--headless=new", "--disable-gpu", "--hide-scrollbars",
              "--force-device-scale-factor=1", "--allow-file-access-from-files",
              "--user-data-dir=" + os.path.join(tmp, "profile"), "--no-first-run",
              "--virtual-time-budget=8000"]
    dom = subprocess.run(common + ["--window-size=%d,%d" % (width, 4000), "--dump-dom", file_url(src)],
                         capture_output=True, text=True, encoding="utf-8", timeout=180).stdout
    m = re.search(r'data-height="(\d+)"', dom)
    if not m:
        sys.exit("the browser laid out nothing")
    height = int(m.group(1))
    shot = os.path.join(tmp, "all.png")
    subprocess.run(common + ["--window-size=%d,%d" % (width, height), "--screenshot=" + shot,
                             file_url(src)], capture_output=True, timeout=180, check=True)
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, "changelog-%dcol.png" % cols)
    Image.open(shot).convert("RGB").crop((0, 0, width, height)).save(path, optimize=True)
    shutil.rmtree(tmp, ignore_errors=True)
    return [path]


# Highlights: a release's few main lines (HIGHLIGHTS.md) as one square image
# in large type, readable in the channel without opening it.
CSS_HL = """
.page.hl .sec { flex-grow: 1; display: flex; flex-direction: column; }
.page.hl .items { flex-grow: 1; display: flex; flex-direction: column;
  justify-content: space-evenly; padding: 6px 14px; }
.page.hl .tagline { font-size: 31px; font-weight: 600; color: var(--muted); margin: -14px 0 -4px 8px; }
.page.hl .items li { padding: 4px 16px; font-size: 28px; line-height: 1.26; }
.page.hl .items b.k { display: block; font-size: 31px; }
.page.hl .items b.k::after { content: none; }
.page.hl .items .t { display: block; margin-top: 2px; }
.page.hl .more { font-size: 24px; color: var(--muted); text-align: center; margin-top: -8px; }
"""

SCRIPT_HL = """
const data = JSON.parse(document.getElementById('data').textContent);
const root = document.getElementById('pages');
const page = document.createElement('div');
page.className = 'page hl';
page.innerHTML = '<div class="head">' + data.head + '</div>' +
  (data.tagline ? '<div class="tagline"></div>' : '') +
  '<div class="sec window"><div class="label">Highlights</div><ul class="items"></ul></div>' +
  '<div class="more"></div><div class="foot"><span class="brand"></span><span></span></div>';
root.appendChild(page);
page.querySelector('.brand').textContent = 'EIDOS ' + data.version;
page.querySelector('.more').textContent = data.more;
if (data.tagline) page.querySelector('.tagline').textContent = data.tagline;
const ul = page.querySelector('.items');
for (const item of data.items) {
  const li = document.createElement('li');
  li.innerHTML = item;
  ul.appendChild(li);
}
Promise.all(['400 27px Body', '600 27px Body', '700 27px Body', '78px Display']
            .map((f) => document.fonts.load(f))).then(() => document.fonts.ready).then(() => {
  // everything above the page number, the lines packed (the card grows past
  // the page when they do not fit, so its own height proves nothing)
  const top = page.getBoundingClientRect().top;
  const end = page.querySelector('.more').getBoundingClientRect().bottom - top;
  const room = page.getBoundingClientRect().height - 56;
  document.body.dataset.fits = end <= room ? '1' : '0';
  document.body.dataset.need = Math.ceil(end) + ' of ' + Math.floor(room);
});
"""


def render_highlights(version, out, font_dir, label=None, theme=None):
    """HIGHLIGHTS.md's lines for `version` as one square image, or None when
    the file has no section for it."""
    import json
    text = changelog_section(version, "HIGHLIGHTS.md")
    if text is None:
        return None
    items = [line_html(l.strip()[2:].strip()) for l in text.split("\n") if l.strip().startswith("- ")]
    # the tagline: the section's text before its lines
    tagline = " ".join(l.strip() for l in text.split("- ")[0].split("\n") if l.strip())
    theme = theme or theme_of(version)
    shown = label or version
    pre = "-" in shown
    head = ('<span class="display">EIDOS</span><span class="ver">%s</span>%s'
            % (html.escape(shown.split("-")[0]),
               '<span class="tag">Pre-release</span>' if pre else '<span class="tag">What\'s new</span>'))
    data = {"head": head, "version": html.escape(shown), "items": items, "tagline": tagline,
            "more": "Full changelog: github.com/Project-Holon/eidos/releases"}
    fonts = {k: file_url(os.path.join(font_dir, n)) for k, n in (
        ("display", "MarcellusSC-Regular.ttf"), ("regular", "Inter-Regular.ttf"),
        ("semibold", "Inter-SemiBold.ttf"), ("bold", "Inter-Bold.ttf"))}
    css = CSS % dict(THEMES[theme], size=SIZE, **fonts) + CSS_HL
    page = ("<!doctype html><html><head><meta charset='utf-8'><style>%s</style></head>"
            "<body class='d-bar' data-design='bar'><div id='pages'></div>"
            "<script id='data' type='application/json'>%s</script><script>%s</script>"
            "</body></html>") % (css, json.dumps(data).replace("</", "<\\/"), SCRIPT_HL)
    tmp = tempfile.mkdtemp(prefix="eidos-cl-")
    src = os.path.join(tmp, "notes.html")
    open(src, "w", encoding="utf-8").write(page)
    common = [browser(), "--headless=new", "--disable-gpu", "--hide-scrollbars",
              "--force-device-scale-factor=1", "--allow-file-access-from-files",
              "--user-data-dir=" + os.path.join(tmp, "profile"), "--no-first-run",
              "--virtual-time-budget=4000", "--window-size=%d,%d" % (SIZE, SIZE)]
    dom = subprocess.run(common + ["--dump-dom", file_url(src)],
                         capture_output=True, text=True, encoding="utf-8", timeout=120).stdout
    m = re.search(r'data-fits="(\d)"', dom)
    if not m:
        sys.exit("the browser laid out nothing")
    if m.group(1) != "1":
        sys.exit("the highlights do not fit one image (%s px): cut a line or shorten some"
                 % re.search(r'data-need="([^"]+)"', dom).group(1))
    shot = os.path.join(tmp, "hl.png")
    subprocess.run(common + ["--screenshot=" + shot, file_url(src)], capture_output=True,
                   timeout=120, check=True)
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, "highlights.png")
    Image.open(shot).convert("RGB").crop((0, 0, SIZE, SIZE)).save(path, optimize=True)
    shutil.rmtree(tmp, ignore_errors=True)
    return [path]


def sections(text):
    """[(title, [(item, [sub item, ...]), ...])] from the "###" parts: an item
    is a "- " line, a sub item an indented "  - " line under it."""
    out = []
    for line in text.split("\n"):
        s = line.strip()
        if s.startswith("### "):
            out.append((s[4:].strip(), []))
        elif out and s.startswith("- ") and line[:1] in (" ", "\t") and out[-1][1]:
            out[-1][1][-1][1].append(s[2:].strip())
        elif out and s.startswith("- "):
            out[-1][1].append([s[2:].strip(), []])
        elif out and s and out[-1][1]:
            last = out[-1][1][-1]
            if last[1]:
                last[1][-1] += " " + s
            else:
                last[0] += " " + s
    return out


def inline_html(text):
    """`code` and **bold** in a line of text, as HTML."""
    t = html.escape(text, quote=False)
    t = re.sub(r"`([^`]+)`", r"<code>\1</code>", t)
    return re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", t)


def line_html(item):
    """**Label**: text, as the label and the text."""
    m = re.match(r"\*\*(.+?)\*\*:?\s*(.*)$", item)
    if m:
        rest = inline_html(m.group(2))
        return '<b class="k">%s</b>%s' % (inline_html(m.group(1)),
                                          ' <span class="t">%s</span>' % rest if rest else "")
    return '<span class="t">%s</span>' % inline_html(item)


def item_html(item):
    """One row: its line, and its sub items as a list under it."""
    text, subs = item
    out = line_html(text)
    if subs:
        out += '<ul class="sub">%s</ul>' % "".join("<li>%s</li>" % line_html(s) for s in subs)
    return out


def browser():
    for p in (os.environ.get("CHROME"), shutil.which("google-chrome"), shutil.which("chromium"),
              shutil.which("chromium-browser"),
              r"C:\Program Files\Google\Chrome\Application\chrome.exe",
              r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"):
        if p and os.path.exists(p):
            return p
    sys.exit("no Chrome or Edge found (set CHROME)")


def file_url(path):
    return "file:///" + os.path.abspath(path).replace("\\", "/").lstrip("/")


def theme_of(version):
    last = int(re.findall(r"\d+", version)[-1])
    return "day" if last % 2 == 0 else "night"


def render(version, out, font_dir, label=None, theme=None, design="bar"):
    import json
    text = changelog_section(version)
    if text is None:
        sys.exit("CHANGELOG.md has no section for %s" % version)
    theme = theme or theme_of(version)
    shown = label or version
    pre = "-" in shown
    head = ('<span class="display">EIDOS</span><span class="ver">%s</span>%s'
            % (html.escape(shown.split("-")[0]),
               '<span class="tag">Pre-release</span>' if pre else
               '<span class="tag">What\'s new</span>'))
    data = {"head": head, "version": html.escape(shown),
            "sections": [{"title": t, "items": [item_html(i) for i in its]}
                         for t, its in sections(text)]}
    fonts = {k: file_url(os.path.join(font_dir, n)) for k, n in (
        ("display", "MarcellusSC-Regular.ttf"), ("regular", "Inter-Regular.ttf"),
        ("semibold", "Inter-SemiBold.ttf"), ("bold", "Inter-Bold.ttf"))}
    css = CSS % dict(THEMES[theme], size=SIZE, **fonts)
    page = ("<!doctype html><html><head><meta charset='utf-8'><style>%s</style></head>"
            "<body class='d-%s' data-design='%s'><div id='pages'></div>"
            "<script id='data' type='application/json'>%s</script><script>%s</script>"
            "</body></html>") % (css, design, design, json.dumps(data).replace("</", "<\\/"),
                                 SCRIPT % dict(size=SIZE, max=MAX_PAGES))
    tmp = tempfile.mkdtemp(prefix="eidos-cl-")
    src = os.path.join(tmp, "notes.html")
    open(src, "w", encoding="utf-8").write(page)
    exe = browser()
    common = [exe, "--headless=new", "--disable-gpu", "--hide-scrollbars",
              "--force-device-scale-factor=1", "--allow-file-access-from-files",
              "--user-data-dir=" + os.path.join(tmp, "profile"), "--no-first-run",
              "--virtual-time-budget=4000"]
    dom = subprocess.run(common + ["--window-size=%d,%d" % (SIZE, SIZE * MAX_PAGES),
                                   "--dump-dom", file_url(src)],
                         capture_output=True, text=True, encoding="utf-8", timeout=120).stdout
    m = re.search(r'data-pages="(\d+)"', dom)
    if not m:
        sys.exit("the browser laid out no pages")
    worst = re.search(r'data-worst="(\d+)"', dom)
    if worst is None or int(worst.group(1)) > SIZE - 84:
        sys.exit("a page's boxes run past its bottom (%s px of %d)"
                 % (worst.group(1) if worst else "?", SIZE - 84))
    if int(m.group(1)) > MAX_PAGES:
        sys.exit("the changelog takes %s pages, and one Discord message takes %d"
                 % (m.group(1), MAX_PAGES))
    n = int(m.group(1))
    shot = os.path.join(tmp, "all.png")
    subprocess.run(common + ["--window-size=%d,%d" % (SIZE, SIZE * n),
                             "--screenshot=" + shot, file_url(src)],
                   capture_output=True, timeout=120, check=True)
    whole = Image.open(shot).convert("RGB")
    os.makedirs(out, exist_ok=True)
    paths = []
    for i in range(n):
        path = os.path.join(out, "changelog-%d.png" % (i + 1))
        whole.crop((0, i * SIZE, SIZE, (i + 1) * SIZE)).save(path, optimize=True)
        paths.append(path)
    shutil.rmtree(tmp, ignore_errors=True)
    return paths


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("version")
    ap.add_argument("--out", required=True)
    ap.add_argument("--fonts", required=True, help="MarcellusSC-Regular.ttf and Inter's three weights")
    ap.add_argument("--label", help="the name in the header (a tag such as 0.2.4-pre.1)")
    ap.add_argument("--theme", choices=("day", "night"), help="default: by the version's last number")
    ap.add_argument("--design", choices=("bar", "window", "rows"), default="bar")
    ap.add_argument("--one", type=int, metavar="COLUMNS",
                    help="one image of that many columns instead of square pages")
    ap.add_argument("--highlights", action="store_true",
                    help="HIGHLIGHTS.md's lines as one square image")
    args = ap.parse_args()
    if args.highlights:
        paths = render_highlights(args.version.lstrip("vV"), args.out, args.fonts, args.label, args.theme)
        if paths is None:
            sys.exit("HIGHLIGHTS.md has no section for %s" % args.version)
        print(*paths, sep="\n")
        return
    if args.one:
        for p in render_one(args.version.lstrip("vV"), args.out, args.fonts, args.label,
                            args.theme, args.one):
            print(p)
        return
    for p in render(args.version.lstrip("vV"), args.out, args.fonts, args.label,
                    args.theme, args.design):
        print(p)


if __name__ == "__main__":
    main()
