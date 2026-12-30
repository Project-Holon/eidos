<script lang="ts">
  // The profile a page is about: a card with the game's title scene, which
  // opens the list of profiles, one group under each game's picture.
  import { closeOnBackdrop } from "morphe/dialog";
  import { gameOf, modsList, type Overview, type Profile } from "./backend";
  import { CARD_AT, GAMES, shortName, type Game } from "./games";
  import { modsPlaying } from "./modfit";
  import Icon from "./Icon.svelte";

  let {
    ov,
    profiles,
    scenes,
    selected,
    onSelect,
    note,
    wide = false,
  }: {
    ov: Overview;
    /** The profiles to choose from. */
    profiles: Profile[];
    scenes: Partial<Record<Game, string>>;
    selected: string;
    onSelect: (name: string) => void;
    /** The words under a profile's name; else its mods. */
    note?: (p: Profile) => string;
    /** As wide as its place. */
    wide?: boolean;
  } = $props();

  let face = $state<HTMLButtonElement>();
  let dialog = $state<HTMLDialogElement>();
  let place = $state("");
  let on = $state<Record<string, number>>({});

  const now = $derived(profiles.find((p) => p.name === selected) ?? profiles[0]);
  const groups = $derived(GAMES.map((g) => ({ g, list: profiles.filter((p) => gameOf(p) === g) })).filter((x) => x.list.length));

  const mods = (n: number | undefined) => (n === undefined ? "" : n === 0 ? "No mods" : n === 1 ? "1 mod" : `${n} mods`);
  const words = (p: Profile) => (note ? note(p) : mods(on[p.name])) + (ov.running.includes(p.name) ? " · Running" : "");

  function count() {
    if (note) return;
    for (const p of profiles)
      modsList(p.name)
        .then((m) => (on = { ...on, [p.name]: modsPlaying(ov, p, m).length }))
        .catch(() => {});
  }

  $effect(count);

  function open() {
    if (!face || !dialog) return;
    count();
    // under the card, as wide as it, as high as the window has room
    const r = face.getBoundingClientRect();
    const zoom = r.width / face.offsetWidth || 1;
    place = `left:${r.left / zoom}px;top:${r.bottom / zoom + 4}px;width:${face.offsetWidth}px;max-height:${(innerHeight - r.bottom) / zoom - 16}px`;
    dialog.showModal();
    const at = dialog.querySelector<HTMLElement>('[aria-selected="true"]');
    at?.focus();
    at?.scrollIntoView({ block: "nearest" });
  }

  function pick(name: string) {
    dialog?.close();
    if (name !== selected) onSelect(name);
  }

  // Up and down go through the list, as in a menu.
  function onKey(e: KeyboardEvent) {
    const step = e.key === "ArrowDown" ? 1 : e.key === "ArrowUp" ? -1 : 0;
    if (!step || !dialog) return;
    e.preventDefault();
    const all = [...dialog.querySelectorAll<HTMLElement>("[role=option]")];
    const i = all.indexOf(document.activeElement as HTMLElement);
    all[Math.min(all.length - 1, Math.max(0, i + step))]?.focus();
  }
</script>

