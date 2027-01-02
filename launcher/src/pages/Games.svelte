<script lang="ts">
  // The first page: the chosen game with its last save, its profiles and
  // Play; a card for each game once there are two.  Without a ROM it asks
  // for one.
  import { onMount } from "svelte";
  import { listen } from "@tauri-apps/api/event";
  import { getCurrentWebview } from "@tauri-apps/api/webview";
  import { announce, focused, keepFocus, stageAnnouncer, toast } from "../lib/announce";
  import {
    LATEST,
    LOCAL,
    coverArt,
    createProfile,
    dismissSpeechHint,
    gameOf,
    installVersion,
    languageName,
    modsList,
    logoArt,
    message,
    newerThan,
    play,
    romState,
    saves as listSaves,
    setProfileLayout,
    speechHint,
    supportsOneScreen,
    versionLabel,
    type Layout,
    type Overview,
    type Profile,
    type Remote,
    type RomView,
    type Save,
  } from "../lib/backend";
  import { CARD_AT, GAMES, SCENE_AT, fullName, shortName, type Game } from "../lib/games";
  import { ago, drawBadges, drawSaves, playTime, saveWords } from "../lib/saveart.svelte";
  import { modsPlaying } from "../lib/modfit";
  import { MOBILE } from "../lib/platform";
  import Badges from "../lib/Badges.svelte";
  import Icon from "../lib/Icon.svelte";
  import Party from "../lib/Party.svelte";
  import dragon from "../assets/dragon.png";
  import dragonDay from "../assets/dragon-day.png";

  let {
    ov,
    roms,
    own,
    scenes,
    selected,
    current,
    game,
    remote,
    remoteFailed,
    addingRom,
    onSelect,
    profileFor,
    onPick,
    onRefresh,
    onRemote,
    onNews,
    onGoto,
    onOpen,
    onAddFiles,
    onAddFolder,
    onDropped,
  }: {
    ov: Overview;
    roms: RomView[];
    own: Game[];
    scenes: Partial<Record<Game, string>>;
    selected: string;
    current: Profile | undefined;
    game: Game;
    remote: Remote[] | null;
    remoteFailed: boolean;
    addingRom: boolean;
    onSelect: (name: string) => void;
    profileFor: (g: Game) => string;
    onPick: (g: Game) => void;
    onRefresh: () => Promise<void> | void;
    onRemote: (fresh?: boolean) => Promise<void> | void;
    onNews: () => void;
    onGoto: (page: "settings" | "versions") => void;
    onOpen: (part: "saves" | "mods" | "options") => void;
    onAddFiles: () => void;
    onAddFolder: () => void;
    onDropped: (paths: string[]) => void;
  } = $props();

  let head = $state<HTMLElement>();
  const profiles = $derived(ov.profiles.filter((p) => gameOf(p) === game));

  // ---- pictures -----------------------------------------------------------
  // The legendary from the ROM stands in until the title scene is made.
  let covers = $state<Partial<Record<Game, string>>>({});
  // A logo as the cartridge has it keeps its square dots.
  function dots(e: Event) {
    const img = e.currentTarget as HTMLImageElement;
    img.classList.toggle("dots", img.naturalWidth <= 256);
  }
  let logos = $state<Partial<Record<Game, string>>>({});
  $effect(() => {
    for (const g of own) {
      if (!covers[g]) coverArt(g).then((url) => url && (covers = { ...covers, [g]: url }));
      if (!logos[g]) logoArt(g).then((url) => url && (logos = { ...logos, [g]: url }));
    }
  });

  // ---- the version Play starts --------------------------------------------
  const version = $derived.by(() => {
    if (!current) return null;
    if (current.version === LATEST) return ov.installed[0] ?? (ov.localOk ? LOCAL : null);
    if (current.version === LOCAL) return ov.localOk ? LOCAL : null;
    return ov.installed.includes(current.version) ? current.version : null;
  });
  const running = $derived(ov.running.includes(selected));
  const canOne = $derived(supportsOneScreen(version));
  const layout = $derived<Layout>(canOne && current?.layout !== "classic" ? "one" : "classic");
  // Black 2 and White 2 need an eidos that has them.
  const knowsGame = $derived(!version || (ov.plays[version] ?? ["black", "white"]).includes(game));
  const rom = $derived(romState(roms, game));

  // ---- new versions -------------------------------------------------------
  let updating = $state(false);
  let stage = $state("");
  const sayStage = stageAnnouncer();
  const update = $derived.by(() => {
    if (!remote || !current || current.version !== LATEST) return null;
    const r = remote.find((x) => !x.prerelease && x.available);
    if (!r || r.installed) return null;
    const have = ov.installed[0];
    return !have || newerThan(r.id ?? r.tag, have) ? r : null;
  });
  async function installUpdate(r: Remote) {
    updating = true;
    announce(`Installing eidos ${r.id ?? r.tag}`);
    try {
      await installVersion(r.tag);
      toast(`eidos ${r.id ?? r.tag} installed.`);
      await onRefresh();
      await onRemote(true);
    } catch (e) {
      toast(message(e), true);
    } finally {
      updating = false;
      stage = "";
    }
  }
  let saidUpdate = "";
  $effect(() => {
    const id = update ? (update.id ?? update.tag) : "";
    if (id && id !== saidUpdate && !updating) announce(`eidos ${id} is available`);
    saidUpdate = id;
  });
  // A first start (no version installed, none built here): the latest
  // release installs by itself, once.
  let autoInstalled = false;
  $effect(() => {
    if (autoInstalled || updating || !update || ov.installed.length || ov.localOk) return;
    autoInstalled = true;
    installUpdate(update);
  });

  // The newest release, whose notes the What's new button opens.
  const latest = $derived(remote?.find((r) => !r.prerelease) ?? null);
  const released = $derived(
    latest?.published
      ? new Date(latest.published).toLocaleDateString(undefined, { year: "numeric", month: "short", day: "numeric" })
      : "",
  );

  // ---- saves and mods of the chosen profile -------------------------------
  // Kept for each profile, so that a change of profile shows at once.
  let savesOf = $state<Record<string, Save[]>>({});
  const saveList = $derived(savesOf[selected] ?? null);
  const shown = $derived(saveList?.filter((s) => s.game === game) ?? []);
  // The save the game opens with: the one chosen in the game, else the newest.
  const lastSave = (list: Save[]) => list.find((s) => s.current) ?? [...list].sort((a, b) => b.saved - a.saved)[0];
  const last = $derived(lastSave(shown));
  // How many mods each profile has on: they differ, and mods can conflict.
  let modsOn = $state<Record<string, number>>({});
  // Each game's last save on its card, of the profile the card opens.
  let places = $state<Partial<Record<Game, string>>>({});

  $effect(() => {
    void ov.running.length;
    if (own.includes(game)) drawBadges(game);
    for (const p of profiles)
      listSaves(p.name)
        .catch(() => [] as Save[])
        .then((list) => {
          savesOf = { ...savesOf, [p.name]: list };
          drawSaves(list);
        });
  });
  $effect(() => {
    void ov.running.length;
    for (const p of profiles)
      modsList(p.name)
        .then((m) => (modsOn = { ...modsOn, [p.name]: modsPlaying(ov, p, m).length }))
        .catch(() => {});
  });
  $effect(() => {
    void ov.running.length;
    if (own.length < 2) return;
    for (const g of own) {
      const name = g === game ? selected : profileFor(g);
      listSaves(name)
        .catch(() => [] as Save[])
        .then((list) => {
          const s = lastSave(list.filter((x) => x.game === g));
          places = { ...places, [g]: s ? s.place || "Saved" : "No saves" };
        });
    }
  });

  // ---- play ---------------------------------------------------------------
  let starting = $state(false);
  let error = $state<string | null>(null);
  $effect(() => {
    void selected;
    error = null;
  });
  async function start() {
    error = null;
    starting = true;
    announce("Starting eidos");
    try {
      await play(selected, undefined, layout);
      await onRefresh();
    } catch (e) {
      error = message(e);
      toast(error, true);
    } finally {
      starting = false;
    }
  }
  async function setLayout(to: Layout) {
    try {
      await setProfileLayout(selected, to);
      await onRefresh();
    } catch (e) {
      toast(message(e), true);
    }
  }

  // ---- new profile --------------------------------------------------------
  let dialog = $state<HTMLDialogElement>();
  let newName = $state("");
  let newError = $state("");
  async function create() {
    if (!newName.trim()) return;
    newError = "";
    try {
      const p = await createProfile(newName.trim(), game);
      await onRefresh();
      onSelect(p.name);
      dialog?.close();
      toast("Profile created.");
    } catch (e) {
      newError = message(e);
    }
  }

  // ---- the line for screen reader users -----------------------------------
  const HINT = "eidos can read the game aloud through your screen reader. Turn it on in Settings.";
  let hint = $state(false);
  onMount(() => {
    if (!MOBILE)
      speechHint()
        .then((on) => {
          hint = on;
          if (on) announce(HINT);
        })
        .catch(() => {});
    const stop = listen<[string, string]>("install-progress", (e) => {
      stage = e.payload[1];
      sayStage(stage);
    });
    return () => {
      stop.then((f) => f());
    };
  });
  async function putAway() {
    hint = false;
    dismissSpeechHint().catch((e) => toast(message(e), true));
    await keepFocus(head);
  }

  // ---- ROMs dropped on the window -----------------------------------------
  let dropping = $state(false);
  onMount(() => {
    const un = getCurrentWebview().onDragDropEvent((e) => {
      if (e.payload.type === "enter") dropping = true;
      else if (e.payload.type === "leave") dropping = false;
      else if (e.payload.type === "drop") {
        dropping = false;
        onDropped(e.payload.paths);
      }
    });
    un.catch(() => {});
    return () => {
      un.then((f) => f()).catch(() => {});
    };
  });

  const modWords = (n: number | undefined) => (n === undefined ? "" : n === 0 ? "No mods" : n === 1 ? "1 mod" : `${n} mods`);
  // What stands between the player and Play, with the way past it.
  const stop = $derived.by(() => {
    if (running) return null;
    if (rom === "missing") return { text: `The ${shortName(game)} ROM is missing.`, act: "Settings", to: "settings" as const };
    if (rom !== "ok") return { text: `The ${shortName(game)} ROM cannot be used.`, act: "Settings", to: "settings" as const };
    if (updating) return null;
    if (!version)
      return {
        text:
          current && current.version !== LATEST && current.version !== LOCAL
            ? `eidos ${current.version} is not installed.`
            : remoteFailed
              ? "eidos is not installed, and the release list could not be loaded."
              : "eidos is not installed.",
        act: "Versions",
        to: "versions" as const,
      };
    if (!knowsGame) return { text: `eidos ${versionLabel(version)} does not include ${fullName(game)}.`, act: "Versions", to: "versions" as const };
    return null;
  });
