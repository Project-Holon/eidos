<script lang="ts">
  // An on/off switch: a check box for the keyboard, a pad and a screen reader.
  let {
    checked,
    label,
    disabled = false,
    title,
    describedby,
    onset,
  }: {
    checked: boolean;
    label: string;
    disabled?: boolean;
    title?: string;
    describedby?: string;
    onset: (on: boolean) => unknown;
  } = $props();
  // what was asked may be refused, or asked about first: the switch shows what is
  async function turn(e: Event & { currentTarget: HTMLInputElement }) {
    const box = e.currentTarget;
    await onset(box.checked);
    box.checked = checked;
  }
</script>

<label class="switch" {title}>
  <input type="checkbox" role="switch" {checked} {disabled} aria-label={label} aria-describedby={describedby} onchange={turn} />
  <span class="track" aria-hidden="true"></span>
</label>

<style>
  .switch {
    position: relative;
    display: inline-flex;
    flex: none;
  }
  input {
    position: absolute;
    opacity: 0;
    inset: 0;
    margin: 0;
    width: 100%;
    height: 100%;
    cursor: pointer;
  }
  input:disabled {
    cursor: not-allowed;
  }
  .track {
    width: 2.3rem;
    height: 1.3rem;
    border-radius: 999px;
    background: var(--panel-3);
    border: 1px solid var(--line-strong);
    position: relative;
    transition: background-color 0.15s;
  }
  .track::after {
    content: "";
    position: absolute;
    top: 2px;
    left: 2px;
    width: calc(1.3rem - 6px);
    height: calc(1.3rem - 6px);
    border-radius: 50%;
    background: var(--muted);
    transition: transform 0.15s, background-color 0.15s;
  }
  input:checked + .track {
    background: var(--accent);
    border-color: var(--accent);
  }
  input:checked + .track::after {
    transform: translateX(1rem);
    background: var(--accent-ink);
  }
  input:disabled + .track {
    opacity: 0.5;
  }
  input:focus-visible + .track {
    outline: 2px solid var(--gold);
    outline-offset: 2px;
  }
</style>
