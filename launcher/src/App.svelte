<script lang="ts">
  import { onMount, tick } from "svelte";
  import { listen } from "@tauri-apps/api/event";
  import { open } from "@tauri-apps/plugin-dialog";
  import { announce, keepFocus, toast } from "./lib/announce";
  import { getCurrentWindow } from "@tauri-apps/api/window";
  import {
    addRoms,
    gameOf,
    importOldSaves,
    knownRemote,
    listRemote,
    tidySaves,
    message,
    oldSavesPending,
    overview,
    play,
    romLibrary,
    takePendingJoin,
    titleArt,
    versionLabel,
    type Overview,
    type Remote,
    type RomView,
  } from "./lib/backend";
  import { GAMES, JOINABLE, LOOK, shortName, type Game } from "./lib/games";
  import { setGameTheme } from "./lib/theme";
  import Icon from "./lib/Icon.svelte";
  import News from "./lib/News.svelte";
  import { MOBILE } from "./lib/platform";
  import { startPadNav } from "./lib/padnav";
  import { checkForUpdate, updates } from "./lib/updater.svelte";
  import Games from "./pages/Games.svelte";
  import ProfileWindow from "./pages/ProfileWindow.svelte";
  import Versions from "./pages/Versions.svelte";
  import Mods from "./pages/Mods.svelte";
  import ProfilePick from "./lib/ProfilePick.svelte";
  import Settings from "./pages/Settings.svelte";
  import Advanced from "./pages/Advanced.svelte";
  import Help from "./pages/Help.svelte";
  import Editor from "./pages/Editor.svelte";
  import { closeEditor, editor, leaveEditor, openEditor, save as saveEdits, unsaved } from "./lib/editor.svelte";

  // Three pages in the header; the others open from them and lead back.
  type Page = "games" | "editor" | "mods" | "settings" | "versions" | "advanced" | "help";
  const TITLE: Record<Page, string> = {
    games: "Games",
    editor: "Save editor",
    mods: "Mods",
    settings: "Settings",
    versions: "Versions",
    advanced: "Advanced",
    help: "Help",
  };
  const HEAD: Page[] = ["games", "mods", "settings"];
  const headOf = (p: Page): Page =>
    p === "editor" ? "games" : p === "versions" || p === "advanced" || p === "help" ? "settings" : p;
  const KEY = "eidos-launcher.profile";

  let ov = $state<Overview | null>(null);
  let failure = $state<string | null>(null);
  let page = $state<Page>(firstPage());
  let selected = $state(read());
  let inviteCode = $state<string | null>(null);
  let inviteProfile = $state("");
  let inviteDialog = $state<HTMLDialogElement>();

  // The development preview opens a page from the address (?page=mods).
  function firstPage(): Page {
    const p = new URLSearchParams(location.search).get("page");
    return p && p in TITLE && p !== "editor" ? (p as Page) : "games";
  }

  function read(): string {
    try {
      return localStorage.getItem(KEY) ?? "Black";
    } catch {
      return "Black";
    }
  }

  function select(name: string) {
    selected = name;
    try {
      localStorage.setItem(KEY, name);
    } catch {
      /* the choice is only remembered when storage works */
    }
  }

  async function refresh() {
    try {
      ov = await overview();
      if (!ov.profiles.some((p) => p.name === selected)) select("Black");
      settle();
    } catch (e) {
      failure = message(e);
    }
  }

  async function showInvite(code: string) {
    inviteCode = code;
    inviteProfile = (inviteProfiles.find((p) => p.name === selected) ?? inviteProfiles[0])?.name ?? "";
    await tick(); // the dialog is filled before it takes the focus
    inviteDialog?.showModal();
  }

  async function join() {
    if (!inviteCode) return;
    // the game about to start may write the save the editor has open
    if (editor.view && editor.profile === inviteProfile) {
      inviteDialog?.close();
      leaveEditor(() => {
        page = "games";
        inviteDialog?.showModal();
      });
      return;
    }
    try {
      await play(inviteProfile, inviteCode, ov?.profiles.find((p) => p.name === inviteProfile)?.layout === "classic" ? "classic" : "one");
      inviteDialog?.close();
      await refresh();
    } catch (e) {
      toast(message(e), true);
    }
  }

  // The save editor (Settings, off until turned on) takes the page's place.
  // Every way out of it asks about changes that are not saved.
  function goTo(p: Page) {
    if (page === "editor" && p !== "editor") leaveEditor(() => void goto(p));
    else void goto(p);
  }

  async function edit(slot: number) {
    try {
      await openEditor(selected, slot);
      part = null;
      await goto("editor");
    } catch (e) {
      toast(message(e), true);
    }
  }

  let leaveDialog = $state<HTMLDialogElement>();
  let leavingNow = $state(false);
  $effect(() => {
    if (editor.leaving && !leaveDialog?.open) leaveDialog?.showModal();
  });

  function leave() {
    const go = editor.leaving;
    leaveDialog?.close();
    closeEditor();
    go?.();
  }

  async function saveAndLeave() {
    leavingNow = true;
    const done = await saveEdits();
    leavingNow = false;
    if (done) leave();
    else leaveDialog?.close();
  }

  // The saves of a plain eidos from before the game profiles: imported
  // once, by the game itself, while a window says so.  Then each profile's
  // saves put in order (the game's tidy step).  At launch, and again when a
  // version is installed: the game that does them may have just come.
  let importing = $state(false);

  async function saveChores() {
    try {
      if (await oldSavesPending()) {
        importing = true;
        announce("Importing saves from your previous eidos install");
        const note = await importOldSaves();
        importing = false;
        if (note) toast(note);
      }
      for (const note of await tidySaves()) toast(note);
      await refresh();
    } catch (e) {
      importing = false;
      toast(message(e), true);
    }
  }

  // Another page: its name is said, and the focus goes to its heading when
  // the control that had it went with the page before (a controller's
  // shoulder buttons, a button that leads to another page).  A press on the
  // page list keeps its place there.
  let main = $state<HTMLElement>();
  async function goto(to: Page) {
    if (to === page) return;
    page = to;
    announce(`${TITLE[to]} page`);
    await tick();
    await keepFocus(main?.querySelector<HTMLElement>("h1"));
  }

  // A game that starts or closes: the page only shows it in a corner.
  let wasRunning: string[] | null = null;
  $effect(() => {
    if (!ov) return;
    const now = ov.running;
    for (const name of now) if (wasRunning && !wasRunning.includes(name)) announce(`${name} is running`);
    for (const name of wasRunning ?? []) if (!now.includes(name)) announce(`${name} closed`);
    wasRunning = [...now];
  });

  // The launcher's own update, over everything: its steps, and each quarter
  // of the download.
  let saidUpdate = "";
  $effect(() => {
    const s = updates.state;
    if (!updates.overlay || (s.kind !== "downloading" && s.kind !== "installing")) return;
    const part = percent === null ? 0 : Math.floor(percent / 25) * 25;
    const say =
      s.kind === "installing"
        ? `Installing launcher ${s.version}`
        : part > 0
          ? `${part}%`
          : `Updating launcher: downloading version ${s.version}`;
    if (say !== saidUpdate) announce(say);
    saidUpdate = say;
  });

  onMount(() => {
    refresh();
    loadRoms();
    loadRemote();
    saveChores();
    // The launcher's own update, once per launch; a failure only reports.
    checkForUpdate().then(() => {
      if (updates.state.kind === "failed" && !updates.state.quiet) toast(updates.state.message, true);
    });
    const stops: Promise<() => void>[] = [
      listen("running-changed", refresh),
      listen("version-installed", () => {
        saveChores();
        loadRemote(true);
        drawTitles();
      }),
      listen<string>("start-failed", (e) => toast(e.payload, true)),
      listen<string>("invite", async (e) => {
        await takePendingJoin();
        await refresh();
        showInvite(e.payload);
      }),
    ];
    takePendingJoin().then((code) => {
      if (code) showInvite(code);
    });
    // a controller or the keyboard moves through the page (#31)
    const stopNav = startPadNav({
      page: (step) => {
        goTo(HEAD[(HEAD.indexOf(headOf(page)) + step + HEAD.length) % HEAD.length]);
      },
      back: () => goTo(headOf(page) === page ? "games" : headOf(page)),
    });
    // closing the window asks too
    const stopClose = getCurrentWindow().onCloseRequested((e) => {
      if (!unsaved()) return;
      e.preventDefault();
      leaveEditor(() => void getCurrentWindow().destroy());
    });
    return () => {
      stopClose.then((stop) => stop());
      stops.forEach((s) => s.then((stop) => stop()));
      stopNav();
    };
  });

  // The window over the Games page: one part of the chosen profile.
  let part = $state<"saves" | "mods" | "options" | null>(null);

  const current = $derived(ov?.profiles.find((p) => p.name === selected));

  // The player's games: those with a ROM in the library, whatever its state
  // (a missing file is still their game, and its page says what is wrong).
  let roms = $state<RomView[] | null>(null);
  const own = $derived<Game[]>(roms ? GAMES.filter((g) => roms!.some((r) => r.game === g)) : []);
  const game = $derived<Game>(current ? gameOf(current) : "black");
  const inviteProfiles = $derived(ov?.profiles.filter((p) => own.includes(gameOf(p)) && JOINABLE.includes(gameOf(p))) ?? []);

  // The look follows the chosen game (unless Settings has a fixed theme);
  // without a game it is the dark one.
  $effect(() => {
    if (roms) setGameTheme(own.length ? LOOK[game] : "dark");
  });

  // The chosen profile is always one of a game the player has.
  function settle() {
    if (!ov || !roms || !own.length || !ov.profiles.length) return;
    const p = ov.profiles.find((x) => x.name === selected);
    if (p && own.includes(gameOf(p))) return;
    pickGame(own[0]);
  }

  async function loadRoms() {
    try {
      setRoms(await romLibrary());
    } catch (e) {
      roms = [];
      toast(message(e), true);
    }
  }

  function setRoms(list: RomView[]) {
    roms = list;
    settle();
    drawTitles();
  }

  // The title scenes, each made once from the player's ROM by the game
  // itself; the legendary stands there until it is.
  let scenes = $state<Partial<Record<Game, string>>>({});
  function drawTitles() {
    for (const g of own) titleArt(g).then((url) => url && (scenes = { ...scenes, [g]: url }));
  }

  // The profile each game was last used with.
  const LAST = "eidos-launcher.profile-of.";
  function lastOf(g: Game): string {
    let name: string | null = null;
    try {
      name = localStorage.getItem(LAST + g);
    } catch {
      /* the game's own profile then */
    }
    const mine = ov?.profiles.filter((p) => gameOf(p) === g) ?? [];
    return (mine.find((p) => p.name === name) ?? mine.find((p) => p.own) ?? mine[0])?.name ?? selected;
  }
  function pickGame(g: Game) {
    const name = lastOf(g);
    if (page === "editor" && name !== editor.profile) {
      leaveEditor(() => {
        page = "games";
        select(name);
      });
      return;
    }
    select(name);
  }

  let addingRom = $state(false);
  async function addPaths(paths: string[]) {
    if (!paths.length || addingRom) return;
    addingRom = true;
    announce("Checking ROMs");
    try {
      const before = own.slice();
      const r = await addRoms(paths);
      setRoms(r.library);
      await refresh();
      if (r.refused.length) toast(r.refused.join("\n"), true);
      else if (r.added) toast(r.added === 1 ? "ROM added." : `${r.added} ROMs added.`);
      else toast("Those ROMs are already in the list.");
      const fresh = own.find((g) => !before.includes(g));
      if (fresh) pickGame(fresh);
    } catch (e) {
      toast(message(e), true);
    } finally {
      addingRom = false;
    }
  }
  async function addRomFiles() {
    const p = await open({ multiple: true, title: "Add ROM", filters: [{ name: "DS ROM", extensions: ["nds"] }] });
    if (p) await addPaths(Array.isArray(p) ? p : [p]);
  }
  async function addRomFolder() {
    const p = await open({ directory: true, multiple: false, title: "Add folder of ROMs" });
    if (typeof p === "string") await addPaths([p]);
  }

  // The releases: the newest version's number in the header and its notes.
  let remote = $state<Remote[] | null>(knownRemote());
  let remoteFailed = $state(false);
  async function loadRemote(fresh = false) {
    remoteFailed = false;
    try {
      remote = await listRemote(fresh);
    } catch {
      remoteFailed = remote === null;
    }
  }
  let newsDialog = $state<HTMLDialogElement>();
  const percent = $derived.by(() => {
    const s = updates.state;
    return s.kind === "downloading" && s.total ? Math.min(100, Math.round((s.done / s.total) * 100)) : null;
  });
