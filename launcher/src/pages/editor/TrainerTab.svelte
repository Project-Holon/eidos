<script lang="ts">
  import { badgeArt, playerArt, type BadgeArt, type TrainerSet } from "../../lib/backend";
  import { change, editor, lists } from "../../lib/editor.svelte";
  import Choice from "../../lib/Choice.svelte";
  import NumField from "../../lib/NumField.svelte";
  import TextField from "../../lib/TextField.svelte";

  const v = $derived(editor.view!);
  const t = $derived(v.trainer);
  // The Pokemon that have this trainer as their Original Trainer change
  // with the name, the IDs and the gender, unless this is turned off.
  let follow = $state(true);
  const set = (s: TrainerSet) => change({ do: "trainer", set: { ...s, follow: follow && t.own > 0 } });

  let picture = $state<string | null>(null);
  $effect(() => {
    playerArt(v.game, t.female).then((url) => (picture = url));
  });
  let art = $state<BadgeArt | null>(null);
  $effect(() => {
    badgeArt(v.game).then((a) => (art = a));
  });
</script>

<div class="trainer window">
  <div class="who">
    <div class="picture">{#if picture}<img src={picture} alt="" />{/if}</div>
    <Choice
      label="Character"
      show={false}
      value={t.female ? 1 : 0}
      options={[[0, lists().players[0]], [1, lists().players[1]]]}
      onset={(g) => set({ female: g === 1 })}
    />
  </div>
  <div class="facts">
    <div class="grid">
      <TextField label="Name" max={7} value={t.name} onset={(name) => set({ name })} />
      <NumField label="ID No." max={65535} value={t.id} onset={(id) => set({ id })} />
      <NumField label="Secret ID" max={65535} value={t.secret} onset={(secret) => set({ secret })} />
    </div>
    {#if t.own > 0}
      <label class="inline check">
        <input type="checkbox" bind:checked={follow} />
        Update Original Trainer on {t.own} Pokémon
      </label>
    {/if}
    <div class="grid">
      <NumField label="Money" max={9999999} value={t.money} onset={(money) => set({ money })} />
      <div class="field time">
        <span>Play time (hours, minutes, seconds)</span>
        <div class="parts">
          <NumField label="Hours" show={false} max={999} value={t.hours} onset={(hours) => set({ hours })} />
          <span>:</span>
          <NumField label="Minutes" show={false} max={59} value={t.minutes} onset={(minutes) => set({ minutes })} />
          <span>:</span>
          <NumField label="Seconds" show={false} max={59} value={t.seconds} onset={(seconds) => set({ seconds })} />
        </div>
      </div>
    </div>
    <div class="field">
      <span>Badges</span>
      <div class="badges">
        {#each Array(8) as _, i (i)}
          {@const on = ((t.badges >> i) & 1) === 1}
          <button
            type="button"
            class="slot"
            role="checkbox"
            aria-checked={on}
            aria-label="Badge {i + 1}"
            onclick={() => set({ badges: t.badges ^ (1 << i) })}
          >
            {#if art}<img src={on ? art.badges[i] : art.outlines[i]} alt="" />{:else}<i class:on></i>{/if}
          </button>
        {/each}
      </div>
    </div>
  </div>
</div>

<style>
  .trainer {
    display: grid;
    grid-template-columns: 13rem minmax(0, 1fr);
    gap: 1.75rem;
    padding: 1.5rem;
    align-self: start;
    overflow-y: auto;
    max-height: 100%;
  }
  .who {
    display: flex;
    flex-direction: column;
    gap: 0.75rem;
  }
  .picture {
    display: grid;
    place-items: end center;
    height: 16rem;
    padding: 1rem;
    border-radius: var(--radius-s);
    border: 2px solid var(--panel-3);
    background: var(--panel-2);
  }
  .picture img {
    height: 100%;
    max-width: 100%;
    min-height: 0;
    object-fit: contain;
    object-position: bottom;
    image-rendering: pixelated;
  }
  .facts {
    display: flex;
    flex-direction: column;
    gap: 1.1rem;
  }
  .grid {
    display: grid;
    grid-template-columns: repeat(3, minmax(0, 1fr));
    gap: 0.9rem;
  }
  .time {
    grid-column: span 2;
  }
  .parts {
    display: grid;
    grid-template-columns: 1.3fr auto 1fr auto 1fr;
    align-items: center;
    gap: 0.35rem;
  }
  .check {
    gap: 0.6rem;
    margin-top: -0.3rem;
  }
  .badges {
    display: grid;
    grid-template-columns: repeat(8, minmax(0, 4rem));
    gap: 0.4rem;
  }
  .slot {
    justify-content: center;
    padding: 0.35rem 0.2rem;
    background: var(--panel-2);
    border-color: var(--panel-3);
  }
  .slot[aria-checked="true"] {
    border-color: var(--accent);
  }
  .slot img {
    width: 100%;
    max-width: 1.6rem;
    image-rendering: pixelated;
  }
  .slot i {
    width: 1.1rem;
    height: 1.1rem;
    border-radius: 50%;
    background: var(--panel-3);
    box-shadow: 0 0 0 1px var(--outline);
  }
  .slot i.on {
    background: var(--gold);
  }
  @media (max-width: 800px) {
    .trainer {
      grid-template-columns: minmax(0, 1fr);
      gap: 1rem;
      padding: 1rem;
      --pad-x: 1rem;
    }
    .picture {
      height: 9rem;
      padding: 0.6rem;
    }
    .grid {
      grid-template-columns: repeat(2, minmax(0, 1fr));
    }
    .badges {
      grid-template-columns: repeat(4, minmax(0, 1fr));
    }
  }
</style>
