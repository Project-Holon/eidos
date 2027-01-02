<script lang="ts">
  import { editDex, editDexDetail, message, type DexSet, type EditDex, type EditDexDetail } from "../../lib/backend";
  import { change, editor } from "../../lib/editor.svelte";
  import { toast } from "morphe/menu.svelte";
  import Art from "../../lib/Art.svelte";

  let dex = $state.raw<EditDex | null>(null);
  let id = $state(1);
  let d = $state.raw<EditDexDetail | null>(null);
  let query = $state("");
  // A narrow window shows the list or the entry.
  let detail = $state(false);

  $effect(() => {
    void editor.rev;
    editDex()
      .then((x) => (dex = x))
      .catch((e) => toast(message(e), true));
  });
  $effect(() => {
    void editor.rev;
    let live = true;
    editDexDetail(id)
      .then((x) => live && (d = x))
      .catch(() => {});
    return () => (live = false);
  });

  const shown = $derived.by(() => {
    const q = query.trim().toLowerCase();
    const all = dex?.species ?? [];
    return q ? all.filter((s) => s.name.toLowerCase().includes(q) || String(s.id) === q) : all;
  });
  const seen = $derived(dex?.species.filter((s) => s.seen).length ?? 0);
  const caught = $derived(dex?.species.filter((s) => s.caught).length ?? 0);
  const set = (species: number, s: DexSet) => change({ do: "dex", species, set: s });
  /** A box that could not change goes back to what the save says. */
  async function tick(e: Event, now: boolean, species: number, s: DexSet) {
    if (!(await set(species, s))) (e.target as HTMLInputElement).checked = now;
  }

  const LANGUAGES: [number, string][] = [
    [2, "English"],
    [3, "French"],
    [5, "German"],
    [4, "Italian"],
    [7, "Spanish"],
    [1, "Japanese"],
    [8, "Korean"],
  ];
  const ROWS = $derived(
    d?.genders.includes(0) && d.genders.includes(1)
      ? [[0, "Male"], [1, "Female"]]
      : d?.genders.includes(1)
        ? [[1, "Female"]]
        : [[0, d?.genders.includes(0) ? "Male" : "No gender"]],
  ) as unknown as [number, string][];
</script>

