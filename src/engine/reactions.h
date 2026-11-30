#pragma once
#include "data-structs/hashmap.h"
#include "defs.h"
#include "engine/fluids.h"
#include "engine/tilemap.h"

typedef enum { reaction_sfx_none, REACTIONS_SOUNDS } reaction_sounds;

typedef struct {
    reaction_sounds sound;
    double vol;
} reaction_sfx;

typedef struct {
    enum { product_none, product_fluid, product_tile } type;
    union {
        fluid_type fluid;
        tile_type tile;
    };
} reaction_product;

// Load data and allocates initial memory. Call it at the start of the game.
void REACTIONS_start(void);

// Frees memory allocated at `REACTIONS_start()`. Call it when quitting.
void REACTIONS_stop(void);



// Loops through the empty and platform tiles on the simulated area, checking
// their fluid cells for reactions. Call it on the fluids thread, so fluids are
// cleared right away, but it should work on other threads.
void REACTIONS_do_fluid_fluid_into_tile_reactions(void);



hashmap REACTIONS_get_string_reaction_sounds_map(void);

hashmap REACTIONS_get_string_reaction_products_map(void);
