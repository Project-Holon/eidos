<script lang="ts">
  import { toast } from "morphe/menu.svelte";
  import { closeEditor, editor, leaveEditor, save, unsaved } from "../lib/editor.svelte";
  import Choice from "../lib/Choice.svelte";
  import Icon from "../lib/Icon.svelte";
  import BagTab from "./editor/BagTab.svelte";
  import DexTab from "./editor/DexTab.svelte";
  import PokemonTab from "./editor/PokemonTab.svelte";
  import TrainerTab from "./editor/TrainerTab.svelte";

  let { onDone }: { onDone: () => void } = $props();

  type Tab = "trainer" | "pokemon" | "bag" | "dex";
  let tab = $state<Tab>("trainer");
  const TABS: [Tab, string][] = [
    ["trainer", "Trainer"],
    ["pokemon", "Pokémon"],
    ["bag", "Bag"],
    ["dex", "Pokédex"],
  ];

  async function write() {
    if (!(await save())) return;
    toast(`Save ${editor.slot} updated.`);
    closeEditor();
    onDone();
  }
</script>

{#if editor.view}
  <section class="editor">
    <header>
      <h1>Save {editor.slot}<span class="muted">{editor.profile}</span></h1>
      <div class="tabs"><Choice label="Page" show={false} value={tab} options={TABS} onset={(t) => (tab = t)} /></div>
      <div class="acts">
        <button type="button" onclick={() => leaveEditor(onDone)}>Cancel</button>
        <button type="button" class="primary" disabled={editor.busy || !unsaved()} onclick={write}>
          <Icon name="check" size={15} />Save
        </button>
      </div>
    </header>
    {#if tab === "trainer"}<TrainerTab />{:else if tab === "pokemon"}<PokemonTab />{:else if tab === "bag"}<BagTab />{:else}<DexTab />{/if}
  </section>
{/if}

<style>
  .editor {
    display: grid;
    grid-template-rows: auto minmax(0, 1fr);
    gap: 1rem;
    min-height: 0;
  }
  .editor > header {
    display: grid;
    grid-template-columns: 1fr auto 1fr;
    align-items: center;
    gap: 1rem;
  }
  h1 {
    font-size: 1.45rem;
    white-space: nowrap;
  }
  h1 span {
    font-size: 0.95rem;
    font-weight: 500;
    margin-left: 0.6rem;
  }
  .tabs :global(button) {
    padding: 0.3rem 1rem;
  }
  .acts {
    display: flex;
    justify-content: flex-end;
    gap: 0.5rem;
  }
  @media (max-width: 860px) {
    .editor > header {
      grid-template-columns: 1fr auto;
      gap: 0.6rem;
    }
    .tabs {
      grid-row: 2;
      grid-column: 1 / -1;
    }
    .tabs :global(button) {
      padding: 0.3rem 0.4rem;
    }
  }
</style>
