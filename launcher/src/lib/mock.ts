// A stand-in for the Tauri backend, for designing the pages in a plain
// browser (`npm run dev`, then open http://localhost:1430/?page=versions).
// Loaded only by the development server outside Tauri (main.ts); the built
// app never contains it.

// ?s=0|1|2|4 is the number of games; a word after it picks a hard case:
// many (profiles, saves, long names), bad (ROM states), noversion, old (an
// eidos without Black 2), offline, running, slow.  Example: ?s=4,many&page=mods
const Q = new URLSearchParams(location.search);
const wish = (Q.get("s") ?? "4").split(",");
// &p=NAME: the chosen profile
if (Q.get("p")) localStorage.setItem("eidos-launcher.profile", Q.get("p")!);
const count = Number(wish[0]);
const has = (w: string) => wish.includes(w);
const MINE = [[], ["black"], ["black", "black2"], ["black", "white", "black2"], ["black", "white", "black2", "white2"]][count] ?? [];

const prof = (name: string, game: string, own = false, more = {}) => ({ name, version: "latest", dataRoot: "", language: "en", game, layout: "", own, ...more });
const LONG = "The very long name of a playthrough 40";
const overview = {
  profiles: [
    prof("Black", "black", true),
    prof("White", "white", true),
    prof("Black 2", "black2", true),
    prof("White 2", "white2", true),
    ...(count > 0 && wish[1] !== "plain" ? [prof("Nuzlocke", "black", false, { version: "0.3.0", dataRoot: "E:\\Games\\eidos", language: "fr", layout: "classic" }), prof("Randomizer", "black")] : []),
    ...(has("many") ? [LONG, "Two", "Three", "Four", "Five", "Six", "Seven", "Eight"].map((n) => prof(n, "black")) : []),
  ],
  installed: has("noversion") ? [] : has("old") ? ["0.3.0"] : ["0.3.1", "0.3.0"],
  localBuild: null as string | null,
  localOk: false,
  running: has("running") ? ["Black"] : ([] as string[]),
  plays: { "0.3.1": ["black", "white", "black2", "white2"], "0.3.0": ["black", "white"] },
  launcherVersion: "0.3.1",
  root: "C:\\Users\\player\\AppData\\Roaming\\eidos",
};

const remote = [
  { tag: "v0.1.6", id: "0.1.6", name: "eidos 0.1.6", prerelease: false, published: "2026-10-27T18:40:02Z", size: 7450000, available: true, installed: false },
  { tag: "v0.1.5", id: "0.1.5", name: "eidos 0.1.5", prerelease: false, published: "2026-10-23T13:07:48Z", size: 7400000, available: true, installed: true },
  { tag: "v0.1.4", id: "0.1.4", name: "eidos 0.1.4", prerelease: false, published: "2026-10-23T12:28:22Z", size: 7390000, available: true, installed: true },
  { tag: "v0.1.3", id: "0.1.3", name: "eidos 0.1.3", prerelease: false, published: "2026-10-23T11:50:44Z", size: 7380000, available: true, installed: false },
  { tag: "v0.1.2", id: "0.1.2", name: "eidos 0.1.2", prerelease: false, published: "2026-10-23T10:25:16Z", size: 7350000, available: true, installed: false },
  { tag: "v0.1.1", id: "0.1.1", name: "eidos 0.1.1", prerelease: false, published: "2026-10-23T02:05:31Z", size: 7330000, available: true, installed: false },
];

const mods = [
  { folder: "arkhipelagos", name: "arkhipelagos", order: 9, enabled: true, hasManifest: true, catalogId: null, version: "0.1.6", icon: null, games: ["black", "white"], eidos: "", help: true, adds: false },
  { folder: "Nuzlocke", name: "Nuzlocke", order: 0, enabled: true, hasManifest: true, catalogId: "katalogos/nuzlocke", version: "0.9.0", icon: { item: 4 }, games: ["black", "white"], eidos: "", help: false, adds: true },
  { folder: "fast-bike", name: "Fast Bike", order: 1, enabled: false, hasManifest: true, catalogId: null, version: null, icon: { species: 506 }, games: ["white"], eidos: "", help: false, adds: true },
  { folder: "my-test", name: "my-test", order: 2, enabled: true, hasManifest: false, catalogId: null, version: null, icon: null, games: ["black", "white"], eidos: "99.0.0", help: false, adds: true },
];