</script>

<section class="games">
  <h1 class="sr-only" bind:this={head}>Games</h1>
  {#if hint}
    <div class="note" role="group" aria-label="In-game speech">
      <span>{HINT}</span>
      <button class="quiet outlined" onclick={() => onGoto("settings")}>Settings</button>
      <button class="quiet" aria-label="Dismiss, do not show this again" onclick={putAway}>Dismiss</button>
    </div>
  {/if}

  <div class="stage" class:dropping>
    {#if !own.length}
      <div class="scene dragon">
        <div class="night" style:background-image="url({dragon})"></div>
        <div class="day" style:background-image="url({dragonDay})"></div>
      </div>
    {:else if scenes[game]}
      {#key game}<div class="scene" style:background-image="url({scenes[game]})" style:background-position={SCENE_AT[game]}></div>{/key}
    {:else}
      <div class="scene dragon">
        {#if covers[game]}<img src={covers[game]} alt="" />{:else}
          <div class="night" style:background-image="url({dragon})"></div>
          <div class="day" style:background-image="url({dragonDay})"></div>
        {/if}
      </div>
    {/if}

    <div class="edge">
      <div class="shape" aria-hidden="true"><span></span></div>
      <div class="side">
        {#if !own.length}
          <div class="first">
            <h2>Add a game</h2>
            <p class="muted">Choose your .nds file of Pokémon Black, White, Black 2 or White 2.</p>
            <div class="row">
              <button class="primary big" disabled={addingRom} onclick={onAddFiles}><Icon name="plus" size={18} />{addingRom ? "Checking" : "Add ROM"}</button>
              {#if !MOBILE}<button class="big" disabled={addingRom} onclick={onAddFolder}><Icon name="folder" size={18} />Add folder</button>{/if}
            </div>
            {#if updating}<p class="muted small">{stage || "Installing eidos"}</p>{/if}
          </div>
        {:else}
          <div class="logo" class:two={game === "black2" || game === "white2"}>
            {#if logos[game]}<img src={logos[game]} alt={fullName(game)} onload={dots} />{:else}<h2>{fullName(game)}</h2>{/if}
          </div>

          <div class="last" title={last ? saveWords(last) : undefined}>
            <div class="where">
              <strong>{last ? last.place || "Unknown location" : saveList === null ? " " : "No saves yet"}</strong>
              <small>{last ? `${ago(last.saved)} · ${playTime(last.seconds)}` : saveList === null ? " " : "Play starts a new game"}</small>
            </div>
            <!-- both rows keep their place without a save: nothing under them moves -->
            <div class="team">{#if last}<Party save={last} />{/if}</div>
            <div class="won">{#if saveList !== null}<Badges save={last} {game} />{/if}</div>
          </div>

          <div class="profiles">
            <!-- the other games' profiles keep the room they need, unseen: Play stays where it is when the game changes -->
            <div class="room">
              {#each own as g (g)}
                <div class="chips" class:away={g !== game} inert={g !== game} aria-hidden={g !== game} role="group" aria-label="Profiles">
                  {#each ov.profiles.filter((p) => gameOf(p) === g) as p (p.name)}
                    <button class="chip" class:on={p.name === selected} aria-pressed={p.name === selected} title={p.name} onclick={() => onSelect(p.name)}>
                      <span>{p.name}</span>
                      <small>{modWords(modsOn[p.name])}{ov.running.includes(p.name) ? " · Running" : ""}</small>
                    </button>
                  {/each}
                </div>
              {/each}
            </div>
            <button class="chip plus" aria-label="New {shortName(game)} profile" title="New profile" onclick={() => ((newName = ""), (newError = ""), dialog?.showModal())}><Icon name="plus" size={18} /></button>
          </div>

          <div class="row">
            <button class="primary play" disabled={stop !== null || running || starting || !version || updating} onclick={start}>
              <Icon name="play" size={18} />{running ? "Running" : starting ? "Starting" : updating && !version ? "Installing" : "Play"}
            </button>
            {#if canOne && !MOBILE}
              <div class="style" class:classic={layout === "classic"} role="radiogroup" aria-label="Style">
                {#each [["one", "Remaster", "remaster"], ["classic", "Classic", "classic"]] as [to, label, icon] (to)}
                  <button
                    type="button"
                    role="radio"
                    aria-checked={layout === to}
                    disabled={running}
                    onclick={() => layout !== to && setLayout(to as Layout)}><Icon name={icon} size={22} /><small>{label}</small></button>
                {/each}
              </div>
            {/if}
          </div>

          <div class="three">
            <button aria-haspopup="dialog" onclick={() => onOpen("saves")}>Saves <small>{shown.length}</small></button>
            <button aria-haspopup="dialog" onclick={() => onOpen("mods")}>Mods <small>{modsOn[selected] ?? 0} on</small></button>
            <button aria-haspopup="dialog" onclick={() => onOpen("options")}>Options</button>
          </div>

          {#if stop}
            <div class="notice bad" role="status">
              <span>{stop.text}</span>
              <button onclick={() => onGoto(stop.to)}>{stop.act}</button>
            </div>
          {:else if update}
            <div class="notice" role="group" aria-label="New eidos version">
              <span>{updating ? stage || "Installing" : `eidos ${update.id ?? update.tag} is available`}</span>
              <button disabled={updating || running} onclick={() => installUpdate(update)}>{updating ? "Installing" : "Update"}</button>
            </div>
          {/if}
          {#if error}<p class="bad small" role="alert">{error}</p>{/if}

          <button class="whatsnew" aria-haspopup="dialog" onclick={onNews}>
            <span>What's new{latest ? ` in ${latest.id ?? latest.tag}` : ""}</span>
            {#if released}<small>{released}</small>{/if}
            <Icon name="next" size={16} />
          </button>
        {/if}
      </div>
    </div>
    {#if dropping}<div class="drop">Drop to add</div>{/if}
  </div>

  {#if own.length > 1}
    <div class="strip" role="group" aria-label="Games">
      {#each own as g (g)}
        <button class="card" class:on={g === game} aria-pressed={g === game} onclick={() => onPick(g)}>
          {#if scenes[g]}<span class="pic" style:background-image="url({scenes[g]})" style:background-position={CARD_AT[g]}></span>
          {:else if covers[g]}<span class="pic flat"><img src={covers[g]} alt="" /></span>{/if}
          <span class="words">
            <strong>{shortName(g)}</strong>
            <small>{romState(roms, g) !== "ok" ? "ROM missing" : (places[g] ?? " ")}</small>
          </span>
        </button>
      {/each}
      {#if own.length < GAMES.length}
        <button class="card add" disabled={addingRom} onclick={onAddFiles}><Icon name="plus" size={16} />{addingRom ? "Checking" : "Add ROM"}</button>
      {/if}
    </div>
  {/if}
</section>

<dialog bind:this={dialog} class="modal" aria-labelledby="new-title" onclose={() => (newError = "")}>
  <h2 id="new-title">New {shortName(game)} profile</h2>
  <label class="field">
    <span>Name</span>
    <input maxlength="40" bind:value={newName} onkeydown={(e) => e.key === "Enter" && create()} />
  </label>
  {#if newError}<p class="bad small" role="alert">{newError}</p>{/if}
  <div class="buttons">
    <button class="quiet" onclick={() => dialog?.close()}>Cancel</button>
    <button class="primary" disabled={!newName.trim()} onclick={create}>Create</button>
  </div>
</dialog>

<style>
  .games {
    display: flex;
    flex-direction: column;
    gap: 0.75rem;
    min-height: 0;
  }
  .note {
    flex: none;
    display: flex;
    align-items: center;
    gap: 0.75rem;
    color: var(--muted);
  }
  .note span {
    flex: 1;
  }
  .note button,
  .notice button {
    flex: none;
  }

  /* The stage: the game's title scene, the controls on a panel with a
     slanted edge over its left side. */
  .stage {
    --slant: 2.6rem;
    position: relative;
    flex: 1 1 auto;
    min-height: 0;
    border-radius: var(--radius);
    overflow: hidden;
    background: var(--panel-2);
  }
  /* outline and rim over everything in it */
  .stage::after {
    content: "";
    position: absolute;
    inset: 0;
    border: 2px solid var(--outline);
    border-radius: var(--radius);
    box-shadow: inset 0 0 0 2px var(--rim);
    pointer-events: none;
    z-index: 3;
  }
  .stage.dropping::after {
    border-color: var(--accent);
    box-shadow: inset 0 0 0 2px var(--accent);
  }
  .drop {
    position: absolute;
    inset: 0;
    z-index: 2;
    display: grid;
    place-items: center;
    background: rgba(0, 0, 0, 0.55);
    color: #fff;
    font-size: 1.4rem;
    font-weight: 700;
  }
  .scene {
    position: absolute;
    inset: 0 0 0 calc(var(--side) - var(--slant));
    background-size: cover;
    background-repeat: no-repeat;
    animation: scene-in 0.25s ease-out;
  }
  @keyframes scene-in {
    from {
      opacity: 0;
    }
  }
  .scene.dragon {
    background: repeating-linear-gradient(135deg, var(--stripe) 0 2px, transparent 2px 8px), var(--stage, var(--panel-2));
  }
  .scene.dragon > * {
    position: absolute;
    inset: 8% 6% 8% 12%;
    background: center / contain no-repeat;
    image-rendering: pixelated;
  }
  .scene.dragon > img {
    width: 82%;
    height: 84%;
    object-fit: contain;
  }
  .day,
  :global(:root[data-theme="light"]) .night {
    display: none;
  }
  :global(:root[data-theme="light"]) .day {
    display: block;
  }
  .stage {
    --side: clamp(22rem, 40%, 30rem);
  }
  .edge {
    position: absolute;
    inset: 0 auto 0 0;
    width: var(--side);
  }
  /* The slanted panel, its edge and its shadow: a picture of its own under
     the controls.  With the filter and the clip round the controls
     themselves, WebKit (the Mac) left the panel of the game before on
     screen until the window changed its size. */
  .shape {
    position: absolute;
    inset: 0;
    filter: drop-shadow(2px 0 0 var(--rim)) drop-shadow(2px 0 0 var(--outline)) drop-shadow(10px 0 14px rgba(0, 0, 0, 0.4));
    clip-path: inset(0 -40px 0 0);
  }
  .shape > span {
    position: absolute;
    inset: 0;
    background: linear-gradient(135deg, var(--panel), var(--panel-2));
    clip-path: polygon(0 0, 100% 0, calc(100% - var(--slant)) 100%, 0 100%);
  }
  .side {
    position: relative;
    height: 100%;
    padding: 1.4rem calc(var(--slant) + 1.1rem) 1.1rem 1.5rem;
    display: flex;
    flex-direction: column;
    gap: 0.75rem;
    overflow-y: auto;
    overflow-x: hidden;
    scrollbar-width: none;
  }
  .side > * {
    flex: none;
  }
  /* a low window: closer together, so that What's new stays in view */
  @media (min-width: 721px) and (max-height: 640px) {
    .side {
      gap: 0.5rem;
      padding-top: 0.8rem;
      padding-bottom: 0.7rem;
    }
    .side > .logo {
      height: 3.5rem;
    }
  }
  .side::-webkit-scrollbar {
    display: none;
  }
  .row {
    display: flex;
    gap: 0.6rem;
    flex-wrap: wrap;
  }
  .first {
    margin: auto 0;
    display: flex;
    flex-direction: column;
    gap: 0.75rem;
  }
  .first p {
    text-wrap: balance;
  }
  .first h2 {
    font-size: 1.6rem;
  }
  .big {
    height: 3.25rem;
    padding: 0 1.4rem;
    font-size: 1.05rem;
  }

  /* the logo gives up height first in a low window */
  .logo {
    /* a low window keeps its height for Play and the notes */
    --high: calc(45vh / var(--scale, 1) - 14rem);
    height: clamp(4rem, calc(var(--high) + 0.75rem), 11rem);
    display: flex;
    align-items: center;
  }
  /* a wider logo, drawn smaller in the same place */
  .logo.two img {
    height: min(100%, 8.5rem);
  }
  .logo img {
    max-width: 100%;
    max-height: 100%;
    height: 100%;
    object-fit: contain;
    object-position: left center;
  }
  /* a logo without a clean outline has the cartridge's own dots */
  .logo img:global(.dots) {
    image-rendering: pixelated;
  }
  .logo h2 {
    font-size: 1.6rem;
  }

  .last {
    display: grid;
    grid-template: "where team" auto "won won" auto / minmax(0, 1fr) auto;
    align-items: center;
    gap: 0.5rem 0.75rem;
  }
  .team {
    grid-area: team;
    min-width: 0;
    min-height: 2.5rem;
    display: flex;
    align-items: center;
  }
  .won {
    grid-area: won;
    min-height: 1.9rem;
  }
  .where {
    grid-area: where;
    min-width: 0;
    display: flex;
    flex-direction: column;
  }
  .where strong {
    font-size: 1.15rem;
    line-height: 1.3;
  }
  .where strong,
  .where small {
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: pre;
  }
  .where small {
    color: var(--muted);
    font-size: 0.85rem;
  }

  .profiles {
    display: flex;
    align-items: flex-start;
    gap: 0.4rem;
  }
  .room {
    flex: 1 1 auto;
    min-width: 0;
    display: grid;
    align-items: start;
  }
  .chips.away {
    visibility: hidden;
  }
  /* two rows and the top of a third, which says that there are more */
  .chips {
    position: relative;
    grid-area: 1 / 1;
    min-width: 0;
    display: flex;
    flex-wrap: wrap;
    gap: 0.4rem;
    max-height: 7.2rem;
    overflow-y: auto;
  }
  .chip {
    flex: 1 1 auto;
    max-width: 100%;
    min-width: 6rem;
    flex-direction: column;
    align-items: flex-start;
    gap: 0;
    padding: 0.3rem 0.75rem;
    line-height: 1.25;
    height: 2.95rem;
    justify-content: center;
  }
  .chip span {
    max-width: 100%;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .chip small {
    min-height: 1.25em;
    color: var(--muted);
    font-weight: 500;
    font-size: 0.75rem;
  }
  .chip.on {
    color: var(--accent-ink);
    background: linear-gradient(90deg, var(--accent), var(--accent-dark));
    box-shadow: none;
  }
  .chip.on small {
    color: color-mix(in srgb, var(--accent-ink) 82%, transparent);
  }
  .chip.plus {
    flex: none;
    min-width: 0;
    align-items: center;
    justify-content: center;
    align-self: flex-start;
    height: 2.95rem;
    padding: 0 0.8rem;
  }

  .play {
    flex: 1 1 8rem;
    height: 3.5rem;
    justify-content: center;
    font-size: 1.25rem;
    gap: 0.6rem;
  }
  /* Remaster or Classic: a switch, its knob under the one in force */
  .style {
    position: relative;
    flex: 0 0 9rem;
    height: 3.5rem;
    display: grid;
    grid-template-columns: 1fr 1fr;
    padding: 2px;
    background: var(--bg);
    border: 2px solid var(--outline);
    border-radius: var(--radius-s);
  }
  .style::before {
    content: "";
    position: absolute;
    inset: 2px 50% 2px 2px;
    border-radius: 4px;
    background: linear-gradient(var(--accent), var(--accent-dark));
    transition: transform 0.16s ease-out;
  }
  .style.classic::before {
    transform: translateX(100%);
  }
  .style button {
    position: relative;
    min-width: 0;
    flex-direction: column;
    justify-content: center;
    gap: 0.1rem;
    padding: 0;
    border: 0;
    background: none;
    box-shadow: none;
    color: var(--muted);
  }
  .style button:hover:not(:disabled) {
    color: var(--ink);
  }
  .style button[aria-checked="true"],
  .style button[aria-checked="true"]:hover {
    color: var(--accent-ink);
  }
  .style small {
    font-size: 0.7rem;
    font-weight: 600;
    line-height: 1.2;
  }
  @media (prefers-reduced-motion: reduce) {
    .style::before {
      transition: none;
    }
  }
  .notice {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 0.75rem;
    padding: 0.5rem 0.6rem 0.5rem 0.85rem;
    border: 2px solid var(--accent);
    border-radius: var(--radius-s);
    font-weight: 600;
  }
  .notice.bad {
    border-color: var(--bad);
  }
  .bad:not(.notice) {
    color: var(--bad);
  }
  .three {
    display: grid;
    grid-template-columns: repeat(3, minmax(0, 1fr));
    gap: 0.6rem;
  }
  .three button {
    padding: 0.45rem 0.5rem 0.45rem 0.7rem;
    white-space: nowrap;
  }
  .three small {
    color: var(--muted);
    font-weight: 500;
  }
  .whatsnew {
    padding: 0.45rem 0.7rem;
  }
  .whatsnew small {
    margin-left: auto;
    color: var(--muted);
    font-weight: 500;
  }
  .whatsnew > :global(svg) {
    color: var(--muted);
  }
  .whatsnew:not(:has(small)) > :global(svg) {
    margin-left: auto;
  }

  /* the player's games, from two on */
  .strip {
    flex: none;
    display: grid;
    grid-auto-flow: column;
    grid-auto-columns: minmax(0, 1fr);
    gap: 0.75rem;
    height: clamp(4.5rem, 13vh, 7rem);
    padding: 2px;
  }
  .card {
    position: relative;
    overflow: hidden;
    padding: 0;
    text-align: left;
    background: linear-gradient(135deg, var(--panel), var(--panel-2));
    border-radius: var(--radius);
    box-shadow: none;
  }
  .card::after {
    content: "";
    position: absolute;
    inset: 0;
    border-radius: calc(var(--radius) - 2px);
    box-shadow: inset 0 0 0 2px var(--rim);
    pointer-events: none;
  }
  .card.on {
    border-color: var(--accent);
    box-shadow: 0 0 0 2px var(--accent);
  }
  .card.on::after {
    box-shadow: none;
  }
  .card .words {
    position: relative;
    display: flex;
    flex-direction: column;
    padding-left: 1rem;
    max-width: 48%;
    line-height: 1.35;
  }
  .card strong {
    font-size: 1rem;
  }
  .card small {
    color: var(--muted);
    font-weight: 500;
    font-size: 0.8rem;
  }
  .card strong,
  .card small {
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: pre;
  }
  .pic {
    position: absolute;
    inset: 0 0 0 42%;
    background-size: cover;
    clip-path: polygon(2rem 0, 100% 0, 100% 100%, 0 100%);
  }
  .pic.flat {
    display: grid;
    place-items: center;
    background: var(--panel-3);
  }
  .pic img {
    height: 100%;
    max-width: 100%;
    object-fit: contain;
    image-rendering: pixelated;
  }
  .card.add {
    justify-content: center;
    background: none;
    border: 2px dashed var(--rim);
    color: var(--muted);
  }
  .card.add::after {
    display: none;
  }

  /* A narrow window: the scene on top, the controls under it, the page
     scrolling. */
  /* a narrow panel: the place has its line for itself, the team stands
     beside the badges */
  @media (min-width: 721px) and (max-width: 1100px) {
    .last {
      grid-template: "where where" auto "won team" auto / auto minmax(0, 1fr);
    }
    .team :global(.party) {
      justify-content: flex-end;
    }
  }
  /* the phone's arrangement in a low window: Play before the picture */
  @media (max-width: 720px) and (max-height: 620px) {
    .stage > .scene {
      display: none;
    }
    .edge > .side {
      border-top: 0;
    }
  }
  @media (max-width: 720px) {
    .games {
      overflow-y: auto;
    }
    .stage {
      flex: none;
      overflow: visible;
      overflow: clip;
    }
    .scene {
      position: relative;
      inset: 0;
      height: 11rem;
    }
    .edge {
      position: static;
      width: auto;
    }
    .shape {
      display: none;
    }
    .side {
      height: auto;
      background: linear-gradient(135deg, var(--panel), var(--panel-2));
      padding: 1rem;
      border-top: 2px solid var(--outline);
    }
    .logo {
      height: 6rem;
    }
    .strip {
      grid-auto-flow: row;
      grid-template-columns: 1fr 1fr;
      height: auto;
    }
    .card {
      height: 4.5rem;
    }
  }
</style>