{#snippet pic(g: Game)}
  {#if scenes[g]}<span class="pic" style:background-image={`url(${scenes[g]})`} style:background-position={CARD_AT[g]}></span>{/if}
{/snippet}

{#if now}
  <button type="button" class="face" class:wide bind:this={face} aria-haspopup="listbox" aria-label={`Profile: ${now.name}, ${shortName(gameOf(now))}`} title={now.name} onclick={open}>
    {@render pic(gameOf(now))}
    <span class="words">
      <strong>{now.name}</strong>
      <small>{[now.name === shortName(gameOf(now)) ? "" : shortName(gameOf(now)), words(now)].filter(Boolean).join(" · ")}</small>
    </span>
    <span class="arrow"><Icon name="chevron" size={18} /></span>
  </button>
{/if}

<dialog bind:this={dialog} class="menu" style={place} aria-label="Profile" onclick={(e) => closeOnBackdrop(e, dialog)}>
  <!-- svelte-ignore a11y_interactive_supports_focus (each option takes the focus) -->
  <div class="list" role="listbox" aria-label="Profile" onkeydown={onKey}>
    {#each groups as { g, list } (g)}
      <div role="group" aria-label={shortName(g)}>
        <p class="game" aria-hidden="true">{@render pic(g)}{shortName(g)}</p>
        {#each list as p (p.name)}
          <button type="button" class="item" class:on={p.name === selected} role="option" aria-selected={p.name === selected} title={p.name} onclick={() => pick(p.name)}>
            <strong>{p.name}</strong>
            <small>{words(p)}</small>
            {#if p.name === selected}<span class="arrow"><Icon name="check" size={16} /></span>{/if}
          </button>
        {/each}
      </div>
    {/each}
  </div>
</dialog>

<svelte:window onresize={() => dialog?.close()} />

<style>
  .face {
    position: relative;
    overflow: hidden;
    gap: 0.8rem;
    padding: 0 0.8rem 0 0;
    text-align: left;
  }
  .face {
    flex: none;
    width: 19rem;
    max-width: 100%;
    height: 3.4rem;
    background: linear-gradient(135deg, var(--panel), var(--panel-2));
    border-radius: var(--radius);
  }
  .face.wide {
    width: 100%;
  }
  .item {
    width: 100%;
    min-height: 2.35rem;
    gap: 0.6rem;
    padding: 0.3rem 0.8rem;
    text-align: left;
    background: none;
    border-color: transparent;
    box-shadow: none;
    border-radius: var(--radius-s);
  }
  .item:hover,
  .item:focus-visible {
    background: var(--panel-3);
  }
  .item.on {
    color: var(--accent-ink);
    background: linear-gradient(90deg, var(--accent), var(--accent-dark));
  }
  /* the title scene with the stage's slanted edge */
  .pic {
    flex: none;
    align-self: stretch;
    width: 5.6rem;
    background-color: var(--panel-3);
    background-size: cover;
    clip-path: polygon(0 0, 100% 0, calc(100% - 0.9rem) 100%, 0 100%);
  }
  .game > .pic {
    margin-left: -0.8rem;
  }
  /* no title scene yet: the words start at the edge */
  .face > .words:first-child {
    padding-left: 0.8rem;
  }
  .game {
    display: flex;
    align-items: center;
    gap: 0.7rem;
    height: 2.4rem;
    margin: 0 0 0.25rem;
    padding-left: 0.8rem;
    overflow: hidden;
    border-radius: var(--radius-s);
    background: var(--panel-2);
    font-weight: 700;
  }
  .item strong {
    flex: 1 1 auto;
    min-width: 0;
    font-weight: 600;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .item small {
    flex: none;
    color: var(--muted);
    font-weight: 500;
    font-size: 0.8rem;
  }
  .words {
    flex: 1 1 auto;
    min-width: 0;
    display: flex;
    flex-direction: column;
    line-height: 1.3;
  }
  .words strong,
  .words small {
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .words small {
    min-height: 1.3em;
    color: var(--muted);
    font-weight: 500;
    font-size: 0.78rem;
  }
  .item.on small {
    color: color-mix(in srgb, var(--accent-ink) 82%, transparent);
  }
  .arrow {
    flex: none;
    display: grid;
    color: var(--muted);
  }
  .item .arrow {
    color: inherit;
  }

  .menu {
    position: fixed;
    margin: 0;
    padding: 0;
    box-sizing: border-box;
    min-width: 15rem;
    color: var(--ink);
    background: var(--panel);
    border: 2px solid var(--outline);
    border-radius: var(--radius);
    box-shadow:
      inset 0 0 0 2px var(--rim),
      0 14px 30px rgba(0, 0, 0, 0.45);
    overflow: hidden;
  }
  .menu[open] {
    display: flex;
  }
  .menu::backdrop {
    background: transparent;
  }
  .list {
    position: relative;
    flex: 1;
    min-width: 0;
    overflow-y: auto;
    padding: 0.6rem;
    display: flex;
    flex-direction: column;
    gap: 0.6rem;
  }
</style>