// The public list of 1 January 2027.
const catalog = {
  mods: [
    {"id": "project-holon/arkhipelagos", "name": "arkhipelagos", "version": "0.1.6", "author": "Project Holon", "description": "Randomizer for Pokemon Black and White. Play solo, share a multiworld with other eidos players, or join a cross-game Archipelago room. Works with every language of both games and needs no patch file.", "names": {}, "descriptions": {}, "official": true, "multiplayer": false, "hasCode": true, "games": ["black", "white"], "tags": ["randomizer", "multiplayer"], "size": 878197, "icon": {"item": 428}, "index": 5},
    {"id": "katalogos/exp-share", "name": "Exp. Share", "version": "1.0.0", "author": "Project Holon", "description": "The whole party gains experience in every battle. Can be switched off in the settings.", "names": {}, "descriptions": {}, "official": true, "multiplayer": false, "hasCode": false, "games": ["black", "white"], "tags": ["quality of life"], "size": 9100, "icon": {"item": 216}, "index": 2},
    {"id": "oukilil/following-pokemon", "name": "Following Pokemon", "version": "1.0.0", "author": "OukilIl, with sprites by the Unova Overworlds artists", "description": "The first Pokemon of the party walks behind you, in every game. Adds walking sprites for the Unova Pokemon the games have none for, with their forms and shiny colors.", "names": {}, "descriptions": {}, "official": true, "multiplayer": false, "hasCode": false, "games": ["black", "white", "black2", "white2"], "tags": ["overworld"], "size": 330321, "icon": {"species": 501}, "index": 6},
    {"id": "oukilil/natural-field-moves", "name": "Natural Field Moves", "version": "1.0.0", "author": "OukilIl", "description": "Pokemon use field moves they could learn without knowing them: Pidgeot flies, Alakazam teleports, Diglett digs. The party menu shows the buttons. HM moves need the HM in the Bag, an option turns that off.", "names": {}, "descriptions": {}, "official": true, "multiplayer": false, "hasCode": true, "games": ["black", "white", "black2", "white2"], "tags": ["quality of life", "overworld"], "size": 1373, "icon": {"item": 421}, "index": 7},
    {"id": "katalogos/nuzlocke", "name": "Nuzlocke", "version": "1.0.0", "author": "Project Holon", "description": "Catch only the first wild Pokémon of each area. A Pokémon that faints is gone for good.", "names": {}, "descriptions": {}, "official": true, "multiplayer": false, "hasCode": false, "games": ["black", "white"], "tags": ["challenge"], "size": 9100, "icon": {"item": 4}, "index": 0},
    {"id": "katalogos/retroachievements", "name": "RetroAchievements", "version": "1.0.0", "author": "Project Holon", "description": "Earn the achievements of retroachievements.org while you play.", "names": {}, "descriptions": {}, "official": true, "multiplayer": false, "hasCode": true, "games": ["black", "white"], "tags": ["achievements"], "size": 9100, "icon": null, "index": 4},
    {"id": "katalogos/smart-trainers", "name": "Smart Trainers", "version": "1.0.0", "author": "Project Holon", "description": "Trainers battle like a thinking player.", "names": {}, "descriptions": {}, "official": true, "multiplayer": false, "hasCode": true, "games": ["black", "white"], "tags": ["battle", "difficulty"], "size": 9100, "icon": {"item": 267}, "index": 3},
    {"id": "katalogos/soul-link", "name": "Soul Link", "version": "1.0.0", "author": "Project Holon", "description": "A Nuzlocke for two or more players in one multiplayer game. The Pokémon you catch in the same area are linked.", "names": {}, "descriptions": {}, "official": true, "multiplayer": true, "hasCode": true, "games": ["black", "white"], "tags": ["challenge", "multiplayer"], "size": 9100, "icon": {"item": 280}, "index": 1},
    {"id": "oukilil/blaze-black-clean", "name": "Blaze Black (Clean, unofficial)", "version": "3.1.3", "author": "Drayano (unofficial conversion with kenon)", "description": "Unofficial conversion of Drayano's Blaze Black 3.1. Not created or supported by Drayano.", "names": {}, "descriptions": {}, "official": false, "multiplayer": false, "hasCode": false, "games": ["black"], "tags": ["rom hack", "difficulty"], "size": 1517232, "icon": {"species": 643}, "index": 9},
    {"id": "oukilil/blaze-black-full", "name": "Blaze Black (Full, unofficial)", "version": "3.1.3", "author": "Drayano (unofficial conversion with kenon)", "description": "Unofficial conversion of Drayano's Blaze Black 3.1. Not created or supported by Drayano.", "names": {}, "descriptions": {}, "official": false, "multiplayer": false, "hasCode": false, "games": ["black"], "tags": ["rom hack", "difficulty"], "size": 1703160, "icon": {"species": 646}, "index": 8},
    {"id": "oukilil/versao-branca", "name": "Pokémon Versão Branca (Português, unofficial)", "version": "1.0.1", "author": "Elite dos Quatro Traduções (unofficial conversion by bryanalvesov-sys with kenon)", "description": "Unofficial conversion of Elite dos Quatro Traduções' Versão Branca 1.0: Pokémon White in Portuguese. Not created or supported by Elite dos Quatro.", "names": {}, "descriptions": {}, "official": false, "multiplayer": false, "hasCode": false, "games": ["white"], "tags": ["translation"], "size": 7757540, "icon": {"species": 644}, "index": 12},
    {"id": "oukilil/volt-white-clean", "name": "Volt White (Clean, unofficial)", "version": "3.1.3", "author": "Drayano (unofficial conversion with kenon)", "description": "Unofficial conversion of Drayano's Volt White 3.1. Not created or supported by Drayano.", "names": {}, "descriptions": {}, "official": false, "multiplayer": false, "hasCode": false, "games": ["white"], "tags": ["rom hack", "difficulty"], "size": 1517247, "icon": {"species": 644}, "index": 11},
    {"id": "oukilil/volt-white-full", "name": "Volt White (Full, unofficial)", "version": "3.1.3", "author": "Drayano (unofficial conversion with kenon)", "description": "Unofficial conversion of Drayano's Volt White 3.1. Not created or supported by Drayano.", "names": {}, "descriptions": {}, "official": false, "multiplayer": false, "hasCode": false, "games": ["white"], "tags": ["rom hack", "difficulty"], "size": 1703175, "icon": {"species": 646}, "index": 10},
  ],
  errors: [],
};

