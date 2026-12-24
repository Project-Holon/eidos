<script lang="ts">
  import { MOBILE } from "../lib/platform";
  import { open } from "@tauri-apps/plugin-dialog";
  import { tick } from "svelte";
  import { announce, focused, keepFocus, toast } from "../lib/announce";
  import {
    LATEST,
    LOCAL,
    createProfile,
    deleteProfile,
    duplicateProfile,
    message,
    moveProfileData,
    openFolder,
    renameProfile,
    gamesOf,
    languageName,
    languagesOf,
    romLibrary,
    setProfileDataRoot,
    setProfileGame,
    setProfileLanguage,
    setProfileVersion,
    versionLabel,
    type LanguageChoice,
    type Overview,
    type Profile,
  } from "../lib/backend";
  import Icon from "../lib/Icon.svelte";

  let {
    ov,
    selected,
    onSelect,
    onRefresh,
  }: {
    ov: Overview;
    selected: string;
    onSelect: (name: string) => void;
    onRefresh: () => Promise<void> | void;
  } = $props();

  let newName = $state("");
  let newVersion = $state(LATEST);
  let renaming = $state<string | null>(null);
  let renameTo = $state("");
  let deleting = $state<string | null>(null);
  let moveAsk = $state<{ name: string; path: string } | null>(null);
  let moving = $state<string | null>(null);
  let deleteDialog = $state<HTMLDialogElement>();

  // The languages the ROMs cover: a profile plays in one of them.  The
  // choice always shows, greyed out while there is only one.
  let languages = $state<LanguageChoice[]>([]);
  let games = $state<("black" | "white")[]>([]);
  $effect(() => {
    romLibrary()
      .then((r) => {
        languages = languagesOf(r);
        games = gamesOf(r);
      })
      .catch(() => {});
  });
  const gameChoices = $derived(games.length ? games : (["black"] as ("black" | "white")[]));
  const langChoices = $derived<LanguageChoice[]>(languages.length ? languages : [{ code: "en", name: "English" }]);
  const langLabel = (l: LanguageChoice) => (l.note ? `${l.name} (${l.note})` : l.name);

  // Why a profile's Game or Language picker is greyed out ("": it is not).
  // The text is the tooltip of the picker's wrapper.
  function gameWhy(p: Profile): string {
    if (ov.running.includes(p.name)) return "Close the game to change this";
    if (p.name === "Black" || p.name === "White") return `The ${p.name} profile is locked to Pokémon ${p.name}. Use another profile.`;
    if (gameChoices.length < 2 && gameChoices.includes((p.game || "black") as "black" | "white")) {
      return "Add the other game's ROM in Settings to switch";
    }
    return "";
  }
  function langWhy(p: Profile): string {
    if (ov.running.includes(p.name)) return "Close the game to change this";
    if (langChoices.length < 2 && langChoices.some((l) => l.code === (p.language || "en"))) {
      return "Add ROMs in other languages in Settings to switch";
    }
    return "";
  }

  // Latest, the local build when set, then the installed versions.
  const choices = $derived([LATEST, ...(ov.localBuild ? [LOCAL] : []), ...ov.installed]);

  async function run(task: () => Promise<unknown>, done?: string) {
    try {
      await task();
      await onRefresh();
      if (done) toast(done);
    } catch (e) {
      toast(message(e), true);
    }
  }

  const create = () =>
    run(async () => {
      const p = await createProfile(newName, newVersion);
      newName = "";
      onSelect(p.name);
    }, "Profile created.");

  const rename = (from: string) =>
    run(async () => {
      await renameProfile(from, renameTo);
      if (selected === from) onSelect(renameTo.trim());
      renaming = null;
      announce(`${from} renamed to ${renameTo.trim()}`);
    }).then(() => keepFocus(listHead));

  const duplicate = (name: string) => run(() => duplicateProfile(name), "Profile copied.");

  async function pickData(name: string) {
    const path = await open({ directory: true, multiple: false, title: "Game data folder" });
    if (typeof path === "string") await run(() => setProfileDataRoot(name, path));
  }

  async function askMove(name: string) {
    const path = await open({ directory: true, multiple: false, title: "Move game data to" });
    if (typeof path === "string") moveAsk = { name, path };
  }

  function stopRename() {
    renaming = null;
    keepFocus(listHead);
  }

  function stopMove() {
    moveAsk = null;
    keepFocus(listHead);
  }

  async function doMove() {
    const ask = moveAsk;
    if (!ask) return;
    moveAsk = null;
    moving = ask.name;
    announce("Moving the game data");
    keepFocus(listHead);
    try {
      toast(await moveProfileData(ask.name, ask.path));
      await onRefresh();
    } catch (e) {
      toast(message(e), true);
    } finally {
      moving = null;
    }
  }

  let listHead = $state<HTMLElement>();

  async function askDelete(name: string) {
    deleting = name;
    await tick();
    deleteDialog?.showModal();
  }

  const confirmDelete = () =>
    run(async () => {
      if (deleting) await deleteProfile(deleting);
      const gone = deleting;
      deleting = null;
      deleteDialog?.close();
      announce(`${gone} deleted`);
    }).then(() => keepFocus(listHead));
