<script lang="ts">
  // The newest release and its notes.  The list is kept while the launcher
  // runs and on disk (src-tauri/src/remote.rs), so only a new release or a
  // first start waits for it.
  import type { Remote } from "./backend";
  import { notesHtml, whatsNew } from "./notes";

  let { remote, failed, onRetry }: { remote: Remote[] | null; failed: boolean; onRetry?: () => void } = $props();
  const latest = $derived(remote?.find((r) => !r.prerelease) ?? null);
  const notes = $derived(latest?.notes ? notesHtml(whatsNew(latest.notes)) : "");
  const released = $derived(
    latest?.published
      ? new Date(latest.published).toLocaleDateString(undefined, { year: "numeric", month: "short", day: "numeric" })
      : "",
  );
</script>

<section class="news" aria-label="What's new" aria-busy={!remote && !failed}>
  {#if latest}
    <header>
      <h2 class="section-label">What's new in {latest.id ?? latest.tag}</h2>
      <span class="faint small">{released}</span>
    </header>
    {#if notes}
      <!-- escaped text with simple markup (lib/notes.ts) -->
      <div class="notes">{@html notes}</div>
    {:else}
      <p class="muted small">No release notes.</p>
    {/if}
  {:else if failed || remote}
    <header><h2 class="section-label">What's new</h2></header>
    <p class="muted small">{failed ? "Could not load the release list." : "No releases yet."}</p>
    {#if failed && onRetry}<div><button onclick={onRetry}>Try again</button></div>{/if}
  {:else}
    <header><span class="skel" style:width="9rem"></span></header>
    <div>
      {#each [92, 78, 85, 60] as w (w)}<span class="skel" style:width="{w}%"></span>{/each}
    </div>
  {/if}
</section>

<style>
  .news {
    display: flex;
    flex-direction: column;
    gap: 0.5rem;
    min-height: 0;
    flex: 1 1 auto;
  }
  header {
    display: flex;
    justify-content: space-between;
    align-items: baseline;
    gap: 1rem;
  }
  .section-label {
    margin: 0;
  }
  .notes {
    position: relative;
    min-height: 0;
    overflow-y: auto;
    line-height: 1.5;
    padding-right: 0.5rem;
  }
  .notes:focus-visible {
    outline: 2px solid var(--accent);
    outline-offset: 4px;
    border-radius: var(--radius-s);
  }
  .notes :global(h4) {
    margin: 0.4rem 0 0.3rem;
    font-size: 0.95rem;
  }
  .notes :global(h4:first-child) {
    margin-top: 0;
  }
  .notes :global(ul) {
    margin: 0 0 0.6rem;
    padding-left: 1.2rem;
  }
  .notes :global(li) {
    margin: 0.2rem 0;
  }
  .notes :global(p) {
    margin: 0 0 0.6rem;
  }
  .skel {
    display: block;
    height: 0.8rem;
    margin: 0.35rem 0 0.6rem;
    border-radius: 0.4rem;
    background: linear-gradient(90deg, var(--panel-2), var(--panel-3), var(--panel-2));
    background-size: 200% 100%;
    animation: skel 1.4s ease-in-out infinite;
  }
  @keyframes skel {
    from {
      background-position: 100% 0;
    }
    to {
      background-position: -100% 0;
    }
  }
  @media (prefers-reduced-motion: reduce) {
    .skel {
      animation: none;
    }
  }
</style>