const settings = {
  repo: "Project-Holon/eidos",
  tokenSet: false,
  indexUrl: "",
  localBuild: "C:\\eidos-game",
};

const allRoms = [
  { path: "D:\\ROMs\\Pokemon - Black Version (USA, Europe) (NDSi Enhanced).nds", game: "black", language: "English", status: "verified", name: "Pokemon - Black Version (USA, Europe)", inUse: true },
  { path: "D:\\ROMs\\Pokemon - White Version (USA, Europe) (NDSi Enhanced).nds", game: "white", language: "English", status: "verified", name: "Pokemon - White Version (USA, Europe)", inUse: false },
  { path: "D:\\ROMs\\fr\\Pokemon - Version Noire (France).nds", game: "black", language: "French", status: "verified", name: "Pokemon - Version Noire (France)", inUse: false },
  { path: "D:\\ROMs\\jp\\pokemon_white_jp.nds", game: "white", language: "Japanese", status: "verified", name: "Pocket Monsters - White (Japan)", inUse: false },
  { path: "D:\\ROMs\\Pokemon - Black Version 2 (USA, Europe) (NDSi Enhanced).nds", game: "black2", language: "English", status: "verified", name: "Pokemon - Black Version 2", inUse: true },
  { path: "D:\\ROMs\\Pokemon - White Version 2 (USA, Europe) (NDSi Enhanced).nds", game: "white2", language: "English", status: "verified", name: "Pokemon - White Version 2", inUse: true },
  { path: "E:\\old\\black_hack.nds", game: "black", language: "English", status: "modified", name: null, inUse: false },
  { path: "F:\\usb\\Pokemon - Weisse Edition (Germany).nds", game: "white", language: "German", status: "missing", name: null, inUse: false },
];