<div class="dex" class:detail>
  <div class="all window">
    <header>
      <input type="search" placeholder="Search" aria-label="Search" bind:value={query} />
      <span class="muted">{seen} seen, {caught} caught</span>
    </header>
    <div class="list">
      {#each shown as s (s.id)}
        <div class="row" class:on={s.id === id}>
          <button type="button" class="quiet who" onclick={() => ((id = s.id), (detail = true))}>
            <span class="no">{String(s.id).padStart(3, "0")}</span>
            <span class="pic"><Art art={{ kind: "icon", id: s.id }} /></span>
            <span class="name">{s.name}</span>
          </button>
          <label><input type="checkbox" checked={s.seen} onchange={(e) => tick(e, s.seen, s.id, { seen: !s.seen })} />Seen</label>
          <label><input type="checkbox" checked={s.caught} onchange={(e) => tick(e, s.caught, s.id, { caught: !s.caught })} />Caught</label>
        </div>
      {:else}
        {#if dex}<p class="muted none">No matches.</p>{/if}
      {/each}
    </div>
    <footer>
      <label><input type="checkbox" checked={dex?.national ?? false} onchange={(e) => change({ do: "national", on: e.currentTarget.checked })} />National Dex</label>
      <span class="grow"></span>
      <button type="button" onclick={() => change({ do: "dexAll", caught: false })}>All seen</button>
      <button type="button" onclick={() => change({ do: "dexAll", caught: true })}>All caught</button>
      <button type="button" class="danger" onclick={() => change({ do: "dexNone" })}>Clear all</button>
    </footer>
  </div>
  <div class="entry window">
    <button type="button" class="quiet outlined to-list" onclick={() => (detail = false)}>Back to list</button>
    {#if d}
      <div class="top">
        <div class="front">{#key d.id}<Art art={{ kind: "front", id: d.id }} />{/key}</div>
        <div>
          <h2>{d.name}</h2>
          <span class="muted">No. {String(d.id).padStart(3, "0")}</span>
        </div>
      </div>
      <div class="marks">
        <span class="section-label">Seen</span><span class="head">Normal</span><span class="head">Shiny</span>
        {#each ROWS as [r, name] (r)}
          <span>{name}</span>
          <input type="checkbox" aria-label="{name}, normal" checked={d.seen[r]} onchange={(e) => tick(e, d!.seen[r], d!.id, { row: [r, !d!.seen[r]] })} />
          <input type="checkbox" aria-label="{name}, shiny" checked={d.seen[r + 2]} onchange={(e) => tick(e, d!.seen[r + 2], d!.id, { row: [r + 2, !d!.seen[r + 2]] })} />
        {/each}
        {#if d.forms.length > 0}
          <span class="section-label">Forms</span><span class="head">Normal</span><span class="head">Shiny</span>
          {#each d.forms as f (f.form)}
            <span>{f.name}</span>
            <input type="checkbox" aria-label="{f.name}, normal" checked={f.seen} onchange={(e) => tick(e, f.seen, d!.id, { form: [f.form, false, !f.seen] })} />
            <input type="checkbox" aria-label="{f.name}, shiny" checked={f.shiny} onchange={(e) => tick(e, f.shiny, d!.id, { form: [f.form, true, !f.shiny] })} />
          {/each}
        {/if}
      </div>
      {#if d.languages}
        <div>
          <span class="section-label">Entry languages</span>
          <div class="langs">
            {#each LANGUAGES as [n, name] (n)}
              {@const on = d.languages.includes(n)}
              <label><input type="checkbox" checked={on} onchange={(e) => tick(e, on, d!.id, { language: [n, !on] })} />{name}</label>
            {/each}
          </div>
        </div>
      {/if}
    {/if}
  </div>
</div>

<style>
  .dex {
    display: grid;
    grid-template-columns: minmax(0, 1.5fr) minmax(0, 1fr);
    gap: 1rem;
    min-height: 0;
  }
  .all {
    display: flex;
    flex-direction: column;
    min-height: 0;
  }
  header,
  footer {
    display: flex;
    align-items: center;
    flex-wrap: wrap;
    gap: 0.6rem;
    padding: 0.8rem 1.1rem;
  }
  header {
    justify-content: space-between;
    border-bottom: 2px solid var(--panel-3);
  }
  header input {
    flex: 1 1 10rem;
    max-width: 18rem;
  }
  footer {
    border-top: 2px solid var(--panel-3);
  }
  label {
    display: inline-flex;
    align-items: center;
    gap: 0.45rem;
    white-space: nowrap;
  }
  .list {
    flex: 1;
    min-height: 0;
    overflow-y: auto;
    padding: 0.4rem 0.6rem;
    scrollbar-gutter: stable;
  }
  .row {
    display: flex;
    align-items: center;
    gap: 0.9rem;
    padding-right: 0.5rem;
    border-radius: var(--radius-s);
    content-visibility: auto;
    contain-intrinsic-height: auto 2.4rem;
  }
  .row:hover {
    background: var(--panel-2);
  }
  .row.on {
    background: var(--accent-soft);
  }
  .who {
    flex: 1;
    min-width: 0;
    gap: 0.6rem;
    padding: 0.2rem 0.5rem;
    font-weight: 500;
    text-align: left;
  }
  .no {
    color: var(--muted);
    font-variant-numeric: tabular-nums;
    font-size: 0.85em;
  }
  .pic {
    width: 2rem;
    height: 2rem;
    flex: none;
  }
  .name {
    min-width: 0;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .none {
    text-align: center;
    padding: 2rem;
  }
  .entry {
    display: flex;
    flex-direction: column;
    gap: 1.1rem;
    padding: 1.1rem 1.2rem;
    min-height: 0;
    overflow-y: auto;
  }
  .entry > * {
    flex: none;
  }
  .to-list {
    display: none;
    align-self: flex-start;
  }
  .top {
    display: flex;
    align-items: center;
    gap: 1rem;
  }
  .top h2 {
    font-size: 1.25rem;
  }
  .front {
    width: 6rem;
    height: 6rem;
    padding: 0.25rem;
    border: 2px solid var(--panel-3);
    border-radius: var(--radius-s);
    background: var(--panel-2);
  }
  .marks {
    display: grid;
    grid-template-columns: minmax(0, 1fr) 4rem 4rem;
    align-items: center;
    row-gap: 0.45rem;
    justify-items: center;
  }
  .marks > span:not(.head) {
    justify-self: start;
  }
  .marks .section-label,
  .marks .head {
    margin: 0.3rem 0 0;
  }
  .head {
    color: var(--muted);
    font-size: 0.82rem;
  }
  .langs {
    display: grid;
    grid-template-columns: repeat(auto-fill, minmax(7rem, 1fr));
    gap: 0.45rem;
  }
  @media (max-width: 860px) {
    .dex {
      grid-template-columns: minmax(0, 1fr);
    }
    .dex:not(.detail) .entry,
    .dex.detail .all {
      display: none;
    }
    .to-list {
      display: inline-flex;
    }
  }
  @media (max-width: 640px) {
    .all header,
    .all footer {
      padding: 0.6rem 0.8rem;
    }
    .row {
      gap: 0.5rem;
    }
    .row label {
      gap: 0.25rem;
      font-size: 0.85rem;
    }
    footer .grow {
      display: none;
    }
    footer label {
      width: 100%;
    }
    footer button {
      flex: 1;
      justify-content: center;
      padding-inline: 0.4rem;
    }
  }
</style>
