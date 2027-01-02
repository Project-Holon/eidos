import { invoke } from "@tauri-apps/api/core";
import { GAMES, isGame, type Game } from "./games";

export type Profile = {
  name: string;
  version: string;
  dataRoot: string;
  language: string;
  game: string;
  /** The way Play starts it: "one" (Remaster), "classic", or "" for Remaster. */
  layout: string;
  /** One of the games' own profiles: it keeps its name and cannot be deleted. */
  own: boolean;
};

export type Overview = {
  profiles: Profile[];
  installed: string[];
  localBuild: string | null;
  localOk: boolean;
  running: string[];
  /** The games each installed version (and "local") can start. */
  plays: Record<string, string[]>;
  launcherVersion: string;
  root: string;
};

export type Remote = {
  tag: string;
  id: string | null;
  name: string;
  prerelease: boolean;
  published: string | null;
  size: number | null;
  /// The release notes (Markdown), when the release list gave them.
  notes: string | null;
  available: boolean;
  installed: boolean;
};

export type ModInfo = {
  folder: string;
  name: string;
  order: number;
  enabled: boolean;
  hasManifest: boolean;
  catalogId: string | null;
  version: string | null;
  icon: ModIcon | null;
  /** The games it works on (lib/games.ts); empty when its game line names neither. */
  games: string[];
  /** The oldest eidos it works on (its eidos line, "0.2.8"), "" for none. */
  eidos: string;
  /** The games one of which it takes files from and the player has no ROM of; empty when nothing is missing. */
  lacks: string[];
  /** The mod brings its own help page (help.md). */
  help: boolean;
  /** It adds Pokemon or moves, so a save that holds them needs it. */
  adds: boolean;
};

/// A mod's icon: a game item's or a species' picture from the player's ROM,
/// or the mod's own PNG.
export type ModIcon = { item?: number; species?: number; png?: number[] };

export type CatalogMod = {
  id: string;
  name: string;
  version: string;
  author: string;
  description: string;
  /// The name and the description in other languages (fr, de, it, es).
  names: Record<string, string>;
  descriptions: Record<string, string>;
  /// The Official badge: an index mod unless the index marks it
  /// unofficial, another repository's mod only when marked official.
  official: boolean;
  multiplayer: boolean;
  hasCode: boolean;
  games: string[];
  tags: string[];
  size: number;
  icon: ModIcon | null;
  index: number;
};

export type Catalog = { mods: CatalogMod[]; errors: { entry: string; error: string }[] };

export type PackageInfo = { name: string; files: number; bytes: number };

export type SettingsView = {
  repo: string;
  tokenSet: boolean;
  indexUrl: string;
  localBuild: string | null;
};

/** A file of the ROM library (src-tauri/src/rom.rs, View). */
export type RomView = {
  path: string;
  game: Game | null;
  language: string;
  status: "verified" | "modified" | "damaged" | "unsupported" | "missing";
  name: string | null;
  inUse: boolean;
};

export const LATEST = "latest";
export const LOCAL = "local";

export const overview = () => invoke<Overview>("overview");
/// The saves a plain eidos kept before the game profiles: whether they wait
/// to be imported, and the import (the game's own line about it, or "").
export const oldSavesPending = () => invoke<boolean>("old_saves_pending");
export const importOldSaves = () => invoke<string>("import_old_saves");
/// Each profile's saves put in order by the game (eidos --tidy-saves): its line for each folder it changed.
export const tidySaves = () => invoke<string[]>("tidy_saves");

