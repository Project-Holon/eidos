<script module lang="ts">
  import type { Catalog as CatalogT, ModInfo as ModInfoT } from "../lib/backend";

  // Kept while the launcher runs: the page is rebuilt each time its tab
  // opens, and the catalog is a download. The refresh button reloads it.
  let cachedCatalog: CatalogT | null = null;
  const cachedMods = new Map<string, ModInfoT[]>();
</script>

<script lang="ts">
  import { untrack } from "svelte";
  import { announce, keepFocus, toast } from "../lib/announce";
  import {
    gameOf,
    message,
    modsList,
    getSettings,
    catalogList,
    catalogInstall,
    type Catalog,
    type CatalogMod,
    type ModInfo,
    type Overview,
  } from "../lib/backend";
  import Icon from "../lib/Icon.svelte";
  import ModIcon from "../lib/ModIcon.svelte";
  import ProfilePick from "../lib/ProfilePick.svelte";
  import { isGame, shortName, type Game } from "../lib/games";
  import { engineOf, needs as needsOf } from "../lib/modfit";

  let {
    ov,
    own,
    scenes,
    selected,
    onSelect,
  }: { ov: Overview; own: Game[]; scenes: Partial<Record<Game, string>>; selected: string; onSelect: (name: string) => void } = $props();

  // the profiles of the games the player has
  const profiles = $derived(ov.profiles.filter((p) => own.includes(gameOf(p))));

  // The game species icons are drawn from: the profile's.
  const game = $derived(ov.profiles.find((p) => p.name === selected)?.game || "black");

  // A mod's name and description in the profile's language (fr, de, it, es),
  // else its own (eidos reads a mod's text the same way: sdk/mod_strings.c).
  const lang = $derived(ov.profiles.find((p) => p.name === selected)?.language ?? "");
  const nameOf = (c: CatalogMod) => c.names?.[lang] || c.name;
  const descOf = (c: CatalogMod) => c.descriptions?.[lang] || c.description;

  const engine = $derived(engineOf(ov, ov.profiles.find((p) => p.name === selected)));
  const needs = (games: string[], eidos = "") => needsOf(games, eidos, game, engine);

  let mods = $state<ModInfo[]>(untrack(() => cachedMods.get(selected)) ?? []);
  let indexUrl = $state("");

  const running = $derived(ov.running.includes(selected));

  async function load() {
    try {
      const name = selected;
      const list = await modsList(name);
      cachedMods.set(name, list);
      if (name === selected) mods = list;
    } catch (e) {
      toast(message(e), true);
    }
  }

  // What the profile has is read again on each visit (it is local and quick),
  // but the last answer shows meanwhile, so no button changes its word.
  $effect(() => {
    mods = cachedMods.get(selected) ?? [];
    load();
  });

  $effect(() => {
    getSettings().then((s) => (indexUrl = s.indexUrl));
  });

  // The katalogos index: the mods that can be installed.
  let catalog = $state<Catalog | null>(cachedCatalog);
  let catalogError = $state("");
  let loadingCatalog = $state(false);
  let installing = $state<string | null>(null);

  async function loadCatalog() {
    loadingCatalog = true;
    catalogError = "";
    try {
      catalog = await catalogList();
      cachedCatalog = catalog;
      announce(catalog.mods.length === 1 ? "1 mod in the mod list" : `${catalog.mods.length} mods in the mod list`);
    } catch (e) {
      catalogError = message(e);
    } finally {
      loadingCatalog = false;
    }
  }

  // Downloaded once a launcher run; the refresh button gets it again.
  $effect(() => {
    if (cachedCatalog === null) loadCatalog();
  });

  const installedOf = (c: CatalogMod) => mods.find((m) => m.catalogId === c.id);

  function modState(c: CatalogMod): "install" | "update" | "installed" {
    const m = installedOf(c);
    if (!m) return "install";
    return m.version === c.version ? "installed" : "update";
  }

  async function install(c: CatalogMod, row: HTMLElement | null) {
    installing = c.id;
    const s = modState(c);
    announce(`${s === "update" ? "Updating" : "Installing"} ${nameOf(c)}`);
    await run(() => catalogInstall(selected, c.index), s === "update" ? `${nameOf(c)} updated.` : `${nameOf(c)} installed.`);
    installing = null;
    keepFocus(row); // the button became the word "Installed"
  }

  // The games a mod is for, when not all of them.
  const only = (games: string[]) => {
    const known = games.filter(isGame);
    return known.length && known.length < 4 ? ` · ${known.map(shortName).join(", ")}` : "";
  };

  const size = (b: number) => (b < 1048576 ? `${Math.max(1, Math.round(b / 1024))} KB` : `${(b / 1048576).toFixed(1)} MB`);

  async function run(task: () => Promise<unknown>, done?: string) {
    try {
      await task();
      await load();
      if (done) toast(done);
    } catch (e) {
      toast(message(e), true);
    }
  }
