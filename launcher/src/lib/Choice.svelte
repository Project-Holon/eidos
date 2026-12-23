<script lang="ts" generics="T extends string | number">
  // One of a few choices, as a row of joined buttons.
  let {
    value,
    options,
    label,
    show = true,
    disabled = false,
    onset,
  }: {
    value: T | null;
    options: [T, string][];
    label: string;
    show?: boolean;
    disabled?: boolean;
    onset: (v: T) => unknown;
  } = $props();
</script>

<div class="field">
  {#if show}<span>{label}</span>{/if}
  <div class="choice" role="radiogroup" aria-label={label}>
    {#each options as [v, text] (v)}
      <button
        type="button"
        role="radio"
        aria-checked={v === value}
        class:on={v === value}
        {disabled}
        onclick={() => v !== value && onset(v)}>{text}</button>
    {/each}
  </div>
</div>

<style>
  .choice {
    display: flex;
    border: 2px solid var(--outline);
    border-radius: var(--radius-s);
    background: var(--bg);
    padding: 2px;
    gap: 2px;
  }
  button {
    flex: 1 1 auto;
    justify-content: center;
    min-width: 0;
    padding: 0.2rem 0.6rem;
    border: 1px solid transparent;
    border-radius: 4px;
    background: transparent;
    box-shadow: none;
    color: var(--muted);
    white-space: nowrap;
  }
  button:hover:not(:disabled):not(.on) {
    color: var(--ink);
    border-color: transparent;
  }
  button.on {
    background: linear-gradient(var(--accent), var(--accent-dark));
    color: var(--accent-ink);
  }
</style>
