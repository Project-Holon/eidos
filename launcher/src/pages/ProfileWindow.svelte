<script lang="ts">
  // A window over the Games page with one part of the chosen profile: its
  // saves, its mods or its options.
  import { onMount, tick } from "svelte";
  import { closeOnBackdrop } from "morphe/dialog";
  import { open, save as saveAs } from "@tauri-apps/plugin-dialog";
  import { MOBILE } from "../lib/platform";
  import { announce, keepFocus, showFolder, toast } from "../lib/announce";
  import {
    LATEST,
    LOCAL,
    createShortcut,
    deleteProfile,
    duplicateProfile,
    exportSave,
    gameOf,
    gamesOf,
    importSave,
    languageName,
    languagesOf,
    message,
    modsAdd,
    modsInspect,
    modsList,
    modsRemove,
    modsSetEnabled,
    moveProfileData,
    renameProfile,
    saveEditorOn,
    saves as listSaves,
    setCurrentSave,
    setProfileDataRoot,
    setProfileGame,
    setProfileLanguage,
    setProfileVersion,
    versionLabel,
    type ModInfo,
    type Overview,
    type Profile,
    type RomView,
    type Save,
  } from "../lib/backend";
  import { fullName, shortName, type Game } from "../lib/games";
  import { engineOf, modsPlaying, needs as needsOf } from "../lib/modfit";
  import { ago, drawSaves, needsMod, pics, playTime, saveWords } from "../lib/saveart.svelte";
  import Badges from "../lib/Badges.svelte";
  import Icon from "../lib/Icon.svelte";
  import ModIcon from "../lib/ModIcon.svelte";
  import Party from "../lib/Party.svelte";
  import Switch from "../lib/Switch.svelte";

  let {
    part,
    ov,
    roms,
    current,
    onSelect,
    onRefresh,
    onClose,
    onGetMods,
    onEdit,
  }: {
    part: "saves" | "mods" | "options";
    ov: Overview;
    roms: RomView[];
    current: Profile;
    onSelect: (name: string) => void;
    onRefresh: () => Promise<void> | void;
    onClose: () => void;
    onGetMods: () => void;
    onEdit: (slot: number) => void;
  } = $props();

  const TITLE = { saves: "Saves", mods: "Mods", options: "Options" };
  let win = $state<HTMLDialogElement>();
  onMount(() => win?.showModal());

  const p = $derived(current);
  const game = $derived<Game>(gameOf(p));
  const running = $derived(ov.running.includes(p.name));
  const games = $derived(gamesOf(roms));
  const languages = $derived(languagesOf(roms, game));
  const versions = $derived([LATEST, ...(ov.localBuild ? [LOCAL] : []), ...ov.installed]);
  const latestName = $derived(ov.installed[0] ? `Latest (${ov.installed[0]})` : "Latest");

  async function run(task: () => Promise<unknown>, done?: string) {
    try {
      await task();
      await onRefresh();
      if (done) toast(done);
    } catch (e) {
      toast(message(e), true);
      await onRefresh();
    }
  }

  // ---- the name -----------------------------------------------------------
  let name = $state("");
  $effect(() => {
    name = p.name;
  });
  async function rename() {
    const from = p.name;
    const to = name.trim();
    if (!to || to === from) {
      name = from;
      return;
    }
    try {
      await renameProfile(from, to);
      await onRefresh();
      onSelect(to);
      announce(`${from} renamed to ${to}`);
    } catch (e) {
      name = from;
      toast(message(e), true);
    }
  }

  // ---- game data ----------------------------------------------------------
  let dataDialog = $state<HTMLDialogElement>();
  let moving = $state(false);
  async function useFolder() {
    const path = await open({ directory: true, multiple: false, title: "Game data folder" });
    if (typeof path !== "string") return;
    dataDialog?.close();
    await run(() => setProfileDataRoot(p.name, path));
  }
  async function moveTo() {
    const path = await open({ directory: true, multiple: false, title: "Move game data to" });
    if (typeof path !== "string") return;
    dataDialog?.close();
    moving = true;
    announce("Moving the game data");
    try {
      toast(await moveProfileData(p.name, path));
      await onRefresh();
    } catch (e) {
      toast(message(e), true);
    } finally {
      moving = false;
    }
  }

  // ---- copy, shortcut, delete ---------------------------------------------
  async function copy() {
    try {
      const made = await duplicateProfile(p.name);
      await onRefresh();
      onSelect(made.name);
      toast(`Copied to ${made.name}.`);
    } catch (e) {
      toast(message(e), true);
    }
  }
  const shortcut = () => run(() => createShortcut(p.name), "Shortcut added to the desktop.");
  let deleteDialog = $state<HTMLDialogElement>();
  async function remove() {
    const gone = p.name;
    try {
      await deleteProfile(gone);
      deleteDialog?.close();
      win?.close();
      await onRefresh();
      announce(`${gone} deleted`);
    } catch (e) {
      deleteDialog?.close();
      toast(message(e), true);
    }
  }

  // ---- saves --------------------------------------------------------------
  let list = $state<Save[] | null>(null);
  const shown = $derived(list?.filter((s) => s.game === game) ?? []);
  const others = $derived((list?.length ?? 0) - shown.length);
  const active = $derived(shown.find((s) => s.current));
  async function read(of: string) {
    try {
      const l = await listSaves(of);
      if (of !== p.name) return;
      list = l;
      drawSaves(l);
    } catch (e) {
      if (of === p.name) {
        list = [];
        toast(message(e), true);
      }
    }
  }
  $effect(() => {
    void ov.running.length;
    void p.game;
    read(p.name);
  });
  // ---- the mods it plays with ---------------------------------------------
  let mods = $state<ModInfo[] | null>(null);
  const modsOn = $derived(mods ? modsPlaying(ov, p, mods) : []);
  const engine = $derived(engineOf(ov, p));
  async function readMods(of: string) {
    try {
      const l = await modsList(of);
      if (of === p.name) mods = l;
    } catch (e) {
      if (of === p.name) mods = [];
      toast(message(e), true);
    }
  }
  $effect(() => {
    void ov.running.length;
    readMods(p.name);
  });
  async function change(task: () => Promise<unknown>, done?: string) {
    try {
      await task();
      if (done) toast(done);
    } catch (e) {
      toast(message(e), true);
    }
    await readMods(p.name);
    await onRefresh();
  }

  let adding = $state<{ path: string; label: string } | null>(null);
  let addDialog = $state<HTMLDialogElement>();
  async function pickPackage() {
    const path = await open({ multiple: false, title: "Add mod", filters: [{ name: "Mod package", extensions: ["bw"] }] });
    if (typeof path !== "string") return;
    try {
      const info = await modsInspect(path);
      adding = { path, label: `${info.name}: ${info.files} files, ${(info.bytes / 1048576).toFixed(1)} MB` };
      await tick();
      addDialog?.showModal();
    } catch (e) {
      toast(message(e), true);
    }
  }
  async function pickFolder() {
    const path = await open({ directory: true, multiple: false, title: "Add mod folder" });
    if (typeof path === "string") change(() => modsAdd(p.name, path), "Mod added.");
  }
  function confirmAdd() {
    addDialog?.close();
    if (adding) change(() => modsAdd(p.name, adding!.path), "Mod added.");
  }

  /// Saves the mod's Pokemon or moves may be in.
  const NEEDED = "Saves that use its Pokémon or moves may not load without it.";
  let stopping = $state<ModInfo | null>(null);
  let stopDialog = $state<HTMLDialogElement>();
  async function setOn(m: ModInfo, on: boolean) {
    if (!on && m.adds && list?.length) {
      stopping = m;
      await tick();
      stopDialog?.showModal();
      return;
    }
    await change(() => modsSetEnabled(p.name, m.folder, on));
    await read(p.name);
  }
  async function confirmStop() {
    const m = stopping;
    stopDialog?.close();
    if (!m) return;
    await change(() => modsSetEnabled(p.name, m.folder, false));
    await read(p.name);
  }

  let removing = $state<ModInfo | null>(null);
  let removeDialog = $state<HTMLDialogElement>();
  let modsBox = $state<HTMLElement>();
  async function askRemove(m: ModInfo) {
    removing = m;
    await tick();
    removeDialog?.showModal();
  }
  async function confirmRemove() {
    const m = removing;
    removeDialog?.close();
    if (!m) return;
    await change(async () => {
      await modsRemove(p.name, m.folder);
      announce(`${m.name} removed`);
    });
    await read(p.name);
    await keepFocus(modsBox);
  }

  let canEdit = $state(false);
  onMount(() => {
    saveEditorOn()
      .then((on) => (canEdit = on))
      .catch(() => {});
  });
  async function choose(s: Save) {
    if (s.current) return;
    try {
      await setCurrentSave(p.name, s.slot);
      await read(p.name);
      announce(`Save ${s.slot} is active`);
    } catch (e) {
      toast(message(e), true);
    }
  }
  async function importFile() {
    const path = await open({ multiple: false, title: "Import save", filters: [{ name: "Save file", extensions: ["sav", "dsv", "bak"] }] });
    if (typeof path !== "string") return;
    try {
      const slot = await importSave(p.name, path);
      await read(p.name);
      toast(`Imported as save ${slot}.`);
    } catch (e) {
      toast(message(e), true);
    }
  }
  async function exportFile() {
    if (!active) return;
    const path = await saveAs({
      title: "Export save",
      defaultPath: `${fullName(game).replace("é", "e")} ${active.trainer || "save"} ${active.slot}.sav`,
      filters: [{ name: "Save file", extensions: ["sav"] }],
    });
    if (!path) return;
    try {
      await exportSave(p.name, active.slot, path);
      toast("Save exported.");
    } catch (e) {
      toast(message(e), true);
    }
  }

  const why = $derived(running ? "Close the game to change this" : undefined);
