<script lang="ts">
  import { editMon, type EditMon, type EditSlot, type MonSet, type Place } from "../../lib/backend";
  import { change, editor, lists } from "../../lib/editor.svelte";
  import Art from "../../lib/Art.svelte";
  import Choice from "../../lib/Choice.svelte";
  import DateField from "../../lib/DateField.svelte";
  import Icon from "../../lib/Icon.svelte";
  import NumField from "../../lib/NumField.svelte";
  import Picker from "../../lib/Picker.svelte";
  import TextField from "../../lib/TextField.svelte";

  let { at, slot, onMove, onRemove }: { at: Place; slot: EditSlot | null; onMove: () => void; onRemove: () => void } =
    $props();

  let m = $state.raw<EditMon | null>(null);
  let read = $state(false);
  $effect(() => {
    void editor.rev;
    let live = true;
    editMon(at)
      .then((x) => live && ((m = x), (read = true)))
      .catch(() => {});
    return () => (live = false);
  });

  const set = (s: MonSet) => change({ do: "mon", at, set: s });
  /** A box or a list that was refused goes back to what the save says. */
  async function tick(e: Event, now: boolean, s: MonSet) {
    if (!(await set(s))) (e.target as HTMLInputElement).checked = now;
  }
  async function choose(e: Event, now: number, s: MonSet) {
    if (!(await set(s))) (e.target as HTMLSelectElement).value = String(now);
  }
  const NONE = { id: 0, name: "None" };
  const l = lists();
  const STATS = ["HP", "Attack", "Defense", "Speed", "Sp. Atk", "Sp. Def"];
  const SHORT = ["HP", "Atk", "Def", "Spd", "SpA", "SpD"];
  const GENDERS: [number, string][] = [[0, "Male"], [1, "Female"], [2, "None"]];
  const nature = $derived(m ? l.natures.find((n) => n.id === m!.nature) : undefined);
  const natureNote = (n: { up: number; down: number }) =>
    n.up === n.down ? "" : ` (+${SHORT[n.up]}, -${SHORT[n.down]})`;
  const evTotal = $derived(m ? m.evs.reduce((a, b) => a + b, 0) : 0);
  const at6 = (list: number[], i: number, n: number) => list.map((x, k) => (k === i ? n : x));
  const today = () => {
    const d = new Date();
    return { year: d.getFullYear(), month: d.getMonth() + 1, day: d.getDate() };
  };
</script>

