// The pictures and words of a profile's saves, for the Games page and the
// profile's page.  Every picture comes from the player's ROMs, once.
import { badgeArt, playerArt, speciesArt, type BadgeArt, type Save } from "./backend";

export const pics = $state({
  species: {} as Record<string, string | null>,
  players: {} as Record<string, string | null>,
  badges: {} as Record<string, BadgeArt | null>,
});
const asked = new Set<string>();
function once(key: string, run: () => Promise<void>) {
  if (asked.has(key)) return;
  asked.add(key);
  run().catch(() => asked.delete(key));
}

/** A game's badge case. */
export const drawBadges = (game: string) => once(`b ${game}`, async () => void (pics.badges[game] = await badgeArt(game)));

export function drawSaves(list: Save[]) {
  for (const s of list) {
    const who = `${s.game}:${s.female}`;
    once(`p ${who}`, async () => void (pics.players[who] = await playerArt(s.game, s.female)));
    drawBadges(s.game);
    for (const m of s.party) {
      const k = `${s.game}:${m.species}`;
      once(`s ${k}`, async () => void (pics.species[k] = await speciesArt(m.species, s.game)));
    }
  }
}
/** New ROMs: ask again for what could not be drawn. */
export function drawAgain() {
  asked.clear();
}

export const playTime = (sec: number) => `${Math.floor(sec / 3600)}:${String(Math.floor(sec / 60) % 60).padStart(2, "0")}`;

export function ago(t: number): string {
  const now = new Date();
  const then = new Date(t * 1000);
  const time = then.toLocaleTimeString(undefined, { hour: "2-digit", minute: "2-digit" });
  const day = (d: Date) => new Date(d.getFullYear(), d.getMonth(), d.getDate()).getTime();
  const days = Math.round((day(now) - day(then)) / 86400000);
  if (days === 0) return `Today ${time}`;
  if (days === 1) return "Yesterday";
  const year = then.getFullYear() === now.getFullYear() ? undefined : "numeric";
  return then.toLocaleDateString(undefined, { month: "short", day: "numeric", year });
}

/** Why a save may not load: some of its Pokemon need a mod the profile does not play with. */
export function needsMod(n: NonNullable<Save["needs"]>): string {
  const more = n.count - n.names.length;
  const who = n.names.length ? n.names.join(", ") + (more > 0 ? ` +${more}` : "") : `${n.count} Pokémon`;
  return `${who} ${n.count === 1 ? "needs" : "need"} ${n.from ? `the mod ${n.from}` : "a mod that is off or removed"}`;
}

/** A save in words: what its pictures, colours and badges show. */
export function saveWords(s: Save): string {
  const party = s.party.map((m) => (m.egg ? "Egg" : `${m.name} level ${m.level}, ${m.hp} of ${m.maxHp} HP`));
  return [
    s.trainer,
    s.female ? "girl" : "boy",
    `Save ${s.slot}`,
    s.current ? "Active, loads on next launch" : "",
    `${playTime(s.seconds)} played`,
    `${s.badges} of 8 badges`,
    s.place || "Unknown location",
    `saved ${ago(s.saved)}`,
    party.length ? `Party: ${party.join("; ")}` : "",
    s.needs ? needsMod(s.needs) : "",
  ]
    .filter(Boolean)
    .join(", ");
}

/** A sprite as large as its frame allows: a whole-number scale (every pixel
 * the same size) when that fills most of the frame, else the exact fit. */
export function pixelFit(img: HTMLImageElement) {
  const frame = img.parentElement!;
  const apply = () => {
    const w = img.naturalWidth;
    if (!w) return;
    const room = Math.min(frame.clientWidth, frame.clientHeight);
    const whole = Math.floor(room / w);
    const scale = whole >= 1 && whole * w >= 0.8 * room ? whole : room / w;
    img.style.width = `${w * scale}px`;
  };
  img.addEventListener("load", apply);
  const ro = new ResizeObserver(apply);
  ro.observe(frame);
  apply();
  return {
    destroy() {
      ro.disconnect();
      img.removeEventListener("load", apply);
    },
  };
}
