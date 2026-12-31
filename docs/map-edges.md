# The map past its edge on a wide screen

The game loads a window of 2 x 2 map blocks round the player, enough for the DS screen. The one-screen layout
shows more of the world to the sides, so a wide window saw the sky where the next block was not loaded, and
where the map grid holds no block at all (issue #70). `sdk/map_edges.c` does four things about it. With two
screens nothing changes.

| Part | What it does |
| --- | --- |
| A wider window | The overworld's window is 3 x 2 blocks, so the neighbouring map is loaded. The field's memory grows by the room of two blocks, taken at boot. |
| Fills | An empty cell of the grid takes one of the game's own filler blocks (forest, sea), where that goes on with what the edge shows (`k_fills`). |
| Built cells | Where no block of the game fits, a block is built from a recipe: copies of tile rectangles of the blocks beside it (`k_built`, `sdk/map_blocks.c`). |
| Patched blocks | Where one of the game's own blocks ends its land just past the DS screen (Skyarrow Bridge's south stairs, issue #80), or its sky (Castelia City's harbour road), the block is loaded with triangles of its model taken out and put in (a patch recipe). Its walkable tiles stay the game's. |
| Outside cells | A small map that is a grid of its own (Anville Town) gets two more slots and built blocks for the cells west and east of its grid (`k_outside`). On a bigger grid with an edge of its own (Desert Resort) the window's slots past the edge, which the game leaves empty, load the built blocks. |
| A camera stop | At the Driftveil Drawbridge the map really ends: the camera stops at the edge instead (`k_stops`). |
| Clouds | At the Pokémon League the map ends in the air: the sky past it gets the battles' cloud layer (`sdk/field_clouds.c`). |

Nobody can walk onto a filled or built cell: every tile of a built block is blocked, the fills touch no walkable
tile, and the grid's size stays the game's. A battle on the real map reads the same grid, so it shows the same
cells.

## Recipes

A recipe is a list of parts, each a rectangle of tiles of a source block copied to a place in the new block
(`sdk/map_blocks.c` lists the parts). The recipes are written by hand in `tools/map_edge_recipes.py` and
`tools/map_edge_recipes_anville.py`, which say why each part was chosen, and are built into the game through
`sdk/map_edges_recipes.inc` and `sdk/map_edges_anville.inc` (`--c`). `tools/map_edge_recipes_desert.py` does the same
for Desert Resort's west and east edges (`sdk/map_edges_desert.inc`).

A patch recipe (`p SRC;x ...;t ...;B ...`) keeps one block of the game and changes its model: `x` takes a
triangle out, `t` puts one in, `B` sets the model's box (the game draws a block only when its box is in view).
Places are the model's own. Shapes without a change keep their bytes. `tools/map_edge_recipes_skyarrow.py`
makes Skyarrow Bridge's two rows from the coast's rule (`sdk/map_edges_skyarrow.inc`): the coast north of the
south stairs turns north-east 512 units further west, with its grass, bank, foam and tree columns, and the forest
hill behind comes down to the new coast. `tools/map_edge_recipes_castelia.py` carries the clouds and the haze of
Castelia City's harbour road on past both ends (`sdk/map_edges_castelia.inc`). Where two shapes share a texture,
`TEX#1` names the second.

A patch may also take tiles of other blocks and of its own (`f TEX` names the textures, `g SRC x0 z0 x1 z1 dx dz dy`
copies the rectangle) and place building models (`o MODEL X Y Z`, for a painted sky and its clouds). It is only used where
the cell holds the block it was made from: the game puts other blocks into some cells for the season, the version or what
has happened, and those need a patch of their own.

Black 2's patches come from `tools/map_edge_recipes_bw2.py`, one function for each place in the story's order. Most of
them carry the outermost rows of trees or ground on, repeated in the step they stand in. An empty cell beside a gate is
built whole (`Place.build`), as Black's are. The window of three blocks needs the bigger heap 1, which
`games/bw2/heap_room.c` makes at boot.

Behind a gate lies a place whose blocks have textures of their own, which the route does not load: they would be white.
There the block gets the route's textures in place of its own (`n TEX NEW`) and loses what the route has nothing like
(`d TEX`), in a patch that is only used from that route (`Place.stand_in`, `behind_gate`).

Rules the recipes keep, each learned from a fault seen in the game:

- A recipe goes on with what the map shows at its edge, from the block beside it. Nothing is turned or stretched.
- A coast or cliff piece (rock bands, lip, foam) is pasted as it looks (`G`), moved a whole even number of tiles.
- Sea is filled only where no coast piece lies. Coast pieces bring their own water.
- A foam strip is two rows deep: the lip's row and the row south of it.
- A texture is carried on only the way it repeats (the builder reads that from the block's materials).

## Tests

`EIDOS_MAP_EDGES_TRACE=1` logs the window, the cells, the cells in view that have no block, and the camera stop. `EIDOS_MAP_EDGES_BUILD` tries a recipe
in a cell without a rebuild. See [test-switches.md](test-switches.md).
