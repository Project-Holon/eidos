// The Mods page's categories, made from the tags a mod's manifest carries
// (`tags = rom hack, difficulty`) or the index gives it.  A mod is in every
// category one of its tags names; the whole list shows it once, in the one
// its first tag names.
import type { CatalogMod } from "./backend";

type Category = { id: string; name: string; tags: string[] };

/** In the order the page shows them. */
const CATEGORIES: Category[] = [
  { id: "life", name: "Quality of life", tags: ["quality of life", "field moves", "experience"] },
  { id: "world", name: "Overworld", tags: ["overworld", "following", "maps", "story"] },
  { id: "battle", name: "Battles", tags: ["battle", "ai", "moves", "types", "gimmick"] },
  { id: "hard", name: "Difficulty", tags: ["difficulty"] },
  { id: "challenge", name: "Challenges", tags: ["challenge", "nuzlocke"] },
  { id: "randomizer", name: "Randomizers", tags: ["randomizer", "archipelago"] },
  { id: "romhack", name: "ROM hacks", tags: ["rom hack", "romhack"] },
  { id: "translation", name: "Translations", tags: ["translation"] },
  { id: "pokemon", name: "Pokémon", tags: ["pokemon", "pokémon", "species", "forms"] },
  { id: "look", name: "Graphics and sound", tags: ["graphics", "textures", "sprites", "theme", "music", "sound"] },
  { id: "online", name: "Online", tags: ["online", "achievements", "multiplayer", "multiworld"] },
];
const OTHER: Category = { id: "other", name: "Other", tags: [] };

/** A mod's categories, its first tag's first. */
export function categoriesOf(tags: string[]): Category[] {
  const mine = tags.flatMap((t) => CATEGORIES.find((c) => c.tags.includes(t.trim().toLowerCase())) ?? []);
  return mine.length ? [...new Set(mine)] : [OTHER];
}

export type Group = { id: string; name: string; mods: CatalogMod[] };

/** The mods by category, without the empty ones; each keeps the list's order.
 * `once`: a mod only in its first category. */
export const groups = (mods: CatalogMod[], once: boolean): Group[] =>
  [...CATEGORIES, OTHER]
    .map(({ id, name }) => ({ id, name, mods: mods.filter((m) => categoriesOf(m.tags).some((c, i) => c.id === id && (i === 0 || !once))) }))
    .filter((g) => g.mods.length > 0);
