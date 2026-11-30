#include "utils/parsing.h"
#include "data-structs/dynarr.h"
#include "data-structs/hashmap.h"
#include "defs.h"
#include "engine/bgs.h"
#include "engine/energies.h"
#include "engine/entity.h"
#include "engine/fluids.h"
#include "engine/particles.h"
#include "engine/reactions.h"
#include "engine/tilemap.h"
#include "services/csv.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_stdinc.h>

static size_t get_size(parsing_type type) {
    switch (type) {
    case parsing_double:
        return sizeof(double);
    case parsing_float:
        return sizeof(float);
    case parsing_int:
        return sizeof(int);
    case parsing_uint8:
        return sizeof(Uint8);
    case parsing_sint8:
        return sizeof(Sint8);
    case parsing_uint32:
        return sizeof(Uint32);
    case parsing_bool:
        return sizeof(bool);
    case parsing_fluid:
        return sizeof(fluid_type);
    case parsing_energy:
        return sizeof(energy_type);
    case parsing_energy_interaction:
        return sizeof(energy_interaction);
    case parsing_tile:
        return sizeof(tile_type);
    case parsing_particle:
        return sizeof(particle_type);
    case parsing_particle_shader:
        return sizeof(particle_shader);
    case parsing_reaction_sounds:
        return sizeof(reaction_sounds);
    case parsing_reaction_product:
        return sizeof(reaction_product);
    case parsing_bgs_track:
        return sizeof(bgs_track);
    case parsing_jump_class:
        return sizeof(jump_class);
    case parsing_fall_class:
        return sizeof(fall_class);
    case parsing_run_class:
        return sizeof(run_class);
    case parsing_swim_class:
        return sizeof(swim_class);
    case parsing_fly_class:
        return sizeof(fly_class);
    case parsing_size_class:
        return sizeof(size_class);
    case parsing_color:
        return sizeof(SDL_FColor);
    }
    return 0;
}

// Most cells a value takes, those of `parsing_color`.
#define MAX_VALUE_CELLS 4

// How many cells a value of `type` takes.
static size_t get_cells(parsing_type type) {
    return type == parsing_color ? MAX_VALUE_CELLS : 1;
}

// What cells past the end of a row are read as.
static char empty_cell[] = "";

static void
read_name(hashmap map, const char* name, void* dst, bool deinit_map) {
    void* val = get_from_hashmap(name, &map);
    if (val)
        SDL_memcpy(dst, val, map.data_size);
    else
        SDL_memset(dst, 0, map.data_size);
    if (deinit_map) deinit_hashmap(&map);
}