/// One save of a profile, read from its save file (src-tauri/src/saves.rs).
export type Save = {
  /// 1 to 8: the game's save slot.
  slot: number;
  /// The slot the game opens on (slot.txt).
  current: boolean;
  trainer: string;
  female: boolean;
  /// Play time in seconds.
  seconds: number;
  /// How many badges.
  badges: number;
  /// One bit per badge, in the order the game awards them.
  badgeBits: number;
  /// The party, in order.
  party: { species: number; egg: boolean; name: string; level: number; hp: number; maxHp: number }[];
  /// The zone the player saved in, and its name from a ROM of the game
  /// ("" without one).
  zone: number;
  place: string;
  /// When the file was last written, seconds since 1970.
  saved: number;
  game: Game;
  language: number;
  /// Its Pokemon that need a mod that is off or removed: how many, the first
  /// three names, and that mod's name when it is still in the profile.
  needs: { count: number; names: string[]; from: string } | null;
};
export const saves = (profile: string) => invoke<Save[]>("saves", { profile });
export const setCurrentSave = (profile: string, slot: number) => invoke<void>("set_current_save", { profile, slot });

/// A species' battle sprite, drawn from a ROM of the game in the library.
const speciesCache = new Map<string, Promise<string | null>>();
export function speciesArt(species: number, game: string): Promise<string | null> {
  const key = `${game}:${species}`;
  let p = speciesCache.get(key);
  if (!p) {
    p = invoke<number[] | null>("species_art", { species, game })
      .then((b) => (b ? URL.createObjectURL(new Blob([new Uint8Array(b)], { type: "image/png" })) : null))
      .catch(() => null);
    speciesCache.set(key, p);
  }
  return p;
}
/// An item's bag icon, drawn from a ROM in the library.
const itemCache = new Map<number, Promise<string | null>>();
export function itemArt(item: number): Promise<string | null> {
  let p = itemCache.get(item);
  if (!p) {
    p = invoke<number[] | null>("item_art", { item })
      .then((b) => (b ? URL.createObjectURL(new Blob([new Uint8Array(b)], { type: "image/png" })) : null))
      .catch(() => null);
    itemCache.set(item, p);
  }
  return p;
}

/// The picture URL of a mod's icon; null when there is none to draw.
export function modIconArt(icon: ModIcon | null, game: string): Promise<string | null> {
  if (!icon) return Promise.resolve(null);
  if (icon.png) return Promise.resolve(URL.createObjectURL(new Blob([new Uint8Array(icon.png)], { type: "image/png" })));
  if (icon.item != null) return itemArt(icon.item);
  if (icon.species != null) return speciesArt(icon.species, game);
  return Promise.resolve(null);
}

/// The player's trainer picture (Hilbert or Hilda), drawn from a ROM of the
/// game, as a picture URL; null without such a ROM.
const playerCache = new Map<string, Promise<string | null>>();
export function playerArt(game: string, female: boolean): Promise<string | null> {
  const key = `${game}:${female}`;
  let p = playerCache.get(key);
  if (!p) {
    p = invoke<number[] | null>("player_art", { game, female })
      .then((b) => (b ? URL.createObjectURL(new Blob([new Uint8Array(b)], { type: "image/png" })) : null))
      .catch(() => null);
    playerCache.set(key, p);
  }
  return p;
}

/// The badges and their empty slots, drawn from the badge case of a ROM of
/// the game, as picture URLs; null without such a ROM.
export type BadgeArt = { badges: string[]; outlines: string[] };
const badgeCache = new Map<string, Promise<BadgeArt | null>>();
export function badgeArt(game: string): Promise<BadgeArt | null> {
  let p = badgeCache.get(game);
  if (!p) {
    const url = (b: number[]) => URL.createObjectURL(new Blob([new Uint8Array(b)], { type: "image/png" }));
    p = invoke<{ badges: number[][]; outlines: number[][] } | null>("badge_art", { game })
      .then((a) => (a ? { badges: a.badges.map(url), outlines: a.outlines.map(url) } : null))
      .catch(() => null);
    badgeCache.set(game, p);
  }
  return p;
}