</script>

<dialog bind:this={win} class="modal win {part}" aria-labelledby="part-title" onclick={(e) => closeOnBackdrop(e, win)} onclose={(e) => e.target === win && onClose()}>
  <header>
    <!-- svelte-ignore a11y_autofocus (a window: its title takes the focus, no button does) -->
    <h2 id="part-title" tabindex="-1" autofocus>{TITLE[part]}</h2>
    <span class="of">{p.name}</span>
    {#if running}<span class="badge ok">Running</span>{/if}
    <span class="grow"></span>
    {#if part === "mods" && mods?.length}<span class="muted small">{modsOn.length} of {mods.length} on</span>{/if}
    <button class="quiet x" aria-label="Close" title="Close" onclick={() => win?.close()}><Icon name="close" size={18} /></button>
  </header>

  {#if part === "saves"}
      <div class="list saves" aria-busy={list === null}>
        {#each shown as s (s.slot)}
          {@const face = pics.players[`${s.game}:${s.female}`]}
          <button class="save" class:on={s.current} disabled={running} aria-pressed={s.current} aria-label={saveWords(s)} title={s.current ? "Loads on next launch" : "Load this save on next launch"} onclick={() => choose(s)}>
            {#if face}<img class="face" src={face} alt="" />{/if}
            <span class="body">
              <span class="top">
                <span class="who">
                  <b class:girl={s.female}>{s.trainer || "No name"}</b>
                  <small>{s.place || "Unknown location"}</small>
                  <small>{playTime(s.seconds)} · {ago(s.saved)}</small>
                  {#if s.needs}<small class="needs">{needsMod(s.needs)}</small>{/if}
                </span>
                {#if s.current}<span class="badge accent">Active</span>{:else}<span class="faint small">Save {s.slot}</span>{/if}
              </span>
              <Badges save={s} />
              <Party save={s} />
            </span>
          </button>
        {:else}
          {#if list}<p class="none muted">{others ? "No saves for this game." : "No saves. Play starts a new game."}</p>{/if}
        {/each}
      </div>
      <div class="foot">
        {#if canEdit}<button disabled={running || !active} title={why} onclick={() => active && onEdit(active.slot)}><Icon name="edit" size={15} />Edit save</button>{/if}
        <button disabled={running} title={why} onclick={importFile}>Import save</button>
        <button disabled={running || !active} title={why} onclick={exportFile}>Export</button>
        <span class="grow"></span>
        {#if !MOBILE}<button onclick={() => showFolder("saves", p.name)}><Icon name="folder" size={15} />Open folder</button>{/if}
      </div>
  {:else if part === "mods"}
      <ul class="list" aria-busy={mods === null} bind:this={modsBox}>
        {#each mods ?? [] as m (m.folder)}
          {@const need = needsOf(m.games, m.eidos, game, engine, m.lacks)}
          <li class="line" class:off={!m.enabled || need !== ""}>
            <ModIcon icon={m.icon} {game} />
            <div class="name">
              <b>{m.name}</b>
              <small>{need !== "" ? need : !m.hasManifest ? "No manifest" : m.version || m.folder}</small>
            </div>
            <button class="quiet danger" disabled={running} title="Remove" aria-label={`Remove ${m.name}`} onclick={() => askRemove(m)}><Icon name="trash" size={15} /></button>
            <Switch
              checked={m.enabled && need === ""}
              disabled={running || need !== ""}
              title={need || undefined}
              label={need !== "" ? `${m.name}, unavailable: ${need}` : m.name}
              onset={(on) => setOn(m, on)}
            />
          </li>
        {:else}
          {#if mods}<li class="none muted">No mods in this profile.</li>{/if}
        {/each}
      </ul>
      <div class="foot">
        <button disabled={running} title={why} onclick={pickPackage}><Icon name="plus" size={15} />Add mod file</button>
        {#if !MOBILE}
          <button disabled={running} title={why} onclick={pickFolder}><Icon name="plus" size={15} />Add mod folder</button>
          <button onclick={() => showFolder("mods", p.name)}><Icon name="folder" size={15} />Open folder</button>
        {/if}
        <span class="grow"></span>
        <button class="primary" onclick={() => (win?.close(), onGetMods())}>Get mods</button>
      </div>
  {:else}
      <div class="list" role="group" aria-label="Options">
        <div class="line">
          <span class="name"><b>Name</b></span>
          {#if p.own}
            <span class="value">{p.name}</span>
          {:else}
            <input
              aria-label="Name"
              maxlength="40"
              disabled={running}
              title={why}
              bind:value={name}
              onkeydown={(e) => e.key === "Enter" && e.currentTarget.blur()}
              onblur={rename}
            />
          {/if}
        </div>
        <div class="line">
          <span class="name"><b>Game</b></span>
          {#if p.own || (games.length < 2 && games.includes(game))}
            <span class="value">{fullName(game)}</span>
          {:else}
            <select value={game} aria-label="Game" disabled={running} title={why} onchange={(e) => run(() => setProfileGame(p.name, e.currentTarget.value))}>
              {#each games as g (g)}<option value={g}>{fullName(g)}</option>{/each}
              {#if !games.includes(game)}<option value={game}>{fullName(game)} (no ROM)</option>{/if}
            </select>
          {/if}
        </div>
        <div class="line">
          <span class="name"><b>Language</b></span>
          {#if languages.length < 2 && languages.some((l) => l.code === (p.language || "en"))}
            <span class="value">{languages[0].name}</span>
          {:else}
            <select value={p.language || "en"} aria-label="Language" disabled={running} title={why} onchange={(e) => run(() => setProfileLanguage(p.name, e.currentTarget.value))}>
              {#each languages as l (l.code)}<option value={l.code}>{l.note ? `${l.name} (${l.note})` : l.name}</option>{/each}
              {#if !languages.some((l) => l.code === (p.language || "en"))}<option value={p.language || "en"}>{languageName(p.language || "en")} (no ROM)</option>{/if}
            </select>
          {/if}
        </div>
        {#if !MOBILE}
          <div class="line">
            <span class="name"><b>eidos version</b></span>
            <select value={p.version} aria-label="eidos version" disabled={running} title={why} onchange={(e) => run(() => setProfileVersion(p.name, e.currentTarget.value))}>
              {#each versions as v (v)}<option value={v}>{v === LATEST ? latestName : versionLabel(v)}</option>{/each}
              {#if !versions.includes(p.version)}<option value={p.version}>{p.version} (not installed)</option>{/if}
            </select>
          </div>
          <div class="line">
            <span class="name"><b>Game data</b></span>
            <span class="value" title={p.dataRoot || undefined}>{moving ? "Moving" : p.dataRoot || "Default folder"}</span>
            <button disabled={running || moving} title={why} aria-label="Change game data folder" onclick={() => dataDialog?.showModal()}>Change</button>
          </div>
        {/if}
      </div>
      <div class="foot">
        {#if !MOBILE}<button onclick={() => showFolder("profile", p.name)}><Icon name="folder" size={15} />Open folder</button>{/if}
        <button onclick={copy}><Icon name="copy" size={15} />Copy profile</button>
        {#if !MOBILE}<button onclick={shortcut}><Icon name="link" size={15} />Create shortcut</button>{/if}
        <span class="grow"></span>
        {#if !p.own}<button class="del" disabled={running} title={why} onclick={() => deleteDialog?.showModal()}>Delete</button>{/if}
      </div>
  {/if}
</dialog>

<dialog bind:this={addDialog} class="modal" aria-labelledby="add-title" aria-describedby="add-text">
  <h2 id="add-title">Add mod?</h2>
  <p class="muted" id="add-text">{adding?.label}</p>
  <div class="buttons">
    <button class="quiet" onclick={() => addDialog?.close()}>Cancel</button>
    <button class="primary" onclick={confirmAdd}>Add</button>
  </div>
</dialog>

<dialog bind:this={removeDialog} class="modal" aria-labelledby="remove-title" aria-describedby="remove-text">
  <h2 id="remove-title">Remove {removing?.name}?</h2>
  <p class="muted" id="remove-text">Deletes the mod folder from this profile.{removing?.adds && list?.length ? ` ${NEEDED}` : ""}</p>
  <div class="buttons">
    <button class="quiet" onclick={() => removeDialog?.close()}>Cancel</button>
    <button class="primary danger" onclick={confirmRemove}>Remove</button>
  </div>
</dialog>

<dialog bind:this={stopDialog} class="modal" aria-labelledby="stop-title" aria-describedby="stop-text">
  <h2 id="stop-title">Turn off {stopping?.name}?</h2>
  <p class="muted" id="stop-text">{NEEDED}</p>
  <div class="buttons">
    <button class="quiet" onclick={() => stopDialog?.close()}>Cancel</button>
    <button class="primary" onclick={confirmStop}>Turn off</button>
  </div>
</dialog>

<dialog bind:this={dataDialog} class="modal" aria-labelledby="data-title">
  <h2 id="data-title">Game data folder</h2>
  <p class="muted small path">{p.dataRoot || "Default folder"}</p>
  <div class="opts">
    <button onclick={moveTo}>Move the data to a new folder</button>
    <button onclick={useFolder}>Use another folder</button>
    <button disabled={!p.dataRoot} onclick={() => (dataDialog?.close(), run(() => setProfileDataRoot(p.name, "")))}>Use the default folder</button>
  </div>
  <div class="buttons"><button class="quiet" onclick={() => dataDialog?.close()}>Cancel</button></div>
</dialog>

<dialog bind:this={deleteDialog} class="modal" aria-labelledby="delete-title" aria-describedby="delete-text">
  <h2 id="delete-title">Delete {p.name}?</h2>
  <p class="muted" id="delete-text">
    {shown.length + others ? `Deletes this profile with ${shown.length + others === 1 ? "its save" : `its ${shown.length + others} saves`} and mods.` : "Deletes this profile and its mods."} This cannot be undone.
  </p>
  <div class="buttons">
    <button class="quiet" onclick={() => deleteDialog?.close()}>Cancel</button>
    <button class="primary danger" onclick={remove}>Delete</button>
  </div>
</dialog>

<style>
  .win {
    width: min(44rem, calc(100vw - 2rem));
    max-height: calc(100vh / var(--scale, 1) - 2rem);
    box-sizing: border-box;
    padding: 1.1rem 1.25rem 1.25rem;
  }
  .win[open] {
    display: flex;
    flex-direction: column;
  }
  /* these two keep one height, whatever they hold */
  .win.saves,
  .win.mods {
    height: min(38rem, calc(100vh / var(--scale, 1) - 2rem));
  }
  header {
    flex: none;
    display: flex;
    align-items: center;
    gap: 0.6rem;
    margin-bottom: 0.7rem;
  }
  dialog.win header h2 {
    margin: 0;
    font-size: 1.3rem;
  }
  .of {
    min-width: 0;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
    color: var(--muted);
    font-size: 1.05rem;
  }
  .x {
    padding: 0.3rem;
    margin-right: -0.3rem;
  }
  .list {
    position: relative;
    flex: 1 1 auto;
    min-height: 0;
    overflow-y: auto;
    overscroll-behavior: contain;
    margin: 0 -1.25rem 0 0;
    padding: 0 0.5rem 0 0;
    scrollbar-gutter: stable;
    list-style: none;
    display: flex;
    flex-direction: column;
  }
  .list > :global(*) {
    flex: none;
  }
  .foot {
    flex: none;
    display: flex;
    flex-wrap: wrap;
    gap: 0.6rem;
    align-items: center;
    padding-top: 0.9rem;
  }
  .off .name b {
    color: var(--muted);
  }
  .del {
    color: var(--bad);
  }
  .list.saves {
    gap: 0.6rem;
  }
  .none {
    margin: auto;
    padding: 2rem 0;
  }
  .save {
    display: flex;
    align-items: flex-start;
    justify-content: flex-start;
    gap: 0.75rem;
    padding: 0.75rem 0.9rem;
    text-align: left;
    font-weight: 400;
    background: var(--panel-2);
    border-color: var(--panel-3);
    box-shadow: none;
  }
  .save:disabled {
    opacity: 1;
  }
  .save.on {
    border-color: var(--accent);
  }
  .face {
    width: 3.2rem;
    height: 5.6rem;
    object-fit: contain;
    object-position: top;
    image-rendering: pixelated;
    flex: none;
  }
  .body {
    flex: 1 1 auto;
    min-width: 0;
    display: flex;
    flex-direction: column;
    gap: 0.3rem;
  }
  .top {
    display: flex;
    justify-content: space-between;
    align-items: flex-start;
    gap: 0.75rem;
  }
  .who {
    display: flex;
    flex-direction: column;
    min-width: 0;
  }
  .who b {
    font-size: 1.05rem;
    color: #3d8ee6;
  }
  .who b.girl {
    color: #e0608f;
  }
  .who small {
    color: var(--muted);
    font-size: 0.85rem;
  }
  .who small.needs {
    color: var(--bad);
  }
  .path {
    overflow-wrap: anywhere;
  }
  .opts {
    display: flex;
    flex-direction: column;
    gap: 0.5rem;
    margin-top: 0.9rem;
  }
  .opts button {
    justify-content: center;
  }
</style>