// Reads the value of `type` starting at `cells` into `dst`.
static void read_value(char** cells, parsing_type type, void* dst) {
    switch (type) {
    case parsing_double:
        *(double*)dst = SDL_strtod(cells[0], NULL);
        break;
    case parsing_float:
        *(float*)dst = SDL_strtod(cells[0], NULL);
        break;
    case parsing_int:
        *(int*)dst = SDL_strtol(cells[0], NULL, 10);
        break;
    case parsing_uint8:
        *(Uint8*)dst = SDL_strtol(cells[0], NULL, 10);
        break;
    case parsing_sint8:
        *(Sint8*)dst = SDL_strtol(cells[0], NULL, 10);
        break;
    case parsing_uint32:
        *(Uint32*)dst = SDL_strtoul(cells[0], NULL, 10);
        break;
    case parsing_bool:
        *(bool*)dst = SDL_strtol(cells[0], NULL, 10);
        break;
    case parsing_fluid:
        read_name(FLUIDS_get_string_fluid_types_map(), cells[0], dst, true);
        break;
    case parsing_energy:
        read_name(ENERGIES_get_string_energy_types_map(), cells[0], dst, true);
        break;
    case parsing_energy_interaction:
        read_name(
            ENERGIES_get_string_energy_interactions_map(), cells[0], dst, true);
        break;
    case parsing_tile:
        read_name(TILEMAP_get_string_tile_types_map(), cells[0], dst, true);
        break;
    case parsing_particle:
        read_name(
            PARTICLES_get_string_particle_types_map(), cells[0], dst, true);
        break;
    case parsing_particle_shader:
        read_name(
            PARTICLES_get_string_particle_shaders_map(), cells[0], dst, true);
        break;
    case parsing_reaction_sounds:
        read_name(
            REACTIONS_get_string_reaction_sounds_map(), cells[0], dst, true);
        break;
    case parsing_reaction_product:
        read_name(
            REACTIONS_get_string_reaction_products_map(), cells[0], dst, true);
        break;
    case parsing_bgs_track:
        read_name(BGS_get_string_tracks_map(), cells[0], dst, true);
        break;
    case parsing_jump_class:
        read_name(ENTITY_get_string_jump_classes_map(), cells[0], dst, true);
        break;
    case parsing_fall_class:
        read_name(ENTITY_get_string_fall_classes_map(), cells[0], dst, true);
        break;
    case parsing_run_class:
        read_name(ENTITY_get_string_run_classes_map(), cells[0], dst, true);
        break;
    case parsing_swim_class:
        read_name(ENTITY_get_string_swim_classes_map(), cells[0], dst, true);
        break;
    case parsing_fly_class:
        read_name(ENTITY_get_string_fly_classes_map(), cells[0], dst, true);
        break;
    case parsing_size_class:
        read_name(ENTITY_get_string_size_classes_map(), cells[0], dst, true);
        break;
    case parsing_color:
        *(SDL_FColor*)dst = (SDL_FColor){SDL_strtod(cells[0], NULL) / 255.0f,
                                         SDL_strtod(cells[1], NULL) / 255.0f,
                                         SDL_strtod(cells[2], NULL) / 255.0f,
                                         SDL_strtod(cells[3], NULL) / 255.0f};
        break;
    }
}

static dynarr* get_row(const dynarr* csv, const char* key) {
    for (size_t i = 0; i < csv->len; i++) {
        dynarr* row = CSV_row(i, csv);
        if (SDL_strcmp(CSV_cell(0, row), key) == 0) return row;
    }
    return NULL;
}

// Index of the row naming the columns of a table CSV.
static size_t get_header(const dynarr* csv) {
    size_t header = 0;
    while (CSV_row(header, csv)->len < 2)
        header++;
    return header;
}



void read_csv_keys(const dynarr* csv, const parsing_field* fields, size_t n) {
    for (size_t f = 0; f < n; f++) {
        dynarr* row = get_row(csv, fields[f].key);
        if (!row) continue;
        size_t count = fields[f].count ? fields[f].count : 1;
        size_t stride =
            fields[f].stride ? fields[f].stride : get_size(fields[f].type);
        size_t cells = get_cells(fields[f].type);
        Uint8* dst = fields[f].dst;
        for (size_t i = 1 + fields[f].at * cells, k = 0;
             k < count && i + cells <= row->len;
             i += cells, k++, dst += stride)
            read_value(dynarr_at(i, row), fields[f].type, dst);
    }
}

size_t count_csv_values(const dynarr* csv, const char* key) {
    dynarr* row = get_row(csv, key);
    return row ? row->len - 1 : 0;
}

size_t count_csv_entries(const dynarr* csv) {
    size_t entries = 0;
    for (size_t i = get_header(csv) + 1; i < csv->len; i++)
        if (CSV_row(i, csv)->len >= 2) entries++;
    return entries;
}

