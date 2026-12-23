<script lang="ts">
  // A whole number between two limits, sent when the field is left.
  import { editor } from "./editor.svelte";

  let {
    value,
    min = 0,
    max,
    label,
    show = true,
    disabled = false,
    onset,
  }: {
    value: number;
    min?: number;
    max: number;
    label: string;
    /** Whether the label is on the page, or only for a screen reader. */
    show?: boolean;
    disabled?: boolean;
    onset: (n: number) => Promise<boolean>;
  } = $props();

  async function set(el: HTMLInputElement) {
    const n = el.value === "" ? value : Math.min(max, Math.max(min, Math.round(Number(el.value))));
    if (n === value) editor.typing = false;
    else if (await onset(n)) return;
    el.value = String(value);
  }
</script>

{#snippet input()}
  <input
    type="number"
    inputmode="numeric"
    step="1"
    {min}
    {max}
    {value}
    {disabled}
    aria-label={show ? undefined : label}
    oninput={() => (editor.typing = true)}
    onchange={(e) => set(e.currentTarget)}
  />
{/snippet}

{#if show}
  <label class="field"><span>{label}</span>{@render input()}</label>
{:else}
  {@render input()}
{/if}

<style>
  input {
    width: 100%;
    font-variant-numeric: tabular-nums;
    appearance: textfield;
  }
  input::-webkit-inner-spin-button {
    display: none;
  }
</style>