</script>

<section class="page">
  <header class="page-head">
    <h1>Profiles</h1>
  </header>

  <div>
    <h2 class="section-label" bind:this={listHead}>Profiles</h2>
    <ul class="rows window">
      {#each ov.profiles as p (p.name)}
        <li class:chosen={selected === p.name}>
          {#if renaming === p.name}
            <input class="grow" aria-label={`New name for ${p.name}`} use:focused bind:value={renameTo} onkeydown={(e) => e.key === "Enter" && rename(p.name)} />
            <div class="actions">
              <button class="primary" onclick={() => rename(p.name)}>Save</button>
              <button class="quiet" onclick={stopRename}>Cancel</button>
            </div>
          {:else}
            <button class="pick" aria-pressed={selected === p.name} aria-label={`${p.name}, profile`} onclick={() => onSelect(p.name)} title="Select profile">
              <span class="dot" aria-hidden="true"></span>
              <span class="main">
                <span class="title">{p.name}</span>
              </span>
            </button>
            {#if ov.running.includes(p.name)}<span class="badge ok">Running</span>{/if}
            {#if !MOBILE}
            <select
              value={p.version}
              aria-label="{p.name} version"
              onchange={(e) => run(() => setProfileVersion(p.name, e.currentTarget.value))}>
              {#each choices as c}<option value={c}>{versionLabel(c)}</option>{/each}
              {#if !choices.includes(p.version)}<option value={p.version}>{p.version} (not installed)</option>{/if}
            </select>
            {/if}
            <div class="actions">
              {#if !MOBILE}<button class="quiet outlined" title="Open profile folder" aria-label={`Open folder of ${p.name}`} onclick={() => openFolder("profile", p.name)}><Icon name="folder" size={15} />Folder</button>{/if}
              <button class="quiet outlined" title="Copy profile" aria-label={`Copy ${p.name}`} onclick={() => duplicate(p.name)}><Icon name="copy" size={15} />Copy</button>
              {#if p.name !== "Black" && p.name !== "White"}
                <button class="quiet" title="Rename" aria-label={`Rename ${p.name}`} onclick={() => ((renaming = p.name), (renameTo = p.name))}><Icon name="edit" size={15} /></button>
                <button class="quiet danger" title="Delete" aria-label={`Delete ${p.name}`} onclick={() => askDelete(p.name)}><Icon name="trash" size={15} /></button>
              {/if}
            </div>
            {#if !MOBILE}
            <div class="data">
              {#if moveAsk?.name === p.name}
                <span class="path" title={moveAsk.path}>Move game data to {moveAsk.path}?</span>
                <button class="primary" aria-label={`Move the game data of ${p.name} to ${moveAsk.path}`} use:focused onclick={doMove}>Move</button>
                <button class="quiet outlined" onclick={stopMove}>Cancel</button>
              {:else}
                {@const busy = moving === p.name || ov.running.includes(p.name)}
                <span class="label">Game data folder</span>
                <span class="path" class:faint={!p.dataRoot} title={p.dataRoot}>{moving === p.name ? "Moving..." : p.dataRoot || "Default"}</span>
                <button class="quiet outlined" disabled={busy} aria-label={`Choose game data folder of ${p.name}: ${p.dataRoot || "Default"}`} onclick={() => pickData(p.name)}><Icon name="folder" size={15} />Choose...</button>
                <button class="quiet outlined" disabled={busy} title="Move existing game data to another folder" aria-label={`Move game data of ${p.name}`} onclick={() => askMove(p.name)}>Move...</button>
                <button class="quiet outlined" disabled={!p.dataRoot || busy} aria-label={`Use default game data folder for ${p.name}`} onclick={() => run(() => setProfileDataRoot(p.name, ""))}>Use default</button>
              {/if}
            </div>
            {/if}
            <div class="data">
              <span class="label lang-label">Game</span>
              <!-- A greyed-out picker shows no tooltip of its own: the reason is the wrapper's (#57). -->
              <span class="why" title={gameWhy(p) || undefined}>
                <select
                  class="lang-select"
                  value={p.game || "black"}
                  aria-label={gameWhy(p) ? `${p.name} game. ${gameWhy(p)}` : `${p.name} game`}
                  disabled={gameWhy(p) !== ""}
                  onchange={(e) => run(() => setProfileGame(p.name, e.currentTarget.value))}>
                  {#each gameChoices as g (g)}<option value={g}>{g === "black" ? "Pokémon Black" : "Pokémon White"}</option>{/each}
                  {#if !gameChoices.includes((p.game || "black") as "black" | "white")}
                    <option value={p.game || "black"}>{(p.game || "black") === "black" ? "Pokémon Black" : "Pokémon White"} (no ROM)</option>
                  {/if}
                </select>
              </span>
              <span class="label lang-label"><Icon name="translate" size={15} />Language</span>
              <span class="why" title={langWhy(p) || undefined}>
                <select
                  class="lang-select"
                  value={p.language || "en"}
                  aria-label={langWhy(p) ? `${p.name} language. ${langWhy(p)}` : `${p.name} language`}
                  disabled={langWhy(p) !== ""}
                  onchange={(e) => run(() => setProfileLanguage(p.name, e.currentTarget.value))}>
                  {#each langChoices as l (l.code)}<option value={l.code}>{langLabel(l)}</option>{/each}
                  {#if !langChoices.some((l) => l.code === (p.language || "en"))}
                    <option value={p.language}>{languageName(p.language)} (no ROM)</option>
                  {/if}
                </select>
              </span>
            </div>
          {/if}
        </li>
      {/each}
    </ul>
  </div>

  <div>
    <h2 class="section-label">New profile</h2>
    <div class="window create">
      <label class="field grow">
        <span>Name</span>
        <input placeholder="Name" bind:value={newName} onkeydown={(e) => e.key === "Enter" && create()} />
      </label>
      {#if !MOBILE}
      <label class="field">
        <span>Version</span>
        <select bind:value={newVersion}>
          {#each choices as c}<option value={c}>{versionLabel(c)}</option>{/each}
        </select>
      </label>
      {/if}
      <button class="primary" disabled={!newName.trim()} onclick={create}><Icon name="plus" size={16} />Create</button>
    </div>
  </div>
</section>

<dialog bind:this={deleteDialog} class="modal" aria-labelledby="delete-title" aria-describedby="delete-text" onclose={() => (deleting = null)}>
  <h2 id="delete-title">Delete {deleting}?</h2>
  <p class="muted" id="delete-text">Deletes this profile's mods, saves, and settings. This cannot be undone.</p>
  <div class="buttons">
    <button class="quiet" onclick={() => deleteDialog?.close()}>Cancel</button>
    <button class="primary danger" onclick={confirmDelete}>Delete</button>
  </div>
</dialog>

<style>
  .lang-select:disabled {
    opacity: 0.45;
    cursor: not-allowed;
    /* the hover is the wrapper's: a disabled picker shows no tooltip of its own */
    pointer-events: none;
  }
  /* as wide as its longest choice: "Pokémon White (no ROM)" was cut off at 9rem */
  select.lang-select {
    width: auto;
    min-width: 9rem;
  }
  .why {
    display: inline-flex;
  }
  .why:has(select:disabled) {
    cursor: not-allowed;
  }
  .lang-label {
    display: inline-flex;
    align-items: center;
    gap: 0.35rem;
  }
  .pick {
    flex: 1;
    min-width: 0;
    justify-content: flex-start;
    gap: 0.75rem;
    background: none;
    border: 0;
    box-shadow: none;
    padding: 0;
    font-weight: 400;
    text-align: left;
  }
  .pick:hover:not(:disabled) {
    border: 0;
  }
  .dot {
    width: 0.8rem;
    height: 0.8rem;
    border-radius: 50%;
    border: 2px solid var(--line-strong);
    flex: none;
  }
  .chosen .dot {
    border-color: var(--accent);
    background: var(--accent);
    box-shadow: 0 0 0 3px var(--accent-soft);
  }
  .rows > li {
    flex-wrap: wrap;
  }
  .data {
    flex-basis: 100%;
    display: flex;
    align-items: center;
    gap: 0.5rem;
    padding-left: 1.55rem;
    font-size: 0.85em;
  }
  @media (max-width: 640px) {
    .data {
      flex-wrap: wrap;
      padding-left: 0;
    }
  }
  .data .label {
    color: var(--muted);
    white-space: nowrap;
  }
  .data .path {
    flex: 1;
    min-width: 0;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  select {
    width: 9rem;
  }
  .create {
    display: flex;
    align-items: flex-end;
    gap: 0.75rem;
    padding: 1rem;
    flex-wrap: wrap;
  }
  .create select {
    width: 10rem;
  }
</style>
