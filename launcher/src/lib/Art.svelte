<script lang="ts">
  // A picture of the open save's game, fetched when it comes into view.
  import { editArt, type EditArt } from "./backend";

  let { art, alt = "" }: { art: EditArt; alt?: string } = $props();
  let src = $state<string | null>(null);
  let near = $state(false);

  function watch(el: HTMLElement) {
    const io = new IntersectionObserver((e) => {
      if (e.some((x) => x.isIntersecting)) {
        near = true;
        io.disconnect();
      }
    });
    io.observe(el);
    return { destroy: () => io.disconnect() };
  }

  $effect(() => {
    if (!near) return;
    let live = true;
    editArt(art).then((url) => live && (src = url));
    return () => (live = false);
  });
</script>

<span class="art" use:watch>{#if src}<img {src} {alt} />{/if}</span>

<style>
  .art {
    display: grid;
    place-items: center;
    width: 100%;
    height: 100%;
    min-width: 0;
    min-height: 0;
  }
  img {
    width: 100%;
    height: 100%;
    object-fit: contain;
    image-rendering: pixelated;
  }
</style>
