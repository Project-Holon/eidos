<script lang="ts">
  // Where the launcher gets its files: for a fork, a private repository or
  // an own build.
  import { open } from "@tauri-apps/plugin-dialog";
  import { showFolder, toast } from "../lib/announce";
  import { getSettings, message, saveSettings } from "../lib/backend";
  import Icon from "../lib/Icon.svelte";

  let { onRefresh, onBack }: { onRefresh: () => Promise<void> | void; onBack: () => void } = $props();

  let repo = $state("");
  let indexUrl = $state("");
  let localBuild = $state("");
  let tokenSet = $state(false);
  // An empty field keeps the saved token.
  let token = $state("");
  let was = $state("");
  const now = () => JSON.stringify([repo, indexUrl, localBuild]);
  const changed = $derived(was !== "" && (JSON.stringify([repo, indexUrl, localBuild]) !== was || token !== ""));

  $effect(() => {
    getSettings()
      .then((s) => {
        repo = s.repo;
        indexUrl = s.indexUrl;
        localBuild = s.localBuild ?? "";
        tokenSet = s.tokenSet;
        was = now();
      })
      .catch((e) => toast(message(e), true));
  });

  async function pickBuild() {
    const path = await open({ directory: true, multiple: false, title: "Local build folder" });
    if (typeof path === "string") localBuild = path;
  }

  async function write(newToken: string | null, done: string) {
    try {
      const s = await saveSettings({ repo: repo.trim(), token: newToken, indexUrl: indexUrl.trim(), localBuild: localBuild.trim() || null });
      // As it was saved: a pasted GitHub address becomes owner/name.
      repo = s.repo;
      indexUrl = s.indexUrl;
      localBuild = s.localBuild ?? "";
      tokenSet = s.tokenSet;
      token = "";
      was = now();
      await onRefresh();
      toast(done);
    } catch (e) {
      toast(message(e), true);
    }
  }
</script>

<section class="sheet">
  <header class="head">
    <button class="quiet back" aria-label="Back to Settings" title="Back" onclick={onBack}><Icon name="back" size={18} /></button>
    <h1>Advanced</h1>
    <span class="grow"></span>
    <button onclick={() => showFolder("root")}><Icon name="folder" size={15} />Open eidos folder</button>
    <button class="primary" disabled={!changed} onclick={() => write(token ? token : null, "Saved.")}><Icon name="check" size={15} />Save</button>
  </header>

  <div class="cols">
    <div class="panel">
      <div class="cap"><h2 class="section-label">Downloads</h2></div>
      <div class="form">
        <label class="field">
          <span>Release repository</span>
          <input bind:value={repo} placeholder="owner/name" />
        </label>
        <label class="field">
          <span>Mod index URL</span>
          <input bind:value={indexUrl} placeholder="https://" />
          <span class="hint">Leave empty to use the katalogos mod list.</span>
        </label>
        <div class="field">
          <span>GitHub token</span>
          <span class="inline">
            <input class="grow" type="password" aria-label={tokenSet ? "GitHub token (saved)" : "GitHub token"} aria-describedby="token-hint" bind:value={token} placeholder={tokenSet ? "Saved" : ""} autocomplete="off" />
            {#if tokenSet}<button onclick={() => write("", "Token removed.")}>Remove</button>{/if}
          </span>
          <span class="hint" id="token-hint">For private repositories only. Stored in plain text in the launcher's settings file.</span>
        </div>
      </div>
    </div>
    <div class="panel">
      <div class="cap"><h2 class="section-label">Local build</h2></div>
      <div class="form">
        <div class="field">
          <span>Folder</span>
          <span class="inline">
            <input class="grow" aria-label="Local build folder" bind:value={localBuild} />
            <button aria-label="Choose local build folder" onclick={pickBuild}><Icon name="folder" size={15} />Choose</button>
          </span>
          <span class="hint">A folder with eidos.exe or eidos_boot.exe. Profiles can then use the version "Local build".</span>
        </div>
      </div>
    </div>
  </div>
</section>

<style>
  .cols {
    align-items: start;
  }
  .form {
    position: relative;
    display: flex;
    flex-direction: column;
    gap: 1.1rem;
    padding-top: 0.6rem;
    overflow-y: auto;
  }
  input {
    width: 100%;
  }
  .inline {
    flex-wrap: nowrap;
  }
</style>