</script>

<section class="sheet">
  <header class="head">
    <h1>Mods</h1>
    <span class="count muted small">
      {catalog ? `${catalog.mods.length} ${catalog.mods.length === 1 ? "mod" : "mods"}` : ""}
      <button class="quiet again" disabled={loadingCatalog} title="Refresh" aria-label="Refresh mod list" onclick={loadCatalog}><Icon name="refresh" size={14} /></button>
    </span>
    <span class="grow"></span>
    {#if running}<span class="badge ok">Running</span><span class="muted small">Close the game to install mods.</span>{/if}
    <div class="to">
      <span class="muted" aria-hidden="true">Install to</span>
      <ProfilePick {ov} {profiles} {scenes} {selected} {onSelect} />
    </div>
  </header>

    <div class="panel">
      {#if indexUrl}<p class="faint small from" title={indexUrl}>From {indexUrl}</p>{/if}
      {#if catalogError}
        <p class="bad small" role="alert">Could not load the mod list: {catalogError}</p>
      {/if}
      <ul class="list two" aria-busy={loadingCatalog}>
        {#if catalog}
          {#each catalog.mods as c (c.id)}
            {@const st = modState(c)}
            {@const need = needs(c.games)}
            <li class="line">
              <ModIcon icon={c.icon} {game} />
              <div class="name">
                <b class="tags">
                  {nameOf(c)}
                  {#if c.official}<span class="badge accent">Official</span>{/if}
                  {#if c.multiplayer}<span class="badge">Multiplayer</span>{/if}
                  {#if c.hasCode}<span class="badge" title="Runs custom code in the game">Code</span>{/if}
                </b>
                <span class="desc">{descOf(c)}</span>
                <small class="faint">{c.author} · {c.version} · {size(c.size)}{only(c.games)}</small>
              </div>
              {#if st === "installed"}
                <span class="badge ok"><Icon name="check" size={13} />Installed</span>
              {:else if need !== ""}
                <span class="need muted small">{need}</span>
              {:else}
                <button
                  class:primary={st === "update"}
                  disabled={running || installing !== null}
                  aria-label={`${installing === c.id ? "Installing" : st === "update" ? "Update" : "Install"} ${nameOf(c)}`}
                  onclick={(e) => install(c, e.currentTarget.closest("li"))}
                >
                  {installing === c.id ? "Installing" : st === "update" ? "Update" : "Install"}
                </button>
              {/if}
            </li>
          {:else}
            <li class="none muted">No mods in the list.</li>
          {/each}
          {#each catalog.errors as e}
            <li class="line"><span class="name"><b>{e.entry}</b><small class="bad">{e.error}</small></span></li>
          {/each}
        {:else if loadingCatalog}
          <li class="none muted">Loading the mod list</li>
        {:else}
          <li class="none"><button onclick={loadCatalog}>Try again</button></li>
        {/if}
      </ul>
    </div>
</section>

<style>
  .head {
    flex-wrap: wrap;
  }
  .to {
    display: flex;
    align-items: center;
    gap: 0.6rem;
    min-width: 0;
    max-width: 100%;
  }
  .to > span {
    flex: none;
  }
  .to > :global(.face) {
    flex: 0 1 19rem;
    min-width: 0;
  }
  .panel {
    flex: 1 1 0;
  }
  /* two mods side by side where there is room */
  .panel > .two {
    flex: 1 1 auto;
    max-height: none;
    display: grid;
    grid-template-columns: repeat(auto-fill, minmax(min(100%, 27rem), 1fr));
    grid-auto-rows: max-content;
    align-content: start;
    column-gap: 2rem;
  }
  .panel > .two > .line {
    border-top: 0;
    border-bottom: 1px solid var(--line);
    padding: 0.7rem 0;
  }
  .two > .none {
    grid-column: 1 / -1;
  }
  .none {
    text-align: center;
    padding: 2rem 0;
  }
  .again {
    padding: 0.1rem 0.35rem;
    vertical-align: middle;
  }
  .from {
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .tags {
    display: flex;
    align-items: center;
    flex-wrap: wrap;
    gap: 0.4rem;
  }
  .desc {
    color: var(--muted);
    font-size: 0.85rem;
    line-height: 1.35;
    display: -webkit-box;
    -webkit-box-orient: vertical;
    -webkit-line-clamp: 2;
    line-clamp: 2;
    overflow: hidden;
  }
  .need {
    flex: none;
    max-width: 9.5rem;
    text-align: right;
  }
  .line > button:not(.quiet) {
    min-width: 5.6rem;
    justify-content: center;
  }
</style>
