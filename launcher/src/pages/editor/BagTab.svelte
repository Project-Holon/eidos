<script lang="ts">
  import { change, editor, lists } from "../../lib/editor.svelte";
  import Art from "../../lib/Art.svelte";
  import Choice from "../../lib/Choice.svelte";
  import Icon from "../../lib/Icon.svelte";
  import NumField from "../../lib/NumField.svelte";
  import Picker from "../../lib/Picker.svelte";

  const NAMES = ["Items", "Medicine", "TMs & HMs", "Berries", "Key Items"];
  const TMS = 2;
  const KEYS = 4;
  let pocket = $state(0);
  const bag = $derived(editor.view!.bag.find((p) => p.pocket === pocket)!);
  const set = (item: number, count: number) => change({ do: "item", item, count });
  // Items that are still missing from the pocket.
  const missing = () => {
    const have = new Set(bag.rows.map((r) => r.item));
    return lists().items.filter((i) => i.pocket === pocket && !have.has(i.id));
  };
  // A TM and a key item are there or not; the others are counted.
  const counted = (count: number) => pocket !== TMS && (pocket !== KEYS || count !== 1);
</script>

<div class="bag window">
  <header>
    <Choice label="Pocket" show={false} value={pocket} options={NAMES.map((n, i) => [i, n])} onset={(p) => (pocket = p)} />
    <span class="muted used">{bag.rows.length} / {bag.room}</span>
    <Picker label="Add item" button="Add item" options={missing} art="item" onpick={(item) => set(item, 1)} />
  </header>
  <div class="list">
    {#each bag.rows as r (`${pocket}:${r.item}`)}
      <div class="row">
        <span class="pic"><Art art={{ kind: "item", id: r.item }} /></span>
        <span class="name">{r.name}</span>
        {#if counted(r.count)}
          <span class="count"><NumField label="{r.name}, count" show={false} min={1} max={999} value={r.count} onset={(n) => set(r.item, n)} /></span>
        {/if}
        <button type="button" class="quiet" aria-label="Remove {r.name}" title="Remove" onclick={() => set(r.item, 0)}><Icon name="trash" size={15} /></button>
      </div>
    {:else}
      <p class="muted none">This pocket is empty.</p>
    {/each}
  </div>
</div>

<style>
  .bag {
    display: flex;
    flex-direction: column;
    min-height: 0;
  }
  header {
    display: flex;
    align-items: center;
    gap: 1rem;
    padding: 0.9rem 1.2rem;
    border-bottom: 2px solid var(--panel-3);
  }
  .used {
    margin-left: auto;
    font-variant-numeric: tabular-nums;
  }
  .list {
    flex: 1;
    min-height: 0;
    overflow-y: auto;
    padding: 0.8rem 1.2rem;
    display: grid;
    grid-template-columns: repeat(auto-fill, minmax(18rem, 1fr));
    align-content: start;
    column-gap: 1.75rem;
    scrollbar-gutter: stable;
  }
  .row {
    display: flex;
    align-items: center;
    gap: 0.6rem;
    min-height: 2.9rem;
    border-bottom: 1px solid var(--line);
  }
  .pic {
    flex: none;
    width: 2rem;
    height: 2rem;
  }
  .name {
    flex: 1;
    min-width: 0;
  }
  .count {
    width: 4.2rem;
  }
  .count :global(input) {
    text-align: right;
  }
  .row button {
    padding: 0.4rem;
  }
  .none {
    grid-column: 1 / -1;
    text-align: center;
    padding: 2rem;
  }
  @media (max-width: 800px) {
    header {
      flex-wrap: wrap;
      padding: 0.8rem 1rem;
      gap: 0.6rem;
    }
    header :global(.field) {
      width: 100%;
    }
    header :global(.choice button) {
      padding-inline: 0.3rem;
      font-size: clamp(0.75rem, 3.6vw, 0.875rem);
    }
    .used {
      margin-left: 0;
      margin-right: auto;
    }
    .list {
      padding: 0.5rem 1rem;
      grid-template-columns: minmax(0, 1fr);
    }
  }
</style>
