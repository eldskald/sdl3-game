#include "engine/energies.h"
#include "data-structs/hashmap.h"
#include "defs.h"
#include "paths.h"
#include "services/csv.h"
#include "utils/parsing.h"
#include <SDL3/SDL.h>

static const char energies_csv[] = {
#embed ENERGIES_CSV_PATH suffix(, '\0')
};

static energy_interaction (*interactions)[ENERGIES_TOTAL][ENERGIES_TOTAL] =
    NULL;



static void load_interactions_data_from_csv(void) {
    dynarr csv = CSV_parse(energies_csv);
    interactions = read_csv_associative(&csv,
                                        associative_energy,
                                        associative_energy,
                                        parsing_energy_interaction);
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                "Energy data loaded successfully.");
}



void ENERGIES_start(void) {
    load_interactions_data_from_csv();
}

void ENERGIES_stop(void) {
    SDL_free(interactions);
}

hashmap ENERGIES_get_string_energy_types_map(void) {
    hashmap map;
    init_hashmap(&map, sizeof(energy_type));
    ENERGIES_CSV_STRING_MAP;
    return map;
}

hashmap ENERGIES_get_string_energy_interactions_map(void) {
    hashmap map;
    init_hashmap(&map, sizeof(energy_type));
    set_on_hashmap(
        &(energy_interaction){energy_interaction_ignore}, "ignore", &map);
    set_on_hashmap(
        &(energy_interaction){energy_interaction_erase}, "erase", &map);
    set_on_hashmap(
        &(energy_interaction){energy_interaction_convert}, "convert", &map);
    return map;
}
