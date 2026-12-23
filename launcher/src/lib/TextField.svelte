<script lang="ts">
  // A name of the game, sent when the field is left.
  import { editor } from "./editor.svelte";

  let {
    value,
    max,
    label,
    placeholder = "",
    disabled = false,
    onset,
  }: {
    value: string;
    max: number;
    label: string;
    placeholder?: string;
    disabled?: boolean;
    onset: (s: string) => Promise<boolean>;
  } = $props();

  async function set(el: HTMLInputElement) {
    if (el.value === value) editor.typing = false;
    else if (await onset(el.value)) return;
    el.value = value;
  }
</script>

<label class="field">
  <span>{label}</span>
  <input
    {value}
    maxlength={max}
    {placeholder}
    {disabled}
    autocomplete="off"
    spellcheck="false"
    oninput={() => (editor.typing = true)}
    onchange={(e) => set(e.currentTarget)}
  />
</label>
