<script lang="ts">
  import { MOBILE } from "../lib/platform";
  import { open } from "@tauri-apps/plugin-dialog";
  import { getCurrentWebview } from "@tauri-apps/api/webview";
  import { LAUNCHER_THEMES, launcherTheme, setLauncherTheme, type LauncherTheme } from "../lib/theme";
  import { announce, keepFocus, movesFocus, showFolder, toast } from "../lib/announce";
  import {
    coverArt,
    getSpeech,
    locateRom,
    message,
    removeRom,
    saveEditorOn,
    setSpeech,
    setSaveEditor,
    type Overview,
    type SpeechView,
    type RomView,
  } from "../lib/backend";
  import { CARD_AT, GAMES, fullName, type Game } from "../lib/games";
  import Icon from "../lib/Icon.svelte";
  import Switch from "../lib/Switch.svelte";
  import { autoUpdate, checkForUpdate, setAutoUpdate, updates } from "../lib/updater.svelte";

  let {
    ov,
    roms,
    scenes,
    addingRom,
    onRoms,
    onAdd,
    onAddFiles,
    onAddFolder,
    onGoto,
  }: {
    ov: Overview;
    roms: RomView[];
    scenes: Partial<Record<Game, string>>;
    addingRom: boolean;
    onRoms: (list: RomView[]) => void;
    onAdd: (paths: string[]) => void;
    onAddFiles: () => void;
    onAddFolder: () => void;
    onGoto: (page: "versions" | "advanced" | "help") => void;
  } = $props();

  let theme = $state<LauncherTheme>(launcherTheme());
  let auto = $state(true);
  autoUpdate().then((on) => (auto = on)).catch(() => {});
  let speech = $state<SpeechView | null>(null);
  getSpeech().then((s) => (speech = s)).catch(() => {});
  let editor = $state(false);
  saveEditorOn().then((on) => (editor = on)).catch(() => {});
  let dropping = $state(false);

  // Files dropped on the window join the library.
  $effect(() => {
    let stop: (() => void) | undefined;
    let gone = false;
    getCurrentWebview()
      .onDragDropEvent((e) => {
        if (e.payload.type === "over" || e.payload.type === "enter") dropping = true;
        else if (e.payload.type === "leave") dropping = false;
        else if (e.payload.type === "drop") {
          dropping = false;
          onAdd(e.payload.paths);
        }
      })
      .then((f) => (gone ? f() : (stop = f)))
      .catch(() => {});
    return () => {
      gone = true;
      stop?.();
    };
  });

  // The games' order, then the languages, then what could not be read.
  const sorted = $derived(
    [...roms].sort(
      (a, b) =>
        (a.game ? GAMES.indexOf(a.game) : 9) - (b.game ? GAMES.indexOf(b.game) : 9) || a.language.localeCompare(b.language) || a.path.localeCompare(b.path),
    ),
  );
  const gameName = (r: RomView) => (r.game ? fullName(r.game) : "Unknown game");

  async function locate(r: RomView) {
    const p = await open({ multiple: false, title: `Locate ${fileName(r.path)}`, filters: [{ name: "DS ROM", extensions: ["nds"] }] });
    if (typeof p !== "string") return;
    try {
      onRoms(await locateRom(r.path, p));
    } catch (e) {
      toast(message(e), true);
    }
  }

  async function remove(r: RomView) {
    try {
      onRoms(await removeRom(r.path));
      announce(`${fileName(r.path)} removed from the list`);
      keepFocus(romsHead);
    } catch (e) {
      toast(message(e), true);
    }
  }

  // What each state of a ROM means: in the row and for a screen reader.
  const STATUS: Record<RomView["status"], [string, string]> = {
    verified: ["Verified", ""],
    modified: ["Modified", "Not a known dump (a hack, a translation or another revision). It plays, but some things may not work."],
    damaged: ["Damaged", "The file is incomplete. Dump the cartridge again."],
    unsupported: ["Unsupported", "eidos does not play this language yet."],
    missing: ["Missing", "The file was moved, renamed or deleted."],
  };
  let romsHead = $state<HTMLElement>();
  const fileName = (p: string) => p.split(/[\\/]/).pop() ?? p;

  async function switchEditor(on: boolean) {
    editor = on;
    try {
      await setSaveEditor(on);
    } catch (e) {
      editor = !on;
      toast(message(e), true);
    }
  }

  async function switchSpeech(on: boolean) {
    try {
      await setSpeech(on);
    } catch (e) {
      toast(message(e), true);
    }
    speech = await getSpeech();
    movesFocus(speech.on);
    if (speech.on && !speech.library) announce(speechMissing);
  }
  const speechMissing = $derived(
    speech ? `The speech library is missing. Get Prism and put ${speech.file} in the eidos folder, ${speech.folder}.` : "",
  );

  // until a game's title scene is made, the legendary from its ROM
  let covers = $state<Partial<Record<Game, string>>>({});
  $effect(() => {
    for (const { game: g } of roms)
      if (g && !scenes[g] && !covers[g]) coverArt(g).then((url) => url && (covers = { ...covers, [g]: url }));
  });

  async function checkNow() {
    announce("Checking for updates");
    await checkForUpdate(true);
    if (updates.state.kind === "current") toast("Launcher is up to date.");
    else if (updates.state.kind === "failed") toast(updates.state.message, true);
  }
</script>

