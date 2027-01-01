# cmake/world_sources.cmake -- the battle map's builder (engine/world,
# docs/battle-map.md): part of the eidos library, so the game, the spot editor
# and the tests share one copy.  What draws the map belongs to the programs
# that do (CMakeLists.txt).
set(_world ${CMAKE_CURRENT_SOURCE_DIR}/engine/world)

# a model file read, made anew by its builder, and kept in the store
set(EIDOS_REMADE_MODEL_SOURCES
    ${_world}/bmap_remade.c         # which model, which builder
    ${_world}/map/map.h
    ${_world}/map/files.c
    ${_world}/map/model.c
    ${_world}/map/make.c
    ${_world}/map/store.c
    ${_world}/map/texture.c
    ${_world}/remade/backwall.c
    ${_world}/remade/bench.c
    ${_world}/remade/boardwalk.c
    ${_world}/remade/bottles.c
    ${_world}/remade/box/box.c
    ${_world}/remade/box/box.h
    ${_world}/remade/box/chair.c
    ${_world}/remade/box/close.c
    ${_world}/remade/box/flat.c
    ${_world}/remade/building/back.c
    ${_world}/remade/building/building.c
    ${_world}/remade/building/building.h
    ${_world}/remade/building/faces.c
    ${_world}/remade/building/picture.c
    ${_world}/remade/building/roof.c
    ${_world}/remade/building/wall.c
    ${_world}/remade/bush.c
    ${_world}/remade/candle.c
    ${_world}/remade/chandelier.c
    ${_world}/remade/common.c
    ${_world}/remade/counter.c
    ${_world}/remade/cup.c
    ${_world}/remade/cushion.c
    ${_world}/remade/disc.c
    ${_world}/remade/driftwood.c
    ${_world}/remade/floor.c
    ${_world}/remade/gate.c
    ${_world}/remade/hall.c
    ${_world}/remade/hedge.c
    ${_world}/remade/mesh/fold.c
    ${_world}/remade/mesh/lower.c
    ${_world}/remade/mesh/mesh.c
    ${_world}/remade/mesh/mesh.h
    ${_world}/remade/mesh/settle.c
    ${_world}/remade/plant.c
    ${_world}/remade/plate.c
    ${_world}/remade/remade.h
    ${_world}/remade/rock/body.c
    ${_world}/remade/rock/drawn.c
    ${_world}/remade/rock/layers.c
    ${_world}/remade/rock/picture.c
    ${_world}/remade/rock/rock.c
    ${_world}/remade/rock/rock.h
    ${_world}/remade/skirt.c
    ${_world}/remade/sprite.c
    ${_world}/remade/stake.c
    ${_world}/remade/tower/bands.c
    ${_world}/remade/tower/cliff.c
    ${_world}/remade/tower/closes.c
    ${_world}/remade/tower/copies.c
    ${_world}/remade/tower/faces.c
    ${_world}/remade/tower/foot.c
    ${_world}/remade/tower/geometry.c
    ${_world}/remade/tower/props.c
    ${_world}/remade/tower/room.c
    ${_world}/remade/tower/thick.c
    ${_world}/remade/tower/tower.c
    ${_world}/remade/tower/tower.h
    ${_world}/remade/tower/walls.c
    ${_world}/remade/turned.c
)

set(EIDOS_WORLD_SOURCES
    ${_world}/bmap_gimmick.c        # the gym puzzles' models
    ${_world}/bmap_grass.c          # the hand-made tall grass
    ${_world}/bmap_leaf.c
    ${_world}/map/anim.c
    ${_world}/map/area.c
    ${_world}/map/chunk.c
    ${_world}/map/clouds.c
    ${_world}/map/finish.c
    ${_world}/map/closeup.c
    ${_world}/map/ground.c
    ${_world}/map/light.c
    ${_world}/map/live.c
    ${_world}/map/mesh.c
    ${_world}/map/npc_model.c
    ${_world}/map/repair/arena.c
    ${_world}/map/repair/cliff_foot.c
    ${_world}/map/repair/coast.c
    ${_world}/map/repair/sea_bed.c
    ${_world}/map/repair/ledge.c
    ${_world}/map/repair/rock_water.c
    ${_world}/map/repair/shore_lip.c
    ${_world}/map/repair/stadium.c
    ${_world}/map/repair/sunk_ground.c
    ${_world}/map/repair/water_pictures.c
    ${_world}/map/pattern.c
    ${_world}/map/research.c
    ${_world}/map/scene.c
    ${_world}/map/walk.c
    ${_world}/map/wfbc.c
    ${_world}/sunk/depth.c
    ${_world}/sunk/effects.c
    ${_world}/sunk/sunk.c
    ${_world}/sunk/terrain.c
    ${EIDOS_REMADE_MODEL_SOURCES})

# the built map stood under a battle (bmap_place.h)
set(EIDOS_PLACE_SOURCES
    ${_world}/place/camera.c
    ${_world}/place/cards.c
    ${_world}/place/decals.c
    ${_world}/place/decals.h
    ${_world}/place/drift.c
    ${_world}/place/forest.c
    ${_world}/place/grass.c
    ${_world}/place/level.c
    ${_world}/place/place.c
    ${_world}/place/research.c
    ${_world}/place/rest.c
    ${_world}/place/rock_foam.c
    ${_world}/place/search.c
    ${_world}/place/sight.c
    ${_world}/place/shallows.c
    ${_world}/place/trees.c
    ${_world}/still.c               # a built map in a still picture
    ${_world}/shot.c                # a built map as a frame for the renderer
    ${_world}/card.c                # a place's field and battle for the style chooser's cards
)
