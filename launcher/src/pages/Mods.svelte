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
  import { categoriesOf, groups } from "../lib/modcats";
  import { shortName, type Game } from "../lib/games";
  import { needs } from "../lib/modfit";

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

  // Only the mods the chosen profile can have: those made for its game.
  const fitting = $derived(catalog?.mods.filter((c) => needs(c.games, "", game, null) === "") ?? []);
  const sorted = $derived(groups(fitting, false));
  // The category shown, "" for all of them; another game may not have it.
  let wanted = $state("");
  const category = $derived(sorted.some((g) => g.id === wanted) ? wanted : "");
  const shown = $derived(category === "" ? groups(fitting, true) : sorted.filter((g) => g.id === category));
  const count = (n: number) => `${n} ${n === 1 ? "mod" : "mods"}`;
  const gameName = $derived(shortName(game as Game));

  let list = $state<HTMLElement>();
  function choose(id: string) {
    wanted = id;
    list?.scrollTo({ top: 0 });
    const g = sorted.find((x) => x.id === id);
    announce(g ? `${g.name}, ${count(g.mods.length)}` : `All, ${count(fitting.length)}`);
  }

  const size = (b: number) => (b < 1048576 ? `${Math.max(1, Math.round(b / 1024))}\u00a0KB` : `${(b / 1048576).toFixed(1)}\u00a0MB`);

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
      {catalog ? `${count(fitting.length)} for ${gameName}` : ""}
      <button class="quiet again" disabled={loadingCatalog} title="Refresh" aria-label="Refresh mod list" onclick={loadCatalog}><Icon name="refresh" size={14} /></button>
    </span>
    <span class="grow"></span>
    {#if running}<span class="badge ok">Running</span><span class="muted small">Close the game to install mods.</span>{/if}
    <div class="to">
      <span class="muted" aria-hidden="true">Install to</span>
      <ProfilePick {ov} {profiles} {scenes} {selected} {onSelect} />
    </div>
  </header>

  {#if catalogError}
    <p class="bad small" role="alert">Could not load the mod list: {catalogError}</p>
  {/if}
  <div class="both">
    {#if sorted.length > 1}
      <div class="cats" role="group" aria-label="Categories">
        {#each [{ id: "", name: "All", mods: fitting }, ...sorted] as g (g.id)}
          <button class="cat" aria-pressed={category === g.id} onclick={() => choose(g.id)}>
            <span>{g.name}</span><small>{g.mods.length}</small>
          </button>
        {/each}
      </div>
    {/if}
    <div class="panel">
      <div class="list" bind:this={list} aria-busy={loadingCatalog}>
        {#if catalog}
          {#each shown as g (g.id)}
            <section aria-labelledby="cat-{g.id}">
              <h2 class="section-label" id="cat-{g.id}">{g.name}</h2>
              <ul class="two">
                {#each g.mods as c (c.id)}
                  {@const st = modState(c)}
                  <li class="line">
                    <ModIcon icon={c.icon} {game} />
                    <div class="name">
                      <b class="tags">
                        {nameOf(c)}
                        {#if c.official}<span class="badge accent">Official</span>{/if}
                        {#if c.multiplayer}<span class="badge">Multiplayer</span>{/if}
                        {#if c.hasCode}<span class="badge" title="Runs custom code in the game">Code</span>{/if}
                      </b>
                      <span class="desc" title={descOf(c)}>{descOf(c)}</span>
                      <small class="faint">{c.author} · {c.version} · {size(c.size)}</small>
                      {#if categoriesOf(c.tags).length > 1}
                        <small class="faint">{categoriesOf(c.tags).map((x) => x.name).join(", ")}</small>
                      {/if}
                    </div>
                    {#if st === "installed"}
                      <span class="badge ok"><Icon name="check" size={13} />Installed</span>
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
                {/each}
              </ul>
            </section>
          {:else}
            <p class="none muted">No mods for {gameName} in the list.</p>
          {/each}
          {#if category === ""}
            {#each catalog.errors as e}
              <div class="line"><span class="name"><b>{e.entry}</b><small class="bad">{e.error}</small></span></div>
            {/each}
          {/if}
        {:else if loadingCatalog}
          <p class="none muted">Loading the mod list</p>
        {:else}
          <p class="none"><button onclick={loadCatalog}>Try again</button></p>
        {/if}
      </div>
      {#if indexUrl}<p class="faint small from" title={indexUrl}>From {indexUrl}</p>{/if}
    </div>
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
  .both {
    flex: 1 1 0;
    min-height: 0;
    display: flex;
    gap: 1rem;
  }
  .cats {
    flex: 0 0 13rem;
    min-height: 0;
    overflow-y: auto;
    display: flex;
    flex-direction: column;
    gap: 0.3rem;
  }
  .cat {
    flex: none;
    justify-content: space-between;
    height: 2.5rem;
    padding: 0 0.85rem;
    background: none;
    border-color: transparent;
    box-shadow: none;
    white-space: nowrap;
  }
  .cat small {
    color: var(--muted);
    font-weight: 500;
    font-variant-numeric: tabular-nums;
  }
  .cat:hover:not([aria-pressed="true"]) {
    background: var(--panel-3);
    border-color: transparent;
  }
  .cat[aria-pressed="true"] {
    color: var(--accent-ink);
    background: linear-gradient(90deg, var(--accent), var(--accent-dark));
    border-color: var(--outline);
  }
  .cat[aria-pressed="true"] small {
    color: inherit;
  }
  .panel {
    flex: 1 1 0;
    min-width: 0;
  }
  .panel > .list {
    flex: 1 1 auto;
    max-height: none;
  }
  .list section + section {
    margin-top: 1.4rem;
  }
  .list .section-label {
    margin-bottom: 0.1rem;
  }
  /* two mods side by side where there is room */
  .two {
    list-style: none;
    margin: 0;
    padding: 0;
    display: grid;
    grid-template-columns: repeat(auto-fill, minmax(min(100%, 24rem), 1fr));
    column-gap: 2rem;
  }
  .two > .line {
    border-top: 0;
    border-bottom: 1px solid var(--line);
    padding: 0.7rem 0;
  }
  /* a phone: the categories in a row that scrolls sideways */
  @media (max-width: 860px) {
    .both {
      flex: none;
      flex-direction: column;
    }
    .cats {
      flex: none;
      flex-direction: row;
      overflow-x: auto;
      scrollbar-width: none;
    }
    .cats::-webkit-scrollbar {
      display: none;
    }
    .cat {
      gap: 0.5rem;
      background: var(--panel);
      border-color: var(--outline);
    }
    .panel {
      flex: none;
    }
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
    flex: none;
    margin: 0.6rem 0 0;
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
  .line > button:not(.quiet) {
    min-width: 5.6rem;
    justify-content: center;
  }
</style>
