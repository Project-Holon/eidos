<script lang="ts">
  // The badge case's own pictures: a badge where it is won, its empty slot
  // where not; plain dots while no ROM can draw them.  Without a save the
  // case is empty.
  import type { Save } from "./backend";
  import { pics } from "./saveart.svelte";

  let { save, game = save?.game ?? "" }: { save?: Save; game?: string } = $props();
  const art = $derived(pics.badges[game]);
  const has = (i: number) => ((save?.badgeBits ?? 0) >> i) & 1;
</script>

<span class="case" title="{save?.badges ?? 0} of 8 badges" aria-hidden="true">
  {#each Array(8) as _, i (i)}
    {#if art}<img src={has(i) ? art.badges[i] : art.outlines[i]} alt="" class:off={!has(i)} />{:else}<i class:on={has(i)}></i>{/if}
  {/each}
</span>

<style>
  .case {
    display: flex;
    gap: 0.4rem;
    align-items: center;
    min-height: 1.9rem;
  }
  img {
    width: 0.95rem;
    height: auto;
    aspect-ratio: 1 / 2;
    image-rendering: pixelated;
  }
  /* an empty slot is a dark shape in the game: here a faint one */
  .off {
    opacity: 0.28;
  }
  :global(:root[data-theme="dark"]) .off {
    filter: brightness(0) invert(0.62);
    opacity: 0.55;
  }
  i {
    width: 9px;
    height: 9px;
    border-radius: 50%;
    background: var(--panel-3);
    box-shadow: 0 0 0 1px var(--outline);
  }
  i.on {
    background: var(--gold);
  }
</style>