</script>

{#if failure}
  <div class="state"><p class="bad" role="alert">{failure}</p></div>
{:else}
  <!-- The frame shows at once; the page fills in when the overview comes. -->
  <div class="shell">
    <header class="top">
      <span class="brand">eidos</span>
      <nav aria-label="Pages">
        {#each HEAD as id (id)}
          <button
            class="tab"
            aria-current={headOf(page) === id ? "page" : undefined}
            disabled={id === "mods" && roms !== null && !own.length}
            onclick={() => goTo(id)}
          >
            <Icon name={id === "games" ? "play" : id} size={18} />{TITLE[id]}
          </button>
        {/each}
      </nav>
      <span class="grow"></span>
      {#if page === "games" && own.length > 0 && own.length < GAMES.length}
        <button class="quiet plain" disabled={addingRom} onclick={addRomFiles}><Icon name="plus" size={15} />{addingRom ? "Checking" : "Add ROM"}</button>
      {/if}
      <button class="quiet plain version" title="What's new" onclick={() => newsDialog?.showModal()}>
        {ov?.installed[0] ?? (ov?.localOk ? "Local build" : "What's new")}
      </button>
    </header>
    <main class:ready={ov !== null && roms !== null} bind:this={main}>
      {#if !ov || !roms}
        <div aria-busy="true"></div>
      {:else if page === "games"}
        <Games
          {ov}
          {roms}
          {own}
          {scenes}
          {selected}
          {current}
          {game}
          {remote}
          {remoteFailed}
          {addingRom}
          onSelect={select}
          profileFor={lastOf}
          onPick={pickGame}
          onRefresh={refresh}
          onRemote={loadRemote}
          onNews={() => newsDialog?.showModal()}
          onGoto={goTo}
          onOpen={(p) => (part = p)}
          onAddFiles={addRomFiles}
          onAddFolder={addRomFolder}
          onDropped={addPaths}
        />
      {:else if page === "editor"}
        <Editor onDone={() => void goto("games").then(() => (part = "saves"))} />
      {:else if page === "mods"}
        <Mods {ov} {own} {scenes} {selected} onSelect={select} />
      {:else if page === "versions"}
        <Versions {ov} onRefresh={refresh} onBack={() => goTo("settings")} />
      {:else if page === "advanced"}
        <Advanced onRefresh={refresh} onBack={() => goTo("settings")} />
      {:else if page === "help"}
        <Help {ov} {own} {selected} onBack={() => goTo("settings")} />
      {:else}
        <Settings {ov} {roms} {scenes} {addingRom} onRoms={setRoms} onAdd={addPaths} onAddFiles={addRomFiles} onAddFolder={addRomFolder} onGoto={goTo} />
      {/if}
    </main>
  </div>
{/if}

<dialog bind:this={newsDialog} class="modal news" aria-label="What's new">
  <News {remote} failed={remoteFailed} onRetry={() => loadRemote(true)} />
  <div class="buttons"><button onclick={() => newsDialog?.close()}>Close</button></div>
</dialog>

{#if updates.overlay}
  <div class="updating">
    <div class="window box">
      {#if updates.state.kind === "downloading"}
        <h2>Updating launcher</h2>
        <p class="muted">Downloading version {updates.state.version}</p>
        <div class="bar" role="progressbar" aria-label="Download" aria-valuemin="0" aria-valuemax="100" aria-valuenow={percent ?? undefined}><div class="fill" style:width="{percent ?? 30}%" class:moving={percent === null}></div></div>
      {:else if updates.state.kind === "installing"}
        <h2>Updating launcher</h2>
        <p class="muted">Installing version {updates.state.version}</p>
        <div class="bar"><div class="fill moving" style:width="30%"></div></div>
      {/if}
    </div>
  </div>
{/if}

{#if importing}
  <div class="updating">
    <div class="window box">
      <h2>Importing saves</h2>
      <p class="muted">Copying saves from your previous eidos install into profiles</p>
      <div class="bar"><div class="fill moving" style:width="30%"></div></div>
    </div>
  </div>
{/if}

{#if part && ov && roms && current}
  <ProfileWindow
    {part}
    {ov}
    {roms}
    {current}
    onSelect={select}
    onRefresh={refresh}
    onClose={() => {
      part = null;
      refresh();
    }}
    onGetMods={() => goTo("mods")}
    onEdit={edit}
  />
{/if}

<dialog bind:this={leaveDialog} class="modal" aria-labelledby="leave-title" aria-describedby="leave-text" onclose={() => (editor.leaving = null)}>
  <h2 id="leave-title">Save your changes?</h2>
  <p class="muted" id="leave-text">Save {editor.slot} has unsaved changes.</p>
  <div class="buttons">
    <button class="quiet" onclick={() => leaveDialog?.close()}>Keep editing</button>
    <button class="danger" disabled={leavingNow} onclick={leave}>Discard</button>
    <button class="primary" disabled={leavingNow} onclick={saveAndLeave}>Save</button>
  </div>
</dialog>

<dialog bind:this={inviteDialog} class="modal" aria-labelledby="invite-title" aria-describedby="invite-text">
  {#if ov && inviteCode}
    <h2 id="invite-title">Join game {inviteCode}</h2>
    <p class="muted" id="invite-text">{inviteProfiles.length ? "Both players need the same version." : "Add a Black or White ROM first, then open the invite link again."}</p>
    {#if inviteProfiles.length}
    <div class="field" style="margin-top: 1rem">
      <span>Profile</span>
      <ProfilePick {ov} profiles={inviteProfiles} {scenes} selected={inviteProfile} onSelect={(name) => (inviteProfile = name)} note={(p) => versionLabel(p.version)} wide />
    </div>
    {/if}
    <div class="buttons">
      <button class="quiet" onclick={() => inviteDialog?.close()}>Cancel</button>
      {#if inviteProfiles.length}
        <button class="primary" disabled={ov.running.includes(inviteProfile)} onclick={join}>{ov.running.includes(inviteProfile) ? "Running" : "Join"}</button>
      {/if}
    </div>
  {/if}
</dialog>

<style>
  .state {
    display: grid;
    place-items: center;
    height: 100%;
  }
  .shell {
    display: grid;
    grid-template-rows: auto minmax(0, 1fr);
    height: 100%;
  }
  .top {
    display: flex;
    align-items: center;
    gap: 0.4rem;
    height: 3.5rem;
    padding: 0 1.1rem;
    background: var(--panel);
    border-bottom: 2px solid var(--outline);
  }
  .brand {
    font-size: 1.2rem;
    font-weight: 700;
    letter-spacing: 0.01em;
    margin-right: 1.25rem;
  }
  nav {
    display: flex;
    gap: 0.4rem;
  }
  .tab {
    height: 2.25rem;
    padding: 0 1rem;
    background: none;
    border-color: transparent;
    box-shadow: none;
  }
  .tab :global(svg) {
    display: none;
  }
  .tab:hover:not(:disabled, [aria-current]) {
    background: var(--panel-3);
    border-color: transparent;
  }
  .tab[aria-current] {
    color: var(--accent-ink);
    background: linear-gradient(90deg, var(--accent), var(--accent-dark));
    border-color: var(--outline);
  }
  .plain {
    color: var(--muted);
    font-weight: 500;
    padding: 0.3rem 0.6rem;
  }
  .version {
    font-variant-numeric: tabular-nums;
  }
  .news {
    width: min(40rem, calc(100vw - 2rem));
  }
  .news[open] {
    display: flex;
    flex-direction: column;
    max-height: min(36rem, calc(100vh / var(--scale, 1) - 3rem));
  }
  /* The window never scrolls: each page fits it, and its lists scroll
     inside their panels (launcher.css, .page). */
  main {
    min-width: 0;
    min-height: 0;
    overflow: hidden;
    display: flex;
    flex-direction: column;
    padding: 1.1rem;
  }
  @media (max-height: 600px) {
    main {
      padding: 0.75rem;
    }
  }
  main > :global(*) {
    flex: 1 1 auto;
    min-height: 0;
  }
  /* the page fades in once, when its data has come */
  main.ready > :global(*) {
    animation: page-in 0.15s ease-out;
  }
  @keyframes page-in {
    from {
      opacity: 0;
    }
  }
  @media (prefers-reduced-motion: reduce) {
    main.ready > :global(*) {
      animation: none;
    }
  }
  /* A phone: the page list becomes a bar along the bottom, in thumb's
     reach. */
  @media (max-width: 640px) {
    .shell {
      padding-top: env(safe-area-inset-top);
    }
    .brand {
      margin-right: 0;
    }
    .top {
      height: 3rem;
      padding: 0 0.75rem;
    }
    nav {
      position: fixed;
      z-index: 10;
      left: 0;
      right: 0;
      bottom: 0;
      gap: 0;
      background: var(--panel);
      border-top: 2px solid var(--outline);
      padding: 0.35rem 0.25rem calc(0.35rem + env(safe-area-inset-bottom));
    }
    .tab {
      flex: 1;
      height: 3rem;
      flex-direction: column;
      justify-content: center;
      gap: 0.1rem;
      font-size: 0.75rem;
    }
    .tab :global(svg) {
      display: block;
    }
    main {
      padding: 0.75rem 0.75rem calc(4.5rem + env(safe-area-inset-bottom));
    }
  }
  .updating {
    position: fixed;
    inset: 0;
    display: grid;
    place-items: center;
    background: rgba(0, 0, 0, 0.5);
    z-index: 50;
  }
  .box {
    width: min(26rem, calc(100vw - 2rem));
    padding: 1.5rem;
    display: flex;
    flex-direction: column;
    gap: 0.5rem;
  }
  .box h2 {
    margin: 0;
    font-size: 1.15rem;
  }
  .bar {
    height: 6px;
    border-radius: 999px;
    background: var(--panel-3);
    overflow: hidden;
    margin-top: 0.5rem;
  }
  .fill {
    height: 100%;
    background: var(--accent);
    border-radius: 999px;
    transition: width 0.2s;
  }
  .fill.moving {
    animation: slide 1.2s ease-in-out infinite;
  }
  @keyframes slide {
    from {
      transform: translateX(-100%);
    }
    to {
      transform: translateX(340%);
    }
  }
</style>