const picture = (cmd: string, type: string) => {
  const kept = new Map<string, Promise<string | null>>();
  return (game: string, again = false): Promise<string | null> => {
    let p = again ? undefined : kept.get(game);
    if (!p) {
      // a list of numbers, or the bytes themselves (title_art), empty for none
      p = invoke<number[] | ArrayBuffer | null>(cmd, { game })
        .then((b) => new Uint8Array(b ?? []))
        .then((b) => (b.length ? URL.createObjectURL(new Blob([b], { type })) : null))
        .catch(() => null);
      kept.set(game, p);
      // nothing yet (no ROM, no version installed): asked again next time
      p.then((url) => url === null && kept.get(game) === p && kept.delete(game));
    }
    return p;
  };
};
/// The box legendary of a game, drawn from a ROM of that game in the
/// library, as a picture URL; null without such a ROM.
export const coverArt = picture("cover_art", "image/png");
/// The game's logo, read from its ROM.
export const logoArt = picture("logo_art", "image/png");
/// The game's title scene, as the installed eidos drew it from the ROM once
/// (src-tauri/src/titleart.rs); null until it has.
export const titleArt = picture("title_art", "image/png");
export const createProfile = (name: string, game: string) => invoke<Profile>("create_profile", { name, game });
export const setProfileLayout = (name: string, layout: Layout) => invoke<void>("set_profile_layout", { name, layout });
/// Puts a shortcut that starts the profile's game on the desktop; its path.
export const createShortcut = (name: string) => invoke<string>("create_shortcut", { name });
/// Copies a save file into the profile's next free slot; the slot.
export const importSave = (profile: string, path: string) => invoke<number>("import_save", { profile, path });
export const exportSave = (profile: string, slot: number, path: string) =>
  invoke<void>("export_save", { profile, slot, path });
export const renameProfile = (from: string, to: string) => invoke<void>("rename_profile", { from, to });
export const duplicateProfile = (name: string) => invoke<Profile>("duplicate_profile", { name });
export const deleteProfile = (name: string) => invoke<void>("delete_profile", { name });
export const setProfileVersion = (name: string, version: string) =>
  invoke<void>("set_profile_version", { name, version });
export const moveProfileData = (name: string, to: string) => invoke<string>("move_profile_data", { name, to });
export const setProfileDataRoot = (name: string, path: string) =>
  invoke<void>("set_profile_data_root", { name, path });
/// The release list, kept for the session: pages show it at once when they
/// open again, and it is fetched again when asked (`fresh`, after an
/// install or a removal) or when older than ten minutes.
let remoteKept: Remote[] | null = null;
let remoteAt = 0;
const REMOTE_AGE = 10 * 60 * 1000;
export const knownRemote = () => remoteKept;
export async function listRemote(fresh = false): Promise<Remote[]> {
  if (!fresh && remoteKept && Date.now() - remoteAt < REMOTE_AGE) return remoteKept;
  const list = await invoke<Remote[]>("list_remote");
  remoteKept = list;
  remoteAt = Date.now();
  return list;
}
export const installVersion = (tag: string) => invoke<void>("install_version", { tag });
export const removeVersion = (id: string) => invoke<void>("remove_version", { id });
export type Layout = "classic" | "one";

// The first released version that has the one-screen layout; null while no
// version does. Versions are numbers like 0.1.4 (or a tag with a leading v).
export const ONE_SCREEN_MIN_VERSION: string | null = "0.1.6";

const parts = (v: string) => v.replace(/^v/i, "").split(/[.-]/).map((n) => parseInt(n, 10) || 0);

/** Whether version a (0.1.7, or a tag with a leading v) comes after b. */
export function newerThan(a: string, b: string): boolean {
  const x = parts(a);
  const y = parts(b);
  for (let i = 0; i < Math.max(x.length, y.length); i++) {
    const d = (x[i] ?? 0) - (y[i] ?? 0);
    if (d !== 0) return d > 0;
  }
  return false;
}

// Whether a resolved version (an id, or LOCAL for the local build) can start
// in the one-screen layout. A local build always can, so it can be tried.
export function supportsOneScreen(version: string | null): boolean {
  if (!version) return false;
  if (version === LOCAL) return true;
  // the browser preview (lib/mock.ts) has no real versions
  if (import.meta.env.DEV && "__EIDOS_MOCK__" in window) return true;
  if (ONE_SCREEN_MIN_VERSION === null) return false;
  const a = parts(version);
  const b = parts(ONE_SCREEN_MIN_VERSION);
  for (let i = 0; i < Math.max(a.length, b.length); i++) {
    const d = (a[i] ?? 0) - (b[i] ?? 0);
    if (d !== 0) return d > 0;
  }
  return true;
}

