// The games eidos plays, one table for the whole launcher.  The native side
// has the same one (src-tauri/src/rom.rs, Game).

export type Game = "black" | "white" | "black2" | "white2";

/** In the order the pages show them. */
export const GAMES: Game[] = ["black", "white", "black2", "white2"];

export const isGame = (g: string): g is Game => (GAMES as string[]).includes(g);

const NAME: Record<Game, string> = { black: "Black", white: "White", black2: "Black 2", white2: "White 2" };

/** "Black 2" */
export const shortName = (g: Game) => NAME[g];
/** "Pokémon Black 2" */
export const fullName = (g: Game) => `Pokémon ${NAME[g]}`;

/** The launcher's look for a game: its title scene is dark or light. */
export const LOOK: Record<Game, "light" | "dark"> = { black: "light", white: "dark", black2: "dark", white2: "light" };

/** Where the title scene's figure stands, for a picture cut to a wide or a tall frame. */
export const SCENE_AT: Record<Game, string> = {
  black: "56% 20%",
  white: "48% 20%",
  black2: "49% 40%",
  white2: "46% 30%",
};
export const CARD_AT: Record<Game, string> = {
  black: "50% 20%",
  white: "47% 24%",
  black2: "56% 60%",
  white2: "33% 34%",
};

/** The games with online games to join. */
export const JOINABLE: Game[] = ["black", "white"];

/** The save editor knows these games' saves (src-tauri/src/save_edit.rs). */
export const EDITABLE: Game[] = ["black", "white"];