<section class="sheet">
  <header class="head"><h1>Settings</h1></header>

  <div class="cols">
    <div class="panel" class:dropping>
      <div class="cap">
        <h2 class="section-label" bind:this={romsHead}>ROMs</h2>
        <span class="count">{roms.length || ""}</span>
      </div>
      <div class="list" role="list">
        {#each sorted as r (r.path)}
          {@const [word, why] = STATUS[r.status]}
          <div class="line rom" role="listitem">
            <span class="pic {r.game ?? ''}" aria-hidden="true" style:background-image={r.game && scenes[r.game] ? `url(${scenes[r.game]})` : undefined} style:background-position={r.game ? CARD_AT[r.game] : undefined}>{#if r.game && !scenes[r.game] && covers[r.game]}<img src={covers[r.game]} alt="" />{/if}</span>
            <div class="name">
              <b>{gameName(r)}</b>
              <small>{[r.language, r.inUse ? "In use" : ""].filter(Boolean).join(" · ")}</small>
              <small class="file" title={r.path}>{fileName(r.path)}</small>
            </div>
            <span class="badge {r.status === 'verified' ? 'ok' : 'bad'}" title={why || r.name || undefined}>{word}{#if why}<span class="sr-only">. {why}</span>{/if}</span>
            {#if r.status === "missing"}
              <button aria-label={`Locate ${fileName(r.path)}`} onclick={() => locate(r)}>Locate</button>
            {/if}
            <button class="quiet danger" onclick={() => remove(r)} title="Remove from the list" aria-label={`Remove ${fileName(r.path)} from the list`}><Icon name="trash" size={15} /></button>
          </div>
        {:else}
          <p class="none muted">No ROMs. Add your own dumps, or drop them here.</p>
        {/each}
      </div>
      <div class="foot">
        <button class="primary" disabled={addingRom} onclick={onAddFiles}><Icon name="plus" size={15} />{addingRom ? "Checking" : "Add ROM"}</button>
        {#if !MOBILE}<button disabled={addingRom} onclick={onAddFolder}><Icon name="folder" size={15} />Add folder</button>{/if}
      </div>
    </div>

    <div class="stack">
      <div class="panel">
        <div class="cap"><h2 class="section-label">Launcher</h2></div>
        <label class="line">
          <span class="name"><b>Theme</b></span>
          <select
            value={theme}
            onchange={(e) => {
              theme = e.currentTarget.value as LauncherTheme;
              setLauncherTheme(theme);
            }}
          >
            {#each LAUNCHER_THEMES as [value, label] (value)}<option {value}>{label}</option>{/each}
          </select>
        </label>
        <div class="line">
          <span class="name"><b>Save editor</b></span>
          <Switch checked={editor} label="Save editor" onset={switchEditor} />
        </div>
        {#if !MOBILE && speech?.shown}
          <div class="line">
            <span class="name">
              <b>Speak the game through my screen reader</b>
              <small id="speech-help">Reads menus, battles and the map aloud from the next launch, in all profiles.</small>
            </span>
            <Switch checked={speech.on} label="Speak the game through my screen reader" describedby="speech-help" onset={switchSpeech} />
          </div>
          {#if speech.on && !speech.library}
            <div class="line">
              <span class="name bad small">{speechMissing}</span>
              <button aria-label="Open the eidos folder for the speech library" onclick={() => showFolder("root")}>Open folder</button>
            </div>
          {/if}
        {/if}
      </div>

      <div class="panel">
        <div class="cap"><h2 class="section-label">Updates</h2></div>
        <div class="line">
          <span class="name">
            <b>Launcher {ov.launcherVersion}</b>
            <small
              >{updates.state.kind === "checking"
                ? "Checking for updates"
                : updates.state.kind === "current"
                  ? "Up to date"
                  : updates.state.kind === "failed"
                    ? updates.state.message
                    : ""}</small
            >
          </span>
          <button disabled={updates.state.kind === "checking"} onclick={checkNow}>Check</button>
        </div>
        <div class="line">
          <span class="name"><b>Update on start</b></span>
          <Switch checked={auto} label="Update on start" onset={(on) => ((auto = on), setAutoUpdate(on))} />
        </div>
        {#if !MOBILE}
          <div class="line">
            <span class="name"><b>Installed versions</b></span>
            <span class="value">{ov.installed.slice(0, 3).join(", ") || (ov.localOk ? "Local build" : "None")}</span>
            <button aria-label="Manage versions" onclick={() => onGoto("versions")}>Manage</button>
          </div>
        {/if}
      </div>

      <div class="panel">
        <div class="cap"><h2 class="section-label">More</h2></div>
        <div class="line">
          <span class="name"><b>Help</b></span>
          <button aria-label="Open Help" onclick={() => onGoto("help")}>Open</button>
        </div>
        {#if !MOBILE}
          <div class="line">
            <span class="name"><b>Advanced</b></span>
            <span class="value">Repository, token, mod index</span>
            <button aria-label="Open Advanced" onclick={() => onGoto("advanced")}>Open</button>
          </div>
        {/if}
      </div>
    </div>
  </div>
</section>

<style>
  .dropping {
    outline: 2px dashed var(--accent);
    outline-offset: -8px;
  }
  .stack .line {
    min-height: 2.9rem;
  }
  .none {
    text-align: center;
    padding: 2rem 0;
  }
  /* the game's title scene, or the cartridge's colour until it is made */
  .pic {
    flex: none;
    width: 4.6rem;
    height: 2.9rem;
    border: 2px solid var(--outline);
    border-radius: var(--radius-s);
    background-color: var(--panel-3);
    background-size: cover;
  }
  .pic img {
    display: block;
    width: 100%;
    height: 100%;
    object-fit: contain;
    image-rendering: pixelated;
  }
  .pic.black {
    background-color: #1b1b1f;
  }
  .pic.white {
    background-color: #ececea;
  }
  .pic.black2 {
    background-color: #123a6e;
  }
  .pic.white2 {
    background-color: #ececea;
  }
  .rom .name small {
    line-height: 1.3;
  }
  .rom .file {
    color: var(--faint);
    white-space: nowrap;
  }
</style>