export const play = (name: string, join?: string, layout: Layout = "classic") =>
  invoke<{ version: string }>("play", { name, join: join ?? null, layout });
export const modsList = (profile: string) => invoke<ModInfo[]>("mods_list", { profile });
export const modsSetEnabled = (profile: string, folder: string, enabled: boolean) =>
  invoke<void>("mods_set_enabled", { profile, folder, enabled });
export const modsRemove = (profile: string, folder: string) => invoke<void>("mods_remove", { profile, folder });
/// The help page a mod brings, Markdown.
export const modHelp = (profile: string, folder: string) => invoke<string>("mod_help", { profile, folder });
export const modsInspect = (path: string) => invoke<PackageInfo>("mods_inspect", { path });
export const modsAdd = (profile: string, path: string) => invoke<string>("mods_add", { profile, path });
export const catalogList = () => invoke<Catalog>("catalog_list");
export const catalogInstall = (profile: string, index: number) => invoke<string>("catalog_install", { profile, index });
export const openFolder = (what: "root" | "profile" | "mods" | "saves", profile?: string) =>
  invoke<void>("open_folder", { what, profile: profile ?? null });
export const getSettings = () => invoke<SettingsView>("get_settings");
export const saveSettings = (s: { repo: string; token: string | null; indexUrl: string; localBuild: string | null }) =>
  invoke<SettingsView>("save_settings", s);
/** Speech in the game: the switch, and whether the speech library is there. */
export type SpeechView = { shown: boolean; on: boolean; library: boolean; file: string; folder: string };
export const getSpeech = () => invoke<SpeechView>("get_speech");
export const setSpeech = (on: boolean) => invoke<void>("set_speech", { on });
/** The switch is on, or a screen reader runs. */
export const speechWanted = () => invoke<boolean>("speech_wanted");
/** Whether the Play page shows the way to it: only to a screen reader. */
export const speechHint = () => invoke<boolean>("speech_hint");
export const dismissSpeechHint = () => invoke<void>("dismiss_speech_hint");
export const romLibrary = () => invoke<RomView[]>("rom_library");
export const setProfileLanguage = (name: string, language: string) =>
  invoke<void>("set_profile_language", { name, language });
export const setProfileGame = (name: string, game: string) => invoke<void>("set_profile_game", { name, game });

/** A ROM the game plays: a verified dump, or a whole modified one. */
const plays = (r: RomView) => r.status === "verified" || r.status === "modified";

/** The games the player's ROMs the game plays cover, in the games' order. */
export function gamesOf(roms: RomView[]): Game[] {
  const have = new Set(roms.filter(plays).map((r) => r.game));
  return GAMES.filter((g) => have.has(g));
}

/** The state of a game's ROMs in the library: "ok" when one plays, else
 * what is wrong with the first, or "none". */
export function romState(roms: RomView[], game: Game): RomView["status"] | "ok" | "none" {
  const mine = roms.filter((r) => r.game === game);
  if (mine.some(plays)) return "ok";
  return mine.length ? mine[0].status : "none";
}

/** A profile's game. */
export const gameOf = (p: Profile | undefined): Game => (p && isGame(p.game) ? p.game : "black");

/** A language to play in, as the picker shows it. */
export type LanguageChoice = { code: string; name: string; note?: string };

const LANGUAGE_OF: Record<string, LanguageChoice[]> = {
  English: [{ code: "en", name: "English" }],
  French: [{ code: "fr", name: "Français" }],
  German: [{ code: "de", name: "Deutsch" }],
  Italian: [{ code: "it", name: "Italiano" }],
  Spanish: [{ code: "es", name: "Español" }],
  Japanese: [
    { code: "ja-kana", name: "日本語", note: "ひらがな" },
    { code: "ja-kanji", name: "日本語", note: "漢字" },
  ],
};

/** A language code as the picker names it (for a profile set to a
 * language no ROM covers any more). */