{#if !slot}
  <div class="empty">
    <span class="muted">Empty slot</span>
    <Picker
      label="Add Pokémon"
      button="Add Pokémon"
      options={() => l.species}
      art="icon"
      onpick={(species) => change({ do: "add", at, species, level: 5 })}
    />
  </div>
{:else if read && m}
  <header>
    <div class="front">
      {#key `${m.species}:${m.form}:${m.gender}:${m.shiny}:${m.egg}:${m.bad}`}
        <Art art={{ kind: "front", id: m.species, form: m.form, female: m.gender === 1, shiny: m.shiny, egg: m.egg || m.bad }} />
      {/key}
    </div>
    <div class="title">
      <h2>{m.bad ? "Bad Egg" : m.nickname}</h2>
      <span class="muted">
        {#if m.bad}This Pokémon's data is corrupted.
        {:else if !m.known}The mod that adds this species is disabled.
        {:else}{m.egg ? "Egg, " : ""}{m.speciesName}, Lv. {m.level}{/if}
      </span>
      {#if !m.bad && m.known}
        <div class="checks">
          <label class="inline check"><input type="checkbox" checked={m.shiny} onchange={(e) => tick(e, m!.shiny, { shiny: !m!.shiny })} />Shiny</label>
          <label class="inline check"><input type="checkbox" checked={m.egg} onchange={(e) => tick(e, m!.egg, { egg: !m!.egg })} />Egg</label>
        </div>
      {/if}
    </div>
    <div class="acts">
      {#if !m.bad}<button type="button" onclick={onMove}>Move</button>{/if}
      <button type="button" class="danger" onclick={onRemove}><Icon name="trash" size={15} />Remove</button>
    </div>
  </header>
  {#if !m.bad && m.known}
    <div class="scroll">
      <section>
        <div class="grid">
          <Picker label="Species" value={m.species} text={m.speciesName} options={() => l.species} art="icon" onpick={(species) => set({ species })} />
          <TextField label="Nickname" max={10} value={m.nicknamed ? m.nickname : ""} placeholder={m.speciesName} disabled={m.egg} onset={(nickname) => set({ nickname })} />
          {#if m.forms.length > 1}
            <label class="field">
              <span>Form</span>
              <select value={m.form} onchange={(e) => choose(e, m!.form, { form: Number(e.currentTarget.value) })}>
                {#each m.forms as name, i (i)}<option value={i}>{name}</option>{/each}
              </select>
            </label>
          {/if}
          <NumField label="Level" min={1} max={100} value={m.level} onset={(level) => set({ level })} />
          <NumField label="Exp. Points" max={99999999} value={m.exp} onset={(exp) => set({ exp })} />
          <label class="field">
            <span>Nature</span>
            <select value={m.nature} onchange={(e) => choose(e, m!.nature, { nature: Number(e.currentTarget.value) })}>
              {#each l.natures as n (n.id)}<option value={n.id}>{n.name}{natureNote(n)}</option>{/each}
            </select>
          </label>
          <Picker label="Held item" value={m.item} text={m.item ? m.itemName : "None"} options={() => [NONE, ...l.items]} art="item" onpick={(item) => set({ item })} />
          <label class="field">
            <span>Ball</span>
            <select value={m.ball} onchange={(e) => choose(e, m!.ball, { ball: Number(e.currentTarget.value) })}>
              {#each l.balls as b (b.id)}<option value={b.id}>{b.name}</option>{/each}
            </select>
          </label>
          <NumField label={m.egg ? "Egg cycles left" : "Friendship"} max={255} value={m.friendship} onset={(friendship) => set({ friendship })} />
        </div>
        <div class="choices">
          <Choice
            label="Ability"
            value={m.abilitySlot}
            options={m.abilities.map((a) => [a.slot, a.slot === 2 ? `${a.name} (Hidden)` : a.name])}
            onset={(abilitySlot) => set({ abilitySlot })}
          />
          {#if m.genders.length > 1}
            <Choice label="Gender" value={m.gender} options={GENDERS.filter(([g]) => m!.genders.includes(g))} onset={(gender) => set({ gender })} />
          {/if}
        </div>
      </section>

      <div class="pair">
        <section>
          <h3 class="section-label">Stats</h3>
          <div class="stats">
            <span></span><span class="head">IV</span><span class="head">EV</span><span class="head">Stat</span>
            {#each STATS as name, i (name)}
              <span class:up={nature && nature.up !== nature.down && nature.up === i} class:down={nature && nature.up !== nature.down && nature.down === i}>{name}</span>
              <NumField label="{name} IV" show={false} max={31} value={m.ivs[i]} onset={(n) => set({ ivs: at6(m!.ivs, i, n) })} />
              <NumField label="{name} EV" show={false} max={255} value={m.evs[i]} onset={(n) => set({ evs: at6(m!.evs, i, n) })} />
              <b>{m.stats[i]}</b>
            {/each}
            <span class="muted">Total EVs</span><span></span><span class="sum muted">{evTotal} / 510</span><span></span>
          </div>
        </section>
        <section>
          <h3 class="section-label">Moves</h3>
          <div class="moves">
            <span class="head">Move</span><span class="head">PP</span><span class="head">PP Ups</span>
            {#each m.moves as mv, i (i)}
              <Picker label="Move {i + 1}" show={false} value={mv.id} text={mv.id ? mv.name : "None"} options={() => [NONE, ...l.moves.map((x) => ({ ...x, note: `${x.pp} PP` }))]} onpick={(id) => set({ move: { slot: i, id } })} />
              <NumField label="Move {i + 1} PP" show={false} max={mv.maxPp} value={mv.pp} disabled={!mv.id} onset={(pp) => set({ move: { slot: i, pp } })} />
              <NumField label="Move {i + 1} PP Ups" show={false} max={3} value={mv.ups} disabled={!mv.id} onset={(ups) => set({ move: { slot: i, ups } })} />
            {/each}
          </div>
        </section>
      </div>

      <section>
        <h3 class="section-label">Original Trainer</h3>
        <div class="grid four">
          <TextField label="Name" max={7} value={m.otName} onset={(otName) => set({ otName })} />
          <NumField label="ID No." max={65535} value={m.otId} onset={(otId) => set({ otId })} />
          <NumField label="Secret ID" max={65535} value={m.otSecret} onset={(otSecret) => set({ otSecret })} />
          <Choice label="Gender" value={m.otFemale ? 1 : 0} options={[[0, "Male"], [1, "Female"]]} onset={(g) => set({ otFemale: g === 1 })} />
        </div>
      </section>

      <section>
        <h3 class="section-label">Origin</h3>
        <div class="grid">
          <Picker label="Met at" value={m.metPlace} text={m.metPlace ? m.metPlaceName : "None"} options={() => l.places} onpick={(metPlace) => set({ metPlace })} />
          <DateField label="Date met" value={m.metDate} onset={(metDate) => set({ metDate })} />
          <NumField label="Level met" max={100} value={m.metLevel} onset={(metLevel) => set({ metLevel })} />
          <Picker
            label="Egg received at"
            value={m.eggPlace}
            text={m.eggPlace ? m.eggPlaceName : "Not from an Egg"}
            options={() => [{ id: 0, name: "Not from an Egg" }, ...l.places.filter((p) => p.id !== 0)]}
            onpick={(eggPlace) => set(eggPlace === 0 ? { noEggMet: true } : { eggPlace, ...(m!.eggDate ? {} : { eggDate: today() }) })}
          />
          {#if m.eggPlace !== 0}
            <DateField label="Date Egg received" value={m.eggDate} onset={(eggDate) => set({ eggDate })} />
          {/if}
        </div>
      </section>
    </div>
  {/if}
{/if}

<style>
  .empty {
    flex: 1;
    display: flex;
    flex-direction: column;
    align-items: center;
    justify-content: center;
    gap: 0.9rem;
    padding: 2rem 1rem;
  }
  header {
    display: flex;
    align-items: center;
    gap: 1rem;
    padding: 0.9rem 1.2rem;
    border-bottom: 2px solid var(--panel-3);
  }
  .front {
    flex: none;
    width: 6rem;
    height: 6rem;
    padding: 0.25rem;
    border: 2px solid var(--panel-3);
    border-radius: var(--radius-s);
    background: var(--panel-2);
  }
  .title {
    flex: 1;
    min-width: 0;
  }
  .title h2 {
    font-size: 1.25rem;
    overflow-wrap: anywhere;
  }
  .acts {
    display: flex;
    gap: 0.5rem;
  }
  .scroll {
    --pad-x: 1.2rem;
    margin: 0;
    flex: 1;
    min-height: 0;
    overflow-y: auto;
    padding: 1rem var(--pad-x);
    display: flex;
    flex-direction: column;
    gap: 1.3rem;
    container-type: inline-size;
    scrollbar-gutter: stable;
  }
  section {
    min-width: 0;
  }
  .grid {
    display: grid;
    grid-template-columns: repeat(3, minmax(0, 1fr));
    gap: 0.75rem;
  }
  .grid.four {
    grid-template-columns: repeat(4, minmax(0, 1fr));
  }
  .grid select {
    width: 100%;
  }
  .choices {
    display: flex;
    flex-wrap: wrap;
    align-items: flex-end;
    gap: 0.75rem 1.1rem;
    margin-top: 0.75rem;
  }
  .checks {
    display: flex;
    gap: 1.1rem;
    margin-top: 0.4rem;
  }
  .pair {
    display: grid;
    grid-template-columns: minmax(0, 1fr) minmax(0, 1.15fr);
    gap: 1.75rem;
  }
  .stats,
  .moves {
    display: grid;
    align-items: center;
    gap: 0.35rem 0.5rem;
  }
  .stats {
    grid-template-columns: minmax(4.6rem, 1fr) 3.5rem 4rem 2.5rem;
  }
  .moves {
    grid-template-columns: minmax(0, 1fr) 3.3rem 3.6rem;
  }
  .stats :global(input),
  .moves :global(input) {
    padding: 0.25rem 0.4rem;
    text-align: right;
  }
  .moves :global(.now) {
    padding-block: 0.25rem;
  }
  .stats b,
  .sum {
    text-align: right;
    font-variant-numeric: tabular-nums;
  }
  .sum {
    white-space: nowrap;
    font-size: 0.85em;
  }
  .head {
    font-size: 0.8rem;
    color: var(--muted);
    text-align: right;
  }
  .moves .head:first-child {
    text-align: left;
  }
  .up {
    color: #e0503f;
  }
  .down {
    color: #3d8ee6;
  }
  @container (max-width: 34rem) {
    .grid,
    .grid.four {
      grid-template-columns: repeat(2, minmax(0, 1fr));
    }
    .pair {
      grid-template-columns: minmax(0, 1fr);
      gap: 1.3rem;
    }
  }
  @media (max-width: 640px) {
    header {
      flex-wrap: wrap;
      padding: 0.8rem 1rem;
    }
    .front {
      width: 4.5rem;
      height: 4.5rem;
    }
    .acts {
      width: 100%;
    }
    .acts button {
      flex: 1;
      justify-content: center;
    }
    .scroll {
      --pad-x: 1rem;
    }
  }
</style>
