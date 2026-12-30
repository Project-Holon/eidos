<script lang="ts">
  import { onMount } from "svelte";
  import { listen } from "@tauri-apps/api/event";
  import { announce, keepFocus, stageAnnouncer, toast } from "../lib/announce";
  import { installVersion, knownRemote, listRemote, message, removeVersion, type Overview, type Remote } from "../lib/backend";
  import Icon from "../lib/Icon.svelte";
  import Switch from "../lib/Switch.svelte";
  import { preReleases, setPreReleases } from "../lib/updater.svelte";

  let { ov, onRefresh, onBack }: { ov: Overview; onRefresh: () => Promise<void> | void; onBack: () => void } = $props();

  let remote = $state<Remote[] | null>(knownRemote());
  let error = $state<string | null>(null);
  let loading = $state(false);
  let busy = $state<string | null>(null);
  let stage = $state("");

  async function load(fresh = false) {
    loading = true;
    error = null;
    try {
      remote = await listRemote(fresh);
    } catch (e) {
      error = message(e);
    } finally {
      loading = false;
    }
  }

  const sayStage = stageAnnouncer();
  let installedHead = $state<HTMLElement>();

  async function install(tag: string, name: string, row: HTMLElement | null) {
    busy = tag;
    announce(`Installing ${name}`);
    try {
      await installVersion(tag);
      toast("Installed.");
      await onRefresh();
      await load(true);
    } catch (e) {
      toast(message(e), true);
    } finally {
      busy = null;
      stage = "";
      keepFocus(row); // the button became the word "Installed"
    }
  }

  async function remove(id: string) {
    try {
      await removeVersion(id);
      announce(`eidos ${id} removed`);
      await onRefresh();
      keepFocus(installedHead);
      await load(true);
    } catch (e) {
      toast(message(e), true);
    }
  }

  let pre = $state(false);
  preReleases().then((on) => (pre = on)).catch(() => {});
  async function switchPre(on: boolean) {
    pre = on;
    await setPreReleases(on);
    await load(true);
  }
  // Which profiles hold a version: it cannot be removed while one does.
  const users = (id: string) => ov.profiles.filter((p) => p.version === id).map((p) => p.name);

  const size = (n: number | null) => (n == null ? "" : `${(n / 1048576).toFixed(1)} MB`);
  const date = (s: string | null) =>
    s ? new Date(s).toLocaleDateString(undefined, { year: "numeric", month: "short", day: "numeric" }) : "";
  const newest = $derived(remote?.find((r) => !r.prerelease)?.tag);

  onMount(() => {
    load();
    const stop = listen<[string, string]>("install-progress", (e) => {
      stage = e.payload[1];
      sayStage(stage);
    });
    return () => {
      stop.then((f) => f());
    };
  });
</script>

<section class="sheet">
  <header class="head">
    <button class="quiet back" aria-label="Back to Settings" title="Back" onclick={onBack}><Icon name="back" size={18} /></button>
    <h1>Versions</h1>
  </header>

  <div class="cols">
    <div class="panel">
      <div class="cap">
        <h2 class="section-label" bind:this={installedHead}>Installed</h2>
        <span class="count">{ov.installed.length}</span>
      </div>
      <ul class="list">
        {#if ov.localBuild}
          <li class="line">
            <div class="name"><b>Local build</b><small title={ov.localBuild}>{ov.localBuild}</small></div>
            {#if !ov.localOk}<span class="badge bad">No eidos program</span>{/if}
          </li>
        {/if}
        {#each ov.installed as id, i (id)}
          {@const by = users(id)}
          <li class="line">
            <div class="name"><b>eidos {id}</b>{#if by.length}<small>Used by {by.join(", ")}</small>{/if}</div>
            {#if i === 0}<span class="badge">Newest</span>{/if}
            <button class="danger" disabled={by.length > 0} title={by.length ? "A profile uses this version" : undefined} aria-label={`Remove eidos ${id}`} onclick={() => remove(id)}>Remove</button>
          </li>
        {/each}
        {#if !ov.localBuild && !ov.installed.length}<li class="none muted">No versions installed.</li>{/if}
      </ul>
    </div>

    <div class="panel">
      <div class="cap">
        <h2 class="section-label">Releases</h2>
        <button class="quiet again" disabled={loading} onclick={() => load(true)} title="Refresh" aria-label={loading ? "Loading releases" : "Refresh releases"}><Icon name="refresh" size={14} /></button>
      </div>
      <div class="line">
        <span class="name"><b>Show pre-releases</b></span>
        <Switch checked={pre} label="Show pre-releases" onset={switchPre} />
      </div>
      {#if error}<p class="bad small" role="alert">{error}</p>{/if}
      <ul class="list" aria-busy={loading}>
        {#if remote}
          {#each remote as r (r.tag)}
            <li class="line">
              <div class="name">
                <b>{r.name}</b>
                <small>{[date(r.published), size(r.size)].filter(Boolean).join(" · ")}</small>
              </div>
              {#if r.tag === newest}<span class="badge accent">Latest</span>{/if}
              {#if r.prerelease}<span class="badge">Pre-release</span>{/if}
              {#if r.installed}
                <span class="badge ok"><Icon name="check" size={13} />Installed</span>
              {:else if !r.available}
                <span class="badge">Not for this system</span>
              {:else}
                <button
                  class:primary={r.tag === newest && busy !== r.tag}
                  disabled={busy !== null}
                  aria-label={`${busy === r.tag ? stage || "Installing" : "Install"} ${r.name}`}
                  onclick={(e) => install(r.tag, r.name, e.currentTarget.closest("li"))}>{busy === r.tag ? stage || "Installing" : "Install"}</button
                >
              {/if}
            </li>
          {:else}
            <li class="none muted">No releases.</li>
          {/each}
        {:else if !error}
          <li class="none muted">Loading releases</li>
        {:else}
          <li class="none"><button onclick={() => load(true)}>Try again</button></li>
        {/if}
      </ul>
    </div>
  </div>
</section>

<style>
  .cols {
    grid-template-columns: minmax(0, 0.8fr) minmax(0, 1fr);
  }
  .again {
    padding: 0.1rem 0.35rem;
  }
  .none {
    text-align: center;
    padding: 2rem 0;
  }
  .name small {
    white-space: nowrap;
  }
  @media (max-width: 860px) {
    .cols {
      grid-template-columns: minmax(0, 1fr);
    }
  }
</style>