export function languageName(code: string): string {
  for (const l of Object.values(LANGUAGE_OF).flat()) {
    if (l.code === code) return l.note ? `${l.name} (${l.note})` : l.name;
  }
  return code;
}

/** The languages the player's ROMs the game plays cover, English first. */
export function languagesOf(roms: RomView[], game?: Game): LanguageChoice[] {
  const have = new Set(roms.filter((r) => plays(r) && (!game || r.game === game)).map((r) => r.language));
  return Object.keys(LANGUAGE_OF)
    .filter((l) => have.has(l))
    .flatMap((l) => LANGUAGE_OF[l]);
}
export const addRoms = (paths: string[]) =>
  invoke<{ library: RomView[]; added: number; refused: string[] }>("add_roms", { paths });
export const removeRom = (path: string) => invoke<RomView[]>("remove_rom", { path });
export const locateRom = (path: string, to: string) => invoke<RomView[]>("locate_rom", { path, to });
export const takePendingJoin = () => invoke<string | null>("take_pending_join");

// The save editor (src-tauri/src/save_edit.rs).  The backend holds the open
// save and its rules; the page sends one change at a time and shows what
// comes back.
export type Place =
  | { kind: "party" | "battle" | "daycare"; index: number }
  | { kind: "box"; number: number; index: number };
export type EditSlot = {
  species: number;
  form: number;
  female: boolean;
  egg: boolean;
  shiny: boolean;
  bad: boolean;
  name: string;
  level: number;
};
export type EditView = {
  dirty: boolean;
  game: Game;
  trainer: {
    name: string;
    female: boolean;
    id: number;
    secret: number;
    money: number;
    hours: number;
    minutes: number;
    seconds: number;
    /** One bit per badge. */
    badges: number;
    /** How many Pokemon have this trainer as their Original Trainer. */
    own: number;
  };
  party: (EditSlot | null)[];
  boxes: { name: string; slots: (EditSlot | null)[] }[];
  battle: (EditSlot | null)[];
  battleLocked: boolean;
  daycare: (EditSlot | null)[];
  bag: { pocket: number; room: number; rows: { item: number; name: string; count: number }[] }[];
};
export type EditDate = { year: number; month: number; day: number };
export type EditMon = {
  bad: boolean;
  species: number;
  speciesName: string;
  /** False: a species of a mod that is off. */
  known: boolean;
  form: number;
  forms: string[];
  nickname: string;
  nicknamed: boolean;
  egg: boolean;
  /** 0 male, 1 female, 2 none. */
  gender: number;
  genders: number[];
  shiny: boolean;
  level: number;
  exp: number;
  levelExp: [number, number];
  nature: number;
  ability: number;
  abilityName: string;
  abilitySlot: number | null;
  abilities: { slot: number; id: number; name: string }[];
  item: number;
  itemName: string;
  friendship: number;
  ball: number;
  moves: { id: number; name: string; pp: number; maxPp: number; ups: number }[];
  /** HP, Attack, Defense, Speed, Special Attack, Special Defense. */
  ivs: number[];
  evs: number[];
  stats: number[];
  otName: string;
  otId: number;
  otSecret: number;
  otFemale: boolean;
  metPlace: number;
  metPlaceName: string;
  metDate: EditDate | null;
  metLevel: number;
  eggPlace: number;
  eggPlaceName: string;
  eggDate: EditDate | null;
};
export type Named = { id: number; name: string };
export type EditLists = {
  species: Named[];
  items: { id: number; name: string; pocket: number }[];
  moves: { id: number; name: string; pp: number }[];
  abilities: Named[];
  /** The stats a nature raises and lowers, as numbers of the stat arrays; the same: neither. */
  natures: { id: number; name: string; up: number; down: number }[];
  balls: { id: number; item: number; name: string }[];
  places: Named[];
  /** The player characters' names in the ROM's language, the boy's first. */
  players: [string, string];
};
export type EditDex = { national: boolean; species: { id: number; name: string; seen: boolean; caught: boolean }[] };
export type EditDexDetail = {
  id: number;
  name: string;
  caught: boolean;
  /** Male (or no gender), female, shiny male, shiny female. */
  seen: boolean[];
  genders: number[];
  forms: { form: number; name: string; seen: boolean; shiny: boolean }[];
  languages: number[] | null;
};
export type MonSet = Partial<{
  species: number;
  form: number;
  nickname: string;
  egg: boolean;
  gender: number;
  shiny: boolean;
  level: number;
  exp: number;
  nature: number;
  ability: number;
  abilitySlot: number;
  item: number;
  friendship: number;
  ball: number;
  move: { slot: number; id?: number; pp?: number; ups?: number };
  ivs: number[];
  evs: number[];
  otName: string;
  otId: number;
  otSecret: number;
  otFemale: boolean;
  metPlace: number;
  metDate: EditDate;
  metLevel: number;
  eggPlace: number;
  eggDate: EditDate;
  noEggMet: boolean;
}>;
export type TrainerSet = Partial<{
  name: string;
  female: boolean;
  id: number;
  secret: number;
  money: number;
  hours: number;
  minutes: number;
  seconds: number;
  badges: number;
  follow: boolean;
}>;
export type DexSet = Partial<{
  seen: boolean;
  caught: boolean;
  row: [number, boolean];
  form: [number, boolean, boolean];
  language: [number, boolean];
}>;
export type EditChange =
  | { do: "trainer"; set: TrainerSet }
  | { do: "mon"; at: Place; set: MonSet }
  | { do: "add"; at: Place; species: number; level: number }
  | { do: "remove"; at: Place }
  | { do: "move"; from: Place; to: Place }
  | { do: "item"; item: number; count: number }
  | { do: "dex"; species: number; set: DexSet }
  | { do: "dexAll"; caught: boolean }
  | { do: "dexNone" }
  | { do: "national"; on: boolean };

