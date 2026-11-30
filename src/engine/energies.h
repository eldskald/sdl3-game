#pragma once
#include "data-structs/hashmap.h"
#include "defs.h"
#include <SDL3/SDL.h>

#define ENERGY_TYPE_MAX_LEN 16

// Enum with all energies, parsed from the CSV.
//
// ```
// enum { ENERGIES_TYPES } energy_type;
// ```
typedef enum { ENERGIES_TYPES } energy_type;

// Interaction types on the energies CSV table. Energy A (row) `ignore` B
// (column) means nothing happens to A, while `erase` means A gets erased and
// `convert` means A becomes B. This means the table is not symmetric. The rate
// of both erasure and convertion are on defs.
//
// ```
// enum {
//     interaction_ignore,
//     interaction_erase,
//     interaction_convert,
// } interaction;
// ```
typedef enum {
    energy_interaction_ignore,
    energy_interaction_erase,
    energy_interaction_convert,
} energy_interaction;



// Loads the CSV data and allocates initial memory. Call when starting the game.
void ENERGIES_start(void);

// Frees all the memory allocated by `ENERGIES_start()`. Call when quitting.
void ENERGIES_stop(void);

// Get a `string-->energy_type` map, used to translate the energy names written
// on CSV files into their corresponding `energy_type`. Needed mostly for
// reactions.
hashmap ENERGIES_get_string_energy_types_map(void);

// Get a `string-->interaction` map, used to translate the energies CSV table.
hashmap ENERGIES_get_string_energy_interactions_map(void);