size_t read_csv_table(const dynarr* csv,
                      const parsing_field* fields,
                      size_t n,
                      size_t entry_size) {
    size_t h = get_header(csv);
    dynarr* header = CSV_row(h, csv);
    hashmap columns = (hashmap){0};
    init_hashmap(&columns, sizeof(size_t));
    for (size_t c = 0; c < header->len; c++)
        set_on_hashmap(&c, CSV_cell(c, header), &columns);
    size_t* cols = SDL_malloc(n * sizeof(size_t));
    for (size_t f = 0; f < n; f++)
        cols[f] = *(size_t*)get_from_hashmap(fields[f].key, &columns);
    deinit_hashmap(&columns);

    size_t entry = 0;
    for (size_t i = h + 1; i < csv->len; i++) {
        dynarr* row = CSV_row(i, csv);
        if (row->len < 2) continue;
        for (size_t f = 0; f < n; f++) {
            // `CSV_parse()` drops a row's empty cells at its end, so cells
            // past it are empty ones.
            char* cells[MAX_VALUE_CELLS];
            for (size_t k = 0; k < get_cells(fields[f].type); k++)
                cells[k] = cols[f] + k < row->len ? CSV_cell(cols[f] + k, row)
                                                  : empty_cell;
            read_value(cells,
                       fields[f].type,
                       (Uint8*)fields[f].dst + entry * entry_size);
        }
        entry++;
    }
    SDL_free(cols);
    return entry;
}

void* read_csv_associative(const dynarr* csv,
                           associative_type type1,
                           associative_type type2,
                           parsing_type valtype) {

    // Reads the first column and parses each name, listing the values in
    // `type1` type on `type1s` dynarr. Make sure the data size of `type1s` is
    // `int` because that's the size of all possible association types as enums.
    dynarr type1s;
    init_dynarr(&type1s, sizeof(int));
    hashmap keys1 = (hashmap){0};
    size_t total1 = 0;
    switch (type1) {
    case associative_tile: {
        keys1 = TILEMAP_get_string_tile_types_map();
        total1 = TILEMAP_TILE_TYPES_TOTAL;
        break;
    }
    case associative_fluid: {
        keys1 = FLUIDS_get_string_fluid_types_map();
        total1 = FLUIDS_TOTAL;
        break;
    }
    case associative_energy: {
        keys1 = ENERGIES_get_string_energy_types_map();
        total1 = ENERGIES_TOTAL;
        break;
    }
    }
    for (int i = 1; i <= total1; i++) {
        int type = 0;
        dynarr* type1coli = CSV_row(i, csv);
        read_name(keys1, CSV_cell(0, type1coli), &type, false);
        push_to_dynarr(&type, &type1s);
    }

    // Reads the first row and parses each name, listing the values in `type2`
    // type on `type2s` dynarr. Data size is `int` because all association types
    // are enums.
    dynarr type2s;
    init_dynarr(&type2s, sizeof(int));
    hashmap keys2 = (hashmap){0};
    size_t total2 = 0;
    switch (type2) {
    case associative_tile: {
        keys2 = TILEMAP_get_string_tile_types_map();
        total2 = TILEMAP_TILE_TYPES_TOTAL;
        break;
    }
    case associative_fluid: {
        keys2 = FLUIDS_get_string_fluid_types_map();
        total2 = FLUIDS_TOTAL;
        break;
    }
    case associative_energy: {
        keys2 = ENERGIES_get_string_energy_types_map();
        total2 = ENERGIES_TOTAL;
        break;
    }
    }
    dynarr* type2row = CSV_row(0, csv);
    for (int i = 1; i <= total2; i++) {
        int type = 0;
        read_name(keys2, CSV_cell(i, type2row), &type, false);
        push_to_dynarr(&type, &type2s);
    }

    // Allocates the memory for the returned array.
    size_t size = get_size(valtype);
    void* arr = SDL_calloc(total1 * total2, size);

    // Parses values and sets them on the array.
    for (int i = 1; i <= total1; i++) {
        dynarr* row = CSV_row(i, csv);
        for (int j = 1; j <= total2; j++) {
            if (j < row->len) {
                int t1 = *(int*)dynarr_at(i - 1, &type1s);
                int t2 = *(int*)dynarr_at(j - 1, &type2s);
                read_value(dynarr_at(j, row),
                           valtype,
                           (Uint8*)arr + (t1 * total2 + t2) * size);
            }
        }
    }

    deinit_hashmap(&keys1);
    deinit_hashmap(&keys2);
    deinit_dynarr(&type1s);
    deinit_dynarr(&type2s);

    return arr;
}