export const saveEditorOn = () => invoke<boolean>("get_save_editor");
export const setSaveEditor = (on: boolean) => invoke<void>("set_save_editor", { on });
export const editOpen = (profile: string, slot: number) =>
  invoke<{ view: EditView; lists: EditLists }>("edit_open", {
    profile,
    slot,
    clock: -new Date().getTimezoneOffset(),
  });
export const editChange = (change: EditChange) => invoke<EditView>("edit_change", { change });
export const editMon = (at: Place) => invoke<EditMon | null>("edit_mon", { at });
export const editDex = () => invoke<EditDex>("edit_dex");
export const editDexDetail = (species: number) => invoke<EditDexDetail>("edit_dex_detail", { species });
export const editSave = () => invoke<EditView>("edit_save");
export const editClose = () => invoke<void>("edit_close");

/// A picture of the open save's game: its ROM and its mods.
export type EditArt = {
  kind: "icon" | "front" | "item";
  id: number;
  form?: number;
  female?: boolean;
  shiny?: boolean;
  egg?: boolean;
};
let editPictures = new Map<string, Promise<string | null>>();
export function editArt(a: EditArt): Promise<string | null> {
  const args = { kind: a.kind, id: a.id, form: a.form ?? 0, female: !!a.female, shiny: !!a.shiny, egg: !!a.egg };
  const key = JSON.stringify(args);
  let p = editPictures.get(key);
  if (!p) {
    p = invoke<number[] | null>("edit_art", args)
      .then((b) => (b ? URL.createObjectURL(new Blob([new Uint8Array(b)], { type: "image/png" })) : null))
      .catch(() => null);
    editPictures.set(key, p);
  }
  return p;
}
/// Another save can have other mods: its pictures are drawn anew.
export function forgetEditArt() {
  for (const p of editPictures.values()) p.then((url) => url && URL.revokeObjectURL(url));
  editPictures = new Map();
}

/** The text of a failed command. */
export const message = (e: unknown) => (typeof e === "string" ? e : e instanceof Error ? e.message : String(e));

/** "Latest" and "Local build" for the version pickers. */
export function versionLabel(v: string): string {
  return v === LATEST ? "Latest" : v === LOCAL ? "Local build" : v;
}
