<script lang="ts">
  // Short answers to the questions players ask most, then the help pages of
  // the mods in the chosen profile.
  import { modHelp, modsList, gameOf, message, type ModInfo, type Overview } from "../lib/backend";
  import type { Game } from "../lib/games";
  import { notesHtml } from "../lib/notes";
  import { MOBILE } from "../lib/platform";
  import Icon from "../lib/Icon.svelte";

  let { ov, own, selected, onBack }: { ov: Overview; own: Game[]; selected: string; onBack: () => void } = $props();

  type Page = { id: string; title: string; body: string };
  // Markdown as lib/notes.ts draws it: paragraphs, lists, bold and code.
  const PAGES: Page[] = [
    {
      id: "roms",
      title: "ROMs",
      body: `**Which games work?** Pokémon Black, White, Black 2 and White 2 as .nds files dumped from your own cartridge. Settings shows whether a file is a known good dump.

**Which languages?** English, French, German, Italian and Spanish for Black and White. English for Black 2 and White 2.

**Modified?** The file is not a known dump: a ROM hack, a translation or an unlisted revision. It starts, but parts of it may not work.

**Damaged?** The file is incomplete. Dump the cartridge again.

**Missing?** The file was moved or renamed. Press Locate beside it in Settings.`,
    },
    {
      id: "saves",
      title: "Saves",
      body: `**Continue a save from an emulator or a cartridge:** open Saves on the Games page and press Import save. The file is copied into a new slot. No other save changes.

**Take a save elsewhere:** press Export. The .sav file works in emulators and on flash cartridges.

**Which save loads?** The one marked Active. Press another save to load that one next time.

**Start over:** choose New Game on the title screen. It uses an empty slot.

**Edit a save:** turn on Save editor in Settings. Every edited save is backed up first, in the saves folder under backups.`,
    },
    {
      id: "profiles",
      title: "Profiles",
      body: `A profile has its own saves, mods, settings, language and eidos version. Use one per playthrough: for example, one without mods and one for a Nuzlocke.

**New profile:** press + beside the profiles on the Games page.

**Mods that conflict** belong in separate profiles. The number under each profile's name shows how many of its mods are on.`,
    },
    {
      id: "play",
      title: "Playing",
      body: `**Remaster or Classic?** Remaster shows the game on one wide screen. Classic shows the two DS screens.

**Keys:** arrow keys walk. X is A, Z is B, S is X, A is Y, Q is L, E is R, Enter is START, Backspace is SELECT. Tab speeds the game up. All of them can be changed in the game under Settings > Controls.

**Controller:** connect it before or while you play. The buttons can be changed in the same place.

**Fullscreen, resolution, frame rate, shadows and themes** are in the game's own Settings, on the title menu and in the X menu.`,
    },
    {
      id: "friends",
      title: "Playing with friends",
      body: `Open Multiplayer on the title menu. One player hosts a game and sends the others the code or the invite link. An invite link opens this launcher and asks which profile to join with.

All players need the same eidos version and the same mods that change the game.

The host's save keeps the shared world. Joining players keep their own Pokémon.`,
    },
    {
      id: "mods",
      title: "Mods",
      body: `**Install:** open the Mods page, choose the profile and press Install. For a .bw file you already have, press Mods on the Games page, then Add mod file.

**A mod is unavailable:** it is made for another game, or needs a newer eidos. The text beside it says which.

**The game does not start after adding a mod:** turn the mods off one at a time under Mods on the Games page.

**Code mods** run their own program code inside the game's sandbox. Install them only from people you trust.`,
    },
    {
      id: "trouble",
      title: "The game does not start",
      body: `- Check that the ROM is marked Verified in Settings.
- Install the newest eidos under Settings > Installed versions.
- Start a new profile without mods.
- Update the graphics driver.

Still broken? Report it on the eidos issue tracker or on Discord, with the log files from the profile's folder (Options > Open folder).`,
    },
  ];
  const pages = MOBILE ? PAGES.filter((p) => p.id !== "trouble") : PAGES;

  let chosen = $state("roms");
  let modPages = $state<Page[]>([]);
  $effect(() => {
    const name = selected;
    if (!own.length || !ov.profiles.some((p) => p.name === name && own.includes(gameOf(p)))) {
      modPages = [];
      return;
    }
    modsList(name)
      .then(async (list: ModInfo[]) => {
        const out: Page[] = [];
        for (const m of list.filter((x) => x.help)) {
          const body = await modHelp(name, m.folder).catch((e) => message(e));
          out.push({ id: `mod ${m.folder}`, title: m.name, body });
        }
        if (name === selected) modPages = out;
      })
      .catch(() => (modPages = []));
  });
  const page = $derived([...pages, ...modPages].find((p) => p.id === chosen) ?? pages[0]);
</script>

<section class="sheet">
  <header class="head">
    <button class="quiet back" aria-label="Back to Settings" title="Back" onclick={onBack}><Icon name="back" size={18} /></button>
    <h1>Help</h1>
  </header>
  <div class="cols">
    <nav class="panel" aria-label="Help topics">
      <div class="list">
        {#each pages as p (p.id)}
          <button class="topic" aria-current={page.id === p.id ? "true" : undefined} onclick={() => (chosen = p.id)}>{p.title}</button>
        {/each}
        {#if modPages.length}
          <h2 class="section-label">Mods in {selected}</h2>
          {#each modPages as p (p.id)}
            <button class="topic" aria-current={page.id === p.id ? "true" : undefined} onclick={() => (chosen = p.id)}>{p.title}</button>
          {/each}
        {/if}
      </div>
    </nav>
    <article class="panel" aria-live="polite">
      <div class="list text">
        <h2>{page.title}</h2>
        <!-- escaped text with simple markup (lib/notes.ts) -->
        {@html notesHtml(page.body)}
      </div>
    </article>
  </div>
</section>

<style>
  .cols {
    grid-template-columns: 15rem minmax(0, 1fr);
  }
  .list {
    gap: 0.25rem;
  }
  .topic {
    background: none;
    border-color: transparent;
    box-shadow: none;
    padding: 0.45rem 0.8rem;
    text-align: left;
  }
  .topic[aria-current] {
    color: var(--accent-ink);
    background: linear-gradient(90deg, var(--accent), var(--accent-dark));
    border-color: var(--outline);
  }
  .list .section-label {
    margin: 1rem 0 0.3rem;
  }
  .text {
    display: block;
    line-height: 1.6;
    font-size: 0.95rem;
  }
  .text h2 {
    font-size: 1.2rem;
    margin-bottom: 0.8rem;
  }
  .text :global(p),
  .text :global(ul) {
    max-width: 68ch;
    margin: 0 0 0.9rem;
  }
  .text :global(ul) {
    padding-left: 1.2rem;
  }
  @media (max-width: 860px) {
    .cols {
      grid-template-columns: minmax(0, 1fr);
    }
  }
</style>
