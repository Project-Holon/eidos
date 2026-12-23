<script lang="ts">
  // A date the game can hold (2000 to 2099), sent when the field is left.
  import type { EditDate } from "./backend";
  import { editor } from "./editor.svelte";

  let { value, label, onset }: { value: EditDate | null; label: string; onset: (d: EditDate) => Promise<boolean> } =
    $props();

  const two = (n: number) => String(n).padStart(2, "0");
  const text = $derived(value ? `${value.year}-${two(value.month)}-${two(value.day)}` : "");

  async function set(el: HTMLInputElement) {
    const [year, month, day] = el.value.split("-").map(Number);
    if (el.value === text) editor.typing = false;
    else if (el.value && year >= 2000 && year <= 2099 && (await onset({ year, month, day }))) return;
    el.value = text;
    editor.typing = false;
  }
</script>

<label class="field">
  <span>{label}</span>
  <input
    type="date"
    min="2000-01-01"
    max="2099-12-31"
    value={text}
    oninput={() => (editor.typing = true)}
    onblur={(e) => set(e.currentTarget)}
  />
</label>
