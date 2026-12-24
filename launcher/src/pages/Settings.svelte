<script lang="ts">
  import { MOBILE } from "../lib/platform";
  import { open } from "@tauri-apps/plugin-dialog";
  import { getCurrentWebview } from "@tauri-apps/api/webview";
  import { LAUNCHER_THEMES, launcherTheme, setLauncherTheme, type LauncherTheme } from "../lib/theme";
  import { announce, keepFocus, movesFocus, toast } from "../lib/announce";
  import {
    addRoms,
    getSettings,
    getSpeech,
    locateRom,
    message,
    openFolder,
    removeRom,
    romLibrary,
    saveEditorOn,
    saveSettings,
    setSpeech,
    setSaveEditor,
    type Overview,
    type SpeechView,
    type RomView,
  } from "../lib/backend";
  import Icon from "../lib/Icon.svelte";
  import { autoUpdate, checkForUpdate, preReleases, setAutoUpdate, setPreReleases, updates } from "../lib/updater.svelte";

  let { ov, onRefresh }: { ov: Overview; onRefresh: () => Promise<void> | void } = $props();

  let theme = $state<LauncherTheme>(launcherTheme());
  let repo = $state("");
  let indexUrl = $state("");
  let localBuild = $state("");
  let tokenSet = $state(false);
  // Empty field keeps the saved token; "clear" removes it.
  let token = $state("");
  let clearToken = $state(false);
  let auto = $state(true);
  autoUpdate().then((on) => (auto = on));
  let pre = $state(false);
  preReleases().then((on) => (pre = on));
  let speech = $state<SpeechView | null>(null);
  getSpeech().then((s) => (speech = s)).catch(() => {});
  let editor = $state(false);
  saveEditorOn().then((on) => (editor = on));
  let roms = $state<RomView[]>([]);
  let adding = $state(false);
  let dropping = $state(false);

  $effect(() => {
    getSettings().then((s) => {
      repo = s.repo;
      indexUrl = s.indexUrl;
      localBuild = s.localBuild ?? "";
      tokenSet = s.tokenSet;
    });
    romLibrary().then((r) => (roms = r)).catch((e) => toast(message(e), true));
  });

  // Files dropped on the window join the library.
  $effect(() => {
    let stop: (() => void) | undefined;
    getCurrentWebview()
      .onDragDropEvent((e) => {
        if (e.payload.type === "over" || e.payload.type === "enter") dropping = true;
        else if (e.payload.type === "leave") dropping = false;
        else if (e.payload.type === "drop") {
          dropping = false;
          add(e.payload.paths);
        }
      })
      .then((f) => (stop = f))
      .catch(() => {});
    return () => stop?.();
  });

  const gameName = (r: RomView) =>
    r.game === "black" ? "Pokémon Black" : r.game === "white" ? "Pokémon White" : "Unknown game";

  async function add(paths: string[]) {
    if (paths.length === 0) return;
    adding = true;
    announce("Verifying ROMs");
    try {
      const r = await addRoms(paths);
      roms = r.library;
      if (r.refused.length) toast(r.refused.join("\n"), true);
      else if (r.added) toast(r.added === 1 ? "ROM added." : `${r.added} ROMs added.`);
    } catch (e) {
      toast(message(e), true);
    } finally {
      adding = false;
    }
  }

  async function addFiles() {
    const p = await open({ multiple: true, title: "Add ROMs", filters: [{ name: "DS ROM", extensions: ["nds"] }] });
    if (p) await add(Array.isArray(p) ? p : [p]);
  }

  async function addFolder() {
    const p = await open({ directory: true, multiple: false, title: "Select ROM folder" });
    if (typeof p === "string") await add([p]);
  }

  async function locate(r: RomView) {
    const p = await open({ multiple: false, title: `Locate ${fileName(r.path)}`, filters: [{ name: "DS ROM", extensions: ["nds"] }] });
    if (typeof p !== "string") return;
    try {
      roms = await locateRom(r.path, p);
    } catch (e) {
      toast(message(e), true);
    }
  }

  async function remove(r: RomView) {
    try {
      roms = await removeRom(r.path);
      announce(`${fileName(r.path)} removed from the list`);
      keepFocus(romsHead);
    } catch (e) {
      toast(message(e), true);
    }
  }

  // Why a ROM is not "Verified": the badge says it only when the mouse rests on it.
  const STATUS_WHY: Record<string, string> = {
    modified: "Not a known dump (a hack, a translation or another revision). It plays, but some things may not work.",
    damaged: "Damaged or trimmed dump. Dump the cartridge again.",
    unsupported: "eidos does not play this language yet.",
  };
  let romsHead = $state<HTMLElement>();

  const fileName = (p: string) => p.split(/[\\/]/).pop() ?? p;

  async function pickBuild() {
    const path = await open({ directory: true, multiple: false, title: "Select local build folder" });
    if (typeof path === "string") localBuild = path;
  }

  async function save() {
    try {
      const s = await saveSettings({
        repo,
        token: clearToken ? "" : token ? token : null,
        indexUrl,
        localBuild: localBuild || null,
      });
      tokenSet = s.tokenSet;
      token = "";
      clearToken = false;
      await onRefresh();
      toast("Saved.");
    } catch (e) {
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

  async function checkNow() {
    announce("Checking for updates");
    await checkForUpdate(true);
    if (updates.state.kind === "current") toast("Launcher is up to date.");
    else if (updates.state.kind === "failed") toast(updates.state.message, true);
  }
</script>

<section class="page settings">
  <header class="page-head">
    <h1>Settings</h1>
  </header>

  {#if !MOBILE && speech}
  <!-- first on the page: whoever needs it hears it before anything else -->
  <div class="sec-access">
    <h2 class="section-label">Accessibility</h2>
    <div class="window block">
      <div>
        <label class="inline check">
          <input
            type="checkbox"
            role="switch"
            aria-describedby="speech-help"
            checked={speech.on}
            onchange={(e) => switchSpeech(e.currentTarget.checked)}
          />
          Speak the game through my screen reader
        </label>
        <p class="muted small help" id="speech-help">For blind players: menus, battles and the map are read aloud. For all profiles, from the next start.</p>
      </div>
      {#if speech.on && !speech.library}
        <div class="inline missing">
          <p class="bad small grow">{speechMissing}</p>
          <button aria-label="Open the eidos folder for the speech library" onclick={() => openFolder("root")}><Icon name="folder" size={15} />Open folder</button>
        </div>
      {/if}
    </div>
  </div>
  {/if}

  <div class="sec-appearance">
    <h2 class="section-label">General</h2>
    <div class="window block general">
      <label class="theme-picker">
        <span class="muted">Theme</span>
        <select
          value={theme}
          onchange={(e) => {
            theme = (e.currentTarget as HTMLSelectElement).value as LauncherTheme;
            setLauncherTheme(theme);
          }}
        >
          {#each LAUNCHER_THEMES as [value, label]}<option {value}>{label}</option>{/each}
        </select>
      </label>
      <label class="inline check">
        <input
          type="checkbox"
          bind:checked={editor}
          onchange={() =>
            setSaveEditor(editor).catch((e) => {
              editor = !editor;
              toast(message(e), true);
            })}
        />
        Save editor
      </label>
    </div>
  </div>

  <div class="sec-roms">
    <h2 class="section-label" bind:this={romsHead}>ROMs</h2>
    <div class="window block" class:dropping>
      {#if roms.length === 0}
        <div class="empty muted">No ROMs yet. Add your own dumps of Pokémon Black or White, or drop them here.</div>
      {:else}
        <div class="roms scroll" role="list">
          {#each roms as r (r.path)}
            <div class="inline rom" role="listitem">
              <span class="cart {r.game ?? ''}" aria-hidden="true"></span>
              <div class="grow">
                <div class="inline head">
                  <span class="title">{gameName(r)}</span>
                  <span class="badge">{r.language}</span>
                  {#if r.inUse}<span class="badge accent">In use</span>{/if}
                </div>
                <div class="muted small path" title={r.path}>{fileName(r.path)}</div>
              </div>
              {#if r.status === "verified"}
                <span class="badge ok" title={r.name ?? ""}>Verified</span>
              {:else if r.status === "modified"}
                <span class="badge bad" title={STATUS_WHY.modified}>Modified<span class="sr-only">. {STATUS_WHY.modified}</span></span>
              {:else if r.status === "damaged"}
                <span class="badge bad" title={STATUS_WHY.damaged}>Damaged<span class="sr-only">. {STATUS_WHY.damaged}</span></span>
              {:else if r.status === "unsupported"}
                <span class="badge bad" title={STATUS_WHY.unsupported}>Unsupported<span class="sr-only">. {STATUS_WHY.unsupported}</span></span>
              {:else}
                <span class="badge bad">Missing</span>
                <button aria-label={`Locate ${fileName(r.path)}`} onclick={() => locate(r)}><Icon name="folder" size={15} />Locate</button>
              {/if}
              <button class="quiet" onclick={() => remove(r)} title="Remove from list" aria-label={`Remove ${fileName(r.path)} from list`}><Icon name="trash" size={15} /></button>
            </div>
          {/each}
        </div>
      {/if}
      <div class="inline buttons">
        <span class="muted small grow">ROMs are verified against known good dumps.</span>
        {#if !MOBILE}<button disabled={adding} onclick={addFolder}><Icon name="folder" size={15} />Add folder</button>{/if}
        <button class="primary" disabled={adding} onclick={addFiles}><Icon name="plus" size={15} />{adding ? "Verifying" : "Add ROMs"}</button>
      </div>
    </div>
  </div>

  <div class="sec-updates">
    <h2 class="section-label">Updates</h2>
    <div class="window block">
      <div class="inline">
        <div class="grow">
          <div class="title">Launcher {ov.launcherVersion}</div>
          <div class="muted small">
            {#if updates.state.kind === "checking"}Checking for updates
            {:else if updates.state.kind === "current"}Up to date
            {:else if updates.state.kind === "failed"}{updates.state.message}
{/if}
          </div>
        </div>
        <button disabled={updates.state.kind === "checking"} onclick={checkNow}><Icon name="refresh" size={15} />Check now</button>
      </div>
      <label class="inline check">
        <input type="checkbox" bind:checked={auto} onchange={() => setAutoUpdate(auto)} />
        Update on startup
      </label>
      <label class="inline check">
        <input type="checkbox" bind:checked={pre} onchange={() => setPreReleases(pre)} />
        Show pre-releases in Versions
      </label>
    </div>
  </div>

  {#if !MOBILE}
  <div class="sec-downloads">
    <h2 class="section-label">Downloads</h2>
    <div class="window block scroll">
      <label class="field">
        <span>Release repository</span>
        <input bind:value={repo} placeholder="owner/name" />
      </label>
      <label class="field">
        <span>GitHub token {tokenSet ? "(saved)" : ""}</span>
        <input type="password" aria-label={tokenSet ? "GitHub token (saved)" : "GitHub token"} aria-describedby="token-hint" bind:value={token} placeholder="Private repositories only" autocomplete="off" />
        {#if tokenSet}
          <span class="inline check"><input type="checkbox" aria-label="Remove saved token" bind:checked={clearToken} /> Remove saved token</span>
        {/if}
        <span class="hint" id="token-hint">Stored in plain text in the launcher settings file.</span>
      </label>
      <label class="field">
        <span>Local build folder</span>
        <span class="inline">
          <input class="grow" aria-label="Local build folder" bind:value={localBuild} placeholder="Folder containing eidos.exe or eidos_boot.exe" />
          <button aria-label="Choose local build folder" onclick={pickBuild}><Icon name="folder" size={15} />Choose</button>
        </span>
      </label>
      <label class="field">
        <span>Mod index URL</span>
        <input bind:value={indexUrl} placeholder="Leave empty to disable" />
      </label>
      <div class="inline buttons">
        <button class="quiet outlined" onclick={() => openFolder("root")}><Icon name="folder" size={15} />Open eidos folder</button>
        <div class="grow"></div>
        <button class="primary" onclick={save}><Icon name="check" size={15} />Save</button>
      </div>
    </div>
  </div>
  {/if}
</section>

<style>
  .theme-picker {
    display: flex;
    align-items: center;
    gap: 0.4rem;
  }

  /* A wide window: the ROM list down the left, the other settings on the
     right, so the page fits without scrolling. */
  @media (min-width: 1000px) {
    .settings {
      display: grid;
      grid-template-columns: minmax(0, 1.25fr) minmax(0, 1fr);
      grid-template-rows: auto auto auto minmax(0, 1fr);
      column-gap: 1.25rem;
    }
    .settings > :global(header) {
      grid-column: 1 / -1;
    }
    .sec-roms {
      grid-column: 1;
      grid-row: 2 / 5;
    }
    /* (with the switch over the ROMs, the right side stays as it is) */
    .sec-access {
      grid-column: 1;
      grid-row: 2;
    }
    .sec-access ~ .sec-roms {
      grid-row: 3 / 5;
    }
    .sec-appearance,
    .sec-updates,
    .sec-downloads {
      grid-column: 2;
    }
  }
  .page {
    max-width: 40rem;
  }
  .block {
    display: flex;
    flex-direction: column;
    gap: 1rem;
    --pad-x: 1.2rem;
    padding: 1.1rem var(--pad-x);
  }
  .help,
  .missing p {
    margin: 0.35rem 0 0;
    overflow-wrap: anywhere;
  }
  .general {
    flex-direction: row;
    flex-wrap: wrap;
    align-items: center;
    gap: 0.8rem 2rem;
  }
  .title {
    font-weight: 600;
  }
  .rom .grow {
    min-width: 0;
  }
  .roms {
    display: flex;
    flex-direction: column;
  }
  .rom {
    gap: 0.7rem;
    padding: 0.55rem 0;
  }
  .rom + .rom {
    border-top: 1px solid var(--line);
  }
  .head {
    gap: 0.45rem;
  }
  /* the cartridge's colour: Black's dark shell, White's light one */
  .cart {
    flex: none;
    width: 0.8rem;
    height: 2.1rem;
    border-radius: 0.2rem;
    border: 1px solid var(--line-strong);
    background: var(--panel);
  }
  .cart.black {
    background: #1b1b1f;
  }
  .cart.white {
    background: #ececea;
  }
  .empty {
    padding: 1.2rem 0;
    text-align: center;
  }
  .dropping {
    outline: 2px dashed var(--accent);
    outline-offset: -6px;
  }
  .path {
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .check {
    gap: 0.6rem;
    color: var(--ink);
    font-size: 0.9rem;
  }
  .buttons {
    border-top: 1px solid var(--line);
    padding-top: 1rem;
    flex-wrap: wrap;
  }
  .buttons > .grow {
    flex: 1 1 14rem;
  }
  /* Save stays in sight at the foot of its card while the fields above it
     scroll */
  .scroll > .buttons {
    position: sticky;
    bottom: -1.1rem;
    margin: 0 -1.2rem -1.1rem;
    padding: 1rem 1.2rem 1.1rem;
    background: var(--panel);
    border-radius: 0 0 var(--radius) var(--radius);
  }
</style>
