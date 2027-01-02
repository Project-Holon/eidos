// Whether eidos loads a mod in a profile: it must be made for the profile's
// game and not need a newer eidos.
import { LATEST, LOCAL, gameOf, newerThan, type ModInfo, type Overview, type Profile } from "./backend";
import { isGame, shortName } from "./games";

/** The eidos version a profile runs; null for the local build or none,
 * which load every mod. */
export function engineOf(ov: Overview, p: Profile | undefined): string | null {
  const r = p?.version === LATEST ? ov.installed[0] : p?.version;
  return r && r !== LOCAL ? r : null;
}

/** "" when it fits, else what it needs. */
export function needs(games: string[], eidos: string, game: string, engine: string | null, lacks: string[] = []): string {
  if (eidos !== "" && engine !== null && newerThan(eidos, engine)) return `Requires eidos ${eidos} or later`;
  if (games.includes(game)) {
    const wanted = lacks.filter(isGame);
    return wanted.length === 0 ? "" : `Requires a ROM of ${wanted.map(shortName).join(" or ")}`;
  }
  const known = games.filter(isGame);
  if (known.length === 0) return "For another game";
  return `${known.map(shortName).join(" and ")} only`;
}

/** The mods a profile plays with. */
export const modsPlaying = (ov: Overview, p: Profile, mods: ModInfo[]) =>
  mods.filter((m) => m.enabled && needs(m.games, m.eidos, gameOf(p), engineOf(ov, p), m.lacks) === "");
