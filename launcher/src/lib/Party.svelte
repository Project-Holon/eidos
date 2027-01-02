<script lang="ts">
  // The Pokémon a save carries, drawn from the player's ROMs.
  import type { Save } from "./backend";
  import { pics, pixelFit } from "./saveart.svelte";

  let { save }: { save: Save } = $props();
</script>

<span class="party" aria-hidden="true">
  {#each save.party as m, i (i)}
    <span class="mon" title={m.egg ? "Egg" : `${m.name}, Lv. ${m.level}`}>
      {#if m.egg}
        <i class="egg"></i>
      {:else if pics.species[`${save.game}:${m.species}`]}
        <img src={pics.species[`${save.game}:${m.species}`]} alt="" use:pixelFit />
      {/if}
    </span>
  {/each}
</span>

<style>
  .party {
    display: flex;
    gap: 0.15rem;
    min-width: 0;
  }
  .party:empty {
    display: none;
  }
  .mon {
    flex: 0 1 2.5rem;
    width: 2.5rem;
    min-width: 0;
    aspect-ratio: 1;
    display: grid;
    place-items: center;
    overflow: hidden;
  }
  img {
    display: block;
    height: auto;
    image-rendering: pixelated;
  }
  .egg {
    width: 45%;
    aspect-ratio: 4 / 5;
    border-radius: 50% 50% 46% 46% / 58% 58% 42% 42%;
    background: #f1ead2;
    box-shadow: inset -3px -4px 0 rgba(0, 0, 0, 0.12), 0 0 0 2px var(--outline);
  }
</style>