const roms = has("bad")
  ? [
      ...allRoms,
      { path: "D:\\x\\trimmed.nds", game: "white2", language: "English", status: "damaged", name: null, inUse: false },
      { path: "D:\\x\\korean.nds", game: "black", language: "Korean", status: "unsupported", name: null, inUse: false },
      { path: "D:\\x\\changed.nds", game: "white", language: "Italian", status: "damaged", name: null, inUse: false },
    ].map((r, i) => (i === 0 ? { ...r, status: "missing" } : r))
  : allRoms.filter((r) => MINE.includes(r.game) && r.language === "English" && r.status === "verified");

const answers: Record<string, unknown> = {
  overview,
  list_remote: remote,
  mods_list: mods,
  catalog_list: catalog,
  catalog_install: "Nuzlocke",
  get_settings: settings,
  save_settings: settings,
  // ?onelang: a library in one language (the picker greyed out)
  cover_art: null,
  saves: [],
  set_current_save: null,
  get_auto_update: true,
  get_pre_releases: false,
  // ?reader: a screen reader is running
  get_speech: { shown: Q.has("reader"), on: false, library: false, file: "prism.dll", folder: "C:\\Users\\player\\AppData\\Roaming\\eidos" },
  speech_wanted: Q.has("reader"),
  speech_hint: Q.has("reader"),
  rom_library: roms,
  mod_help: "**Start a seed:** enter the server address and your slot name on the title menu.\n\n- One world per profile\n- Items arrive while you walk",
  create_shortcut: "C:\\Users\\player\\Desktop\\Black.lnk",
  import_save: 3,
  add_roms: { library: roms, added: 0, refused: [] },
  remove_rom: roms,
  locate_rom: roms,
  move_profile_data: "The data is now at E:\\Games\\eidos.",
  take_pending_join: null,
  old_saves_pending: false,
  tidy_saves: [],
};

let next = 1;
let saveEditor = false;

