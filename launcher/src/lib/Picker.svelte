<script lang="ts">
  // A choice from a long list (species, items, moves, places), in a dialog
  // with a search box: a controller moves through it and Back closes it.
  import { tick } from "svelte";
  import { closeOnBackdrop } from "morphe/dialog";
  import Art from "./Art.svelte";
  import Icon from "./Icon.svelte";

  type Option = { id: number; name: string; note?: string };
  let {
    value = null,
    text = "",
    options,
    label,
    show = true,
    art,
    button = "",
    disabled = false,
    onpick,
  }: {
    /** The chosen entry; null for a button that adds one. */
    value?: number | null;
    /** The chosen entry's name (it may not be in the list). */
    text?: string;
    options: () => Option[];
    label: string;
    show?: boolean;
    /** Each entry has a picture: an item's or a species'. */
    art?: "item" | "icon";
    /** The text of a button that adds an entry. */
    button?: string;
    disabled?: boolean;
    onpick: (id: number) => unknown;
  } = $props();

  let dialog = $state<HTMLDialogElement>();
  let list = $state<HTMLElement>();
  let box = $state<HTMLInputElement>();
  let all = $state.raw<Option[]>([]);
  let open = $state(false);
  let query = $state("");
  const shown = $derived.by(() => {
    const q = query.trim().toLowerCase();
    if (!q) return all;
    const first = all.filter((o) => o.name.toLowerCase().startsWith(q) || String(o.id) === q);
    const rest = all.filter((o) => !first.includes(o) && o.name.toLowerCase().includes(q));
    return [...first, ...rest];
  });

  async function ask() {
    all = options();
    query = "";
    open = true;
    dialog?.showModal();
    await tick();
    box?.focus();
    list?.querySelector('[aria-selected="true"]')?.scrollIntoView({ block: "center" });
  }

  /** Enter takes the first match. The key ends here: the button behind the
   * dialog has the focus next and would open it again. */
  function onKey(e: KeyboardEvent) {
    if (e.key !== "Enter") return;
    e.preventDefault();
    if (query && shown.length > 0) pick(shown[0].id);
  }

  function pick(id: number) {
    dialog?.close();
    if (id !== value) onpick(id);
  }
</script>

{#snippet face()}
  <button type="button" class="now" {disabled} onclick={ask} aria-haspopup="dialog" aria-label={show ? undefined : label}>
    {#if art && value}<span class="pic"><Art art={{ kind: art, id: value }} /></span>{/if}
    <span class="text">{text}</span>
    <Icon name="chevron" size={14} />
  </button>
{/snippet}

{#if button}
  <button type="button" class="primary" {disabled} onclick={ask}><Icon name="plus" size={15} />{button}</button>
{:else if show}
  <div class="field"><span>{label}</span>{@render face()}</div>
{:else}
  {@render face()}
{/if}

<dialog bind:this={dialog} class="modal" aria-label={label} onclick={(e) => closeOnBackdrop(e, dialog)} onclose={() => (open = false)}>
  {#if open}
    <div class="body">
      <h2>{label}</h2>
      <input
        type="search"
        placeholder="Search"
        aria-label="Search"
        bind:this={box}
        bind:value={query}
        onkeydown={onKey}
      />
      <div class="list" role="listbox" aria-label={label} bind:this={list}>
        {#each shown as o (o.id)}
          <button type="button" class="row-item" role="option" aria-selected={o.id === value} onclick={() => pick(o.id)}>
            {#if art}<span class="pic">{#if o.id}<Art art={{ kind: art, id: o.id }} />{/if}</span>{/if}
            <span class="label">{o.name}</span>
            {#if o.note}<span class="note">{o.note}</span>{/if}
          </button>
        {:else}
          <p class="muted none">No matches.</p>
        {/each}
      </div>
      <div class="buttons"><button type="button" class="quiet outlined" onclick={() => dialog?.close()}>Cancel</button></div>
    </div>
  {/if}
</dialog>

<style>
  .now {
    width: 100%;
    min-width: 0;
    font-weight: 400;
    text-align: left;
    padding: 0.35rem 0.55rem;
    background: var(--bg);
    box-shadow: none;
  }
  .now .text {
    flex: 1;
    min-width: 0;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .now :global(svg) {
    flex: none;
    color: var(--muted);
  }
  .pic {
    flex: none;
    width: 1.75rem;
    height: 1.75rem;
  }
  .now .pic {
    margin: -0.25rem 0;
  }
  .body {
    display: flex;
    flex-direction: column;
    gap: 0.6rem;
    height: min(34rem, 75vh);
  }
  .body h2 {
    margin: 0;
  }
  .list {
    position: relative;
    flex: 1;
    min-height: 0;
    overflow-y: auto;
    padding: 2px;
  }
  .row-item {
    content-visibility: auto;
    contain-intrinsic-height: auto 2.1rem;
  }
  .note {
    font-variant-numeric: tabular-nums;
    opacity: 0.7;
    font-size: 0.85em;
  }
  .none {
    text-align: center;
    padding: 1rem;
  }
  .body .buttons {
    margin-top: 0;
  }
</style>
