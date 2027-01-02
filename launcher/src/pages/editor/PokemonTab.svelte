<script lang="ts">
  import type { EditSlot, Place } from "../../lib/backend";
  import { change, editor } from "../../lib/editor.svelte";
  import Art from "../../lib/Art.svelte";
  import Icon from "../../lib/Icon.svelte";
  import MonDetail from "./MonDetail.svelte";

  const v = $derived(editor.view!);
  let box = $state(0);
  let at = $state<Place>({ kind: "party", index: 0 });
  // A Pokemon waiting for its new place.
  let moving = $state<Place | null>(null);
  // A narrow window shows the boxes or the Pokemon.
  let detail = $state(false);

  const same = (a: Place | null, b: Place) => JSON.stringify(a) === JSON.stringify(b);
  const slotAt = (p: Place): EditSlot | null =>
    p.kind === "box" ? v.boxes[p.number].slots[p.index] : v[p.kind][p.index];
  const slot = $derived(slotAt(at));

  async function press(p: Place) {
    if (!moving) {
      at = p;
      detail = true;
      return;
    }
    const from = moving;
    moving = null;
    if (!same(from, p) && (await change({ do: "move", from, to: p }))) {
      // the party closes its gaps, so the place is looked up in the answer
      at = p.kind === "party" ? { kind: "party", index: Math.min(p.index, v.party.filter(Boolean).length - 1) } : p;
    }
  }

  async function remove() {
    if (await change({ do: "remove", at })) detail = false;
  }

  function startMove() {
    moving = at;
    detail = false;
  }

  const step = (n: number) => (box = (box + n + v.boxes.length) % v.boxes.length);
</script>

{#snippet cell(p: Place, s: EditSlot | null)}
  <button
    type="button"
    class="cell"
    class:on={same(at, p) && !moving}
    class:from={same(moving, p)}
    class:bad={s?.bad}
    title={s ? (s.bad ? "Bad Egg" : s.egg ? "Egg" : `${s.name}, Lv. ${s.level}`) : undefined}
    aria-label={s ? s.name : "Empty"}
    onclick={() => press(p)}
  >
    {#if s}<Art art={{ kind: "icon", id: s.species, form: s.form, female: s.female, egg: s.egg || s.bad }} />{/if}
  </button>
{/snippet}

<div class="pokemon" class:detail>
  <div class="places window">
    <div class="group">
      {#if moving}
        <div class="moving">
          <span>Moving {slotAt(moving)?.name}. Choose a slot.</span>
          <button type="button" class="quiet outlined" onclick={() => (moving = null)}>Cancel</button>
        </div>
      {:else}
        <h2 class="section-label">Party</h2>
      {/if}
      <div class="cells">
        {#each v.party as s, index (index)}{@render cell({ kind: "party", index }, s)}{/each}
      </div>
    </div>
    <div class="group">
      <div class="box-head">
        <button type="button" class="quiet turn" aria-label="Previous Box" onclick={() => step(-1)}><Icon name="chevron" /></button>
        <select aria-label="Box" bind:value={box}>
          {#each v.boxes as b, i (i)}<option value={i}>{b.name} ({b.slots.filter(Boolean).length})</option>{/each}
        </select>
        <button type="button" class="quiet turn next" aria-label="Next Box" onclick={() => step(1)}><Icon name="chevron" /></button>
      </div>
      <div class="cells">
        {#each v.boxes[box].slots as s, index (index)}{@render cell({ kind: "box", number: box, index }, s)}{/each}
      </div>
    </div>
    <div class="last">
      <div class="group">
        <h2 class="section-label">Battle Box{#if v.battleLocked}<span class="badge">Locked</span>{/if}</h2>
        <div class="cells">
          {#each v.battle as s, index (index)}{@render cell({ kind: "battle", index }, s)}{/each}
        </div>
      </div>
      <div class="group">
        <h2 class="section-label">Day Care</h2>
        <div class="cells">
          {#each v.daycare as s, index (index)}{@render cell({ kind: "daycare", index }, s)}{/each}
        </div>
      </div>
    </div>
  </div>
  <div class="about window">
    <button type="button" class="quiet outlined to-places" onclick={() => (detail = false)}>Back to Boxes</button>
    {#key JSON.stringify(at)}
      <MonDetail {at} {slot} onMove={startMove} onRemove={remove} />
    {/key}
  </div>
</div>

<style>
  .pokemon {
    display: grid;
    grid-template-columns: 25.5rem minmax(0, 1fr);
    gap: 1rem;
    min-height: 0;
  }
  .places {
    display: flex;
    flex-direction: column;
    justify-content: space-between;
    gap: 0.8rem;
    padding: 1rem 1.1rem;
    min-height: 0;
    overflow-y: auto;
  }
  .about {
    min-height: 0;
    min-width: 0;
    display: flex;
    flex-direction: column;
  }
  .to-places {
    display: none;
  }
  .cells {
    display: grid;
    grid-template-columns: repeat(6, minmax(0, 1fr));
    gap: 0.3rem;
  }
  .last {
    display: grid;
    grid-template-columns: 6fr 2fr;
    gap: 1.1rem;
  }
  .last .group:last-child .cells {
    grid-template-columns: repeat(2, minmax(0, 1fr));
  }
  .last .section-label {
    white-space: nowrap;
  }
  .cell {
    aspect-ratio: 1;
    padding: 1px;
    min-width: 0;
    background: var(--panel-2);
    border: 2px solid var(--panel-3);
    box-shadow: none;
  }
  .cell.on {
    border-color: var(--accent);
    background: var(--accent-soft);
  }
  .cell.from {
    border: 2px dashed var(--gold);
  }
  .cell.bad {
    border-color: var(--bad);
  }
  .moving {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 0.5rem;
    margin-bottom: 0.4rem;
  }
  .moving button {
    padding: 0.1rem 0.6rem;
  }
  .box-head {
    display: flex;
    gap: 0.3rem;
    margin-bottom: 0.4rem;
  }
  .box-head select {
    flex: 1;
    font-weight: 600;
  }
  .turn {
    padding: 0.2rem 0.5rem;
    transform: rotate(90deg);
  }
  .turn.next {
    transform: rotate(-90deg);
  }
  @media (max-width: 960px) {
    .pokemon {
      grid-template-columns: minmax(0, 1fr);
    }
    .pokemon:not(.detail) .about,
    .pokemon.detail .places {
      display: none;
    }
    .places {
      justify-content: flex-start;
      --side: min(100%, 30rem, 50vh);
    }
    .places > * {
      width: var(--side);
      margin-inline: auto;
    }
    .to-places {
      display: inline-flex;
      margin: 0.9rem 1rem 0;
      align-self: flex-start;
    }
  }
</style>