export function installMock() {
  const w = window as unknown as Record<string, unknown>;
  w.__EIDOS_MOCK__ = true;
  w.__TAURI_INTERNALS__ = {
    invoke: async (cmd: string, args?: Record<string, unknown>) => {
      if (cmd.startsWith("plugin:event|")) return next++;
      // The sample sprites in public/mock (not in the repository): the
      // battle sprites the real launcher draws from the player's ROM.
      // Saves decoded by the real reader from real files, dropped in
      // public/mock/saves.json (not in the repository); none without it.
      // The real latest eidos release, as `gh release view --json
      // tagName,name,body,publishedAt` writes it, in public/mock/release.json
      // (not in the repository): first in the list, with its notes.
      if (has("slow")) await new Promise((f) => setTimeout(f, 3000));
      if (cmd === "list_remote") {
        if (has("offline")) throw "Could not reach GitHub.";
        const r = await fetch("/mock/release.json").catch(() => null);
        if (!r || !r.ok) return remote;
        const g = await r.json();
        const id = String(g.tagName).replace(/^v/, "");
        return [
          { tag: g.tagName, id, name: g.name, prerelease: false, published: g.publishedAt, size: 7500000, notes: g.body, available: true, installed: false },
          ...remote.filter((x) => x.id !== id),
        ];
      }
      // The badge case drawn by the real reader from a real ROM, in
      // public/mock/badges/b<i>.png and o<i>.png (not in the repository).
      if (cmd === "badge_art") {
        const get = async (f: string) => {
          const r = await fetch(`/mock/badges/${f}.png`).catch(() => null);
          return r && r.ok ? Array.from(new Uint8Array(await r.arrayBuffer())) : null;
        };
        const badges = await Promise.all([0, 1, 2, 3, 4, 5, 6, 7].map((i) => get(`b${i}`)));
        const outlines = await Promise.all([0, 1, 2, 3, 4, 5, 6, 7].map((i) => get(`o${i}`)));
        return badges.every(Boolean) && outlines.every(Boolean) ? { badges, outlines } : null;
      }
      if (cmd === "saves") {
        const r = await fetch("/mock/saves.json").catch(() => null);
        const all = r && r.ok && r.headers.get("content-type")?.includes("json") ? ((await r.json()) as { game: string; slot: number; current: boolean }[]) : [];
        if (wish[1] === "plain" || !all.length) return [];
        const game = overview.profiles.find((p) => p.name === args?.profile)?.game;
        const mine = all.map((x, i) => ({ ...x, game, needs: has("needmod") && i === 1 ? { count: 5, names: ["Sylveon", "Goodra", "Noivern"], from: "Gen 6 to 9" } : null }));
        return has("many") ? Array.from({ length: 12 }, (_, i) => ({ ...mine[i % mine.length], slot: i + 1, current: i === 0 })) : mine.slice(0, args?.profile === "White" ? 1 : 2);
      }
      if (cmd === "player_art") {
        const r = await fetch(`/mock/player_${args?.female ? 1 : 0}.png`).catch(() => null);
        return r && r.ok ? Array.from(new Uint8Array(await r.arrayBuffer())) : null;
      }
      // Item bag icons drawn by the real reader from a real ROM, in
      // public/mock/item_<n>.png (not in the repository).
      if (cmd === "item_art") {
        const r = await fetch(`/mock/item_${args?.item}.png`).catch(() => null);
        return r && r.ok ? Array.from(new Uint8Array(await r.arrayBuffer())) : null;
      }
      if (cmd === "species_art" || cmd === "cover_art") {
        const n = cmd === "cover_art" ? (({ black: 643, white: 644, black2: 646, white2: 646 } as Record<string, number>)[String(args?.game)]) : args?.species;
        const r = await fetch(`/mock/${n}.png`).catch(() => null);
        if (!r || !r.ok) return null;
        return Array.from(new Uint8Array(await r.arrayBuffer()));
      }
      if (cmd === "get_save_editor") return saveEditor;
      if (cmd === "set_save_editor") return void (saveEditor = !!args?.on);
      // The save editor's real backend on a copy of a save: the test
      // preview_server (src-tauri/src/save_edit_tests.rs) on port 1431.
      if (cmd.startsWith("edit_")) {
        const r = await fetch("http://127.0.0.1:1431/", { method: "POST", body: JSON.stringify({ cmd, args }) }).catch(() => null);
        if (!r) throw "The save editor's preview server is not running.";
        const a = await r.json();
        if ("err" in a) throw a.err;
        return a.ok;
      }
      if (cmd.startsWith("plugin:updater|")) return null;
      if (cmd === "catalog_list" && has("offline")) throw "Could not reach the index.";
      if (cmd === "logo_art" || cmd === "title_art") {
        const r = await fetch(`/mock/${cmd === "logo_art" ? "logo" : "title"}_${args?.game}.png`).catch(() => null);
        return r && r.ok && r.headers.get("content-type")?.startsWith("image/") ? Array.from(new Uint8Array(await r.arrayBuffer())) : null;
      }
      if (cmd === "create_profile") {
        const p = prof(String(args?.name), String(args?.game));
        if (overview.profiles.some((x) => x.name === p.name)) throw `A profile named ${p.name} exists.`;
        overview.profiles.push(p);
        return p;
      }
      if (cmd === "set_profile_layout") return void Object.assign(overview.profiles.find((x) => x.name === args?.name) ?? {}, { layout: args?.layout });
      if (cmd in answers) return structuredClone(answers[cmd]);
      return null;
    },
    transformCallback: () => next++,
    unregisterCallback: () => {},
    metadata: { currentWindow: { label: "main" }, currentWebview: { label: "main" } },
  };
  w.__TAURI_EVENT_PLUGIN_INTERNALS__ = { unregisterListener: () => {} };
}
