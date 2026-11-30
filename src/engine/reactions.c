#include "engine/reactions.h"
#include "data-structs/dynarr.h"
#include "data-structs/hashmap.h"
#include "defs.h"
#include "engine/audio.h"
#include "engine/camera.h"
#include "engine/fluids.h"
#include "engine/sfx.h"
#include "engine/tilemap.h"
#include "paths.h"
#include "services/csv.h"
#include "utils/parsing.h"
#include <SDL3/SDL.h>

#define REACTION_SFX_MAX 5
#define REACTION_SFX_VOICES_TOTAL 4

// ```
// typedef struct {
//     fluid_type fluid_a;
//     fluid_type fluid_b;
//     tile_type tile;
//     reaction_sfx sfx;
// } fluid_fluid_into_tile;
// ```
typedef struct {
    fluid_type fluid_a;
    fluid_type fluid_b;
    tile_type tile;
    reaction_sfx sfx;
} fluid_fluid_into_tile;

static const char fluid_fluid_csv[] = {
#embed REACTIONS_FLUID_FLUID_CSV_PATH suffix(, '\0')
};

static const char audio_csv[] = {
#embed REACTIONS_AUDIO_CSV_PATH suffix(, '\0')
};

static audio_wav* sfx_map[REACTIONS_SOUNDS_TOTAL + 1] = {0};

static dynarr ffit_data = (dynarr){0};

static size_t sfx_voices[REACTION_SFX_VOICES_TOTAL] = {0};
static bool sfx_voices_created = false;
static Uint8 sfx_next_voice = 0;
static Uint64 sfx_last_ns = 0;
static bool sfx_played = false;

static double sfx_cooldown = 0.0;
static double sfx_falloff_range = 0.0;



static void load_base_audio_data(void) {
    parsing_field keys[] = {
        {"sfx_cooldown", parsing_double, &sfx_cooldown},
        {"falloff_range", parsing_double, &sfx_falloff_range},
    };
    dynarr section0 = CSV_parse_section(audio_csv, 0);
    read_csv_keys(&section0, keys, SDL_arraysize(keys));
    CSV_free(&section0);

    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                "Base reaction audio data loaded successfully.");
}

static void load_fluid_fluid_data(void) {
    dynarr main_data = CSV_parse(fluid_fluid_csv);
    reaction_product(*products)[FLUIDS_TOTAL][FLUIDS_TOTAL] =
        read_csv_associative(&main_data,
                             associative_fluid,
                             associative_fluid,
                             parsing_reaction_product);
    CSV_free(&main_data);

    dynarr sounds_data = CSV_parse_section(audio_csv, 1);
    reaction_sounds(*sounds)[FLUIDS_TOTAL][FLUIDS_TOTAL] =
        read_csv_associative(&sounds_data,
                             associative_fluid,
                             associative_fluid,
                             parsing_reaction_sounds);
    CSV_free(&sounds_data);

    dynarr vols_data = CSV_parse_section(audio_csv, 2);
    double (*vols)[FLUIDS_TOTAL][FLUIDS_TOTAL] = read_csv_associative(
        &vols_data, associative_fluid, associative_fluid, parsing_double);
    CSV_free(&vols_data);


    // Parse and store the fluid+fluid=tile reactions
    init_dynarr(&ffit_data, sizeof(fluid_fluid_into_tile));
    for (int fluid_a = 0; fluid_a < FLUIDS_TOTAL; fluid_a++) {
        for (int fluid_b = 0; fluid_b < FLUIDS_TOTAL; fluid_b++) {
            reaction_product p = (*products)[fluid_a][fluid_b];
            if (p.type == product_none) continue;
            if (p.type == product_tile) {
                fluid_fluid_into_tile reaction = (fluid_fluid_into_tile){
                    .fluid_a = fluid_a,
                    .fluid_b = fluid_b,
                    .tile = p.tile,
                    .sfx =
                        {
                            .sound = (*sounds)[fluid_a][fluid_b],
                            .vol = (*vols)[fluid_a][fluid_b],
                        },
                };
                push_to_dynarr(&reaction, &ffit_data);
            }
        }
    }

    SDL_free(products);
    SDL_free(sounds);
    SDL_free(vols);

    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                "Reaction data loaded successfully.");
}


static void load_sfx(void) {
    REACTIONS_SOUNDS_MAP;
}

static void unload_sfx(void) {
    for (int i = 0; i < REACTIONS_SOUNDS_TOTAL; i++) {
        AUDIO_destroy_wav(sfx_map[i]);
    }
    if (sfx_voices_created)
        for (int i = 0; i < REACTION_SFX_VOICES_TOTAL; i++)
            SFX_del_voice(sfx_voices[i]);
    sfx_voices_created = false;
    sfx_next_voice = 0;
    sfx_played = false;
}



void REACTIONS_start(void) {
    load_base_audio_data();
    load_fluid_fluid_data();
    load_sfx();
}

void REACTIONS_stop(void) {
    unload_sfx();
    deinit_dynarr(&ffit_data);
}



static bool has_fluid(fluid_cell cell, fluid_type type) {
    return !cell.solid &&
           cell.volume[type] >
               REACTIONS_FLUID_FLUID_INTO_TILE_VOL_THRESHOLD - EPSILON;
}

static bool are_touching(fluid_cell a, fluid_cell b, fluid_fluid_into_tile r) {
    return (has_fluid(a, r.fluid_a) && has_fluid(b, r.fluid_b)) ||
           (has_fluid(a, r.fluid_b) && has_fluid(b, r.fluid_a));
}

static bool
react_inside_tile(fluid_cell (*cells)[FLUIDS_SPLIT_X][FLUIDS_SPLIT_Y],
                  fluid_fluid_into_tile r) {
    for (Uint32 i = 0; i < FLUIDS_SPLIT_X; i++) {
        for (Uint32 j = 0; j < FLUIDS_SPLIT_Y; j++) {
            fluid_cell cell = (*cells)[i][j];
            if (are_touching(cell, cell, r)) return true;
            if (i + 1 < FLUIDS_SPLIT_X &&
                are_touching(cell, (*cells)[i + 1][j], r))
                return true;
            if (j + 1 < FLUIDS_SPLIT_Y &&
                are_touching(cell, (*cells)[i][j + 1], r))
                return true;
        }
    }
    return false;
}

// Checks the tile's top row of cells against the cells right above them.
static bool react_with_top(fluid_cell (*cells)[FLUIDS_SPLIT_X][FLUIDS_SPLIT_Y],
                           fluid_cell (*above)[FLUIDS_SPLIT_X][1],
                           fluid_fluid_into_tile r) {
    for (Uint32 i = 0; i < FLUIDS_SPLIT_X; i++)
        if (are_touching((*cells)[i][0], (*above)[i][0], r)) return true;
    return false;
}

static void clear_all_fluids(Uint32 x, Uint32 y, Uint32 w, Uint32 h) {
    for (Uint8 type = 0; type < FLUIDS_TOTAL; type++)
        FLUIDS_clear_at(x, y, w, h, type);
}

static void play_sfx(const fluid_fluid_into_tile* r, double x, double y) {
    if (!r->sfx.sound) return;
    Uint64 now = SDL_GetTicksNS();
    if (sfx_played &&
        now - sfx_last_ns < (Uint64)(sfx_cooldown * SDL_NS_PER_SECOND))
        return;
    if (!sfx_voices_created) {
        // Without SFX started, there's nothing to play them on
        for (int i = 0; i < REACTION_SFX_VOICES_TOTAL; i++)
            if (SFX_new_voice(audio_bus_gameplay_sounds, &sfx_voices[i]))
                return;
        sfx_voices_created = true;
    }
    SFX_play_voice_2d(sfx_voices[sfx_next_voice],
                      sfx_map[r->sfx.sound],
                      x,
                      y,
                      r->sfx.vol,
                      sfx_falloff_range);
    sfx_next_voice = (sfx_next_voice + 1) % REACTION_SFX_VOICES_TOTAL;
    sfx_last_ns = now;
    sfx_played = true;
}

// Squared distance from `(x,y)` to `cam`, `0` inside it.
static double get_distance_sq(SDL_FRect cam, double x, double y) {
    double dx = SDL_max(SDL_max(cam.x - x, x - (cam.x + cam.w)), 0.0);
    double dy = SDL_max(SDL_max(cam.y - y, y - (cam.y + cam.h)), 0.0);
    return dx * dx + dy * dy;
}

// Of every reaction happening on a pass, only the sound of the one closest to
// the camera is played, from the center of its tile.
void REACTIONS_do_fluid_fluid_into_tile_reactions(void) {
    SDL_FRect cam = CAMERA_get_rect();
    const fluid_fluid_into_tile* closest = NULL;
    double closest_dist = 0.0, closest_x = 0.0, closest_y = 0.0;

    SDL_Rect sim = FLUIDS_get_simulated_rect();
    Uint16 from_x = sim.x / FLUIDS_SPLIT_X;
    Uint16 from_y = sim.y / FLUIDS_SPLIT_Y;
    for (Uint16 x = from_x; x < from_x + SIMULATION_SPACE_X; x++) {
        for (Uint16 y = from_y; y < from_y + SIMULATION_SPACE_Y; y++) {
            tile t = (tile){0};
            TILEMAP_get_at(x, y, &t);
            if (t.type && !t.platform) continue;

            Uint32 cx = x * FLUIDS_SPLIT_X;
            Uint32 cy = y * FLUIDS_SPLIT_Y;
            fluid_cell cells[FLUIDS_SPLIT_X][FLUIDS_SPLIT_Y];
            fluid_cell above[FLUIDS_SPLIT_X][1];
            FLUIDS_get_at(cx, cy, FLUIDS_SPLIT_X, FLUIDS_SPLIT_Y, &cells);
            if (y > 0)
                FLUIDS_get_at(cx, cy - 1, FLUIDS_SPLIT_X, 1, &above);
            else
                for (Uint32 i = 0; i < FLUIDS_SPLIT_X; i++)
                    above[i][0] = (fluid_cell){.solid = true};

            // The first reaction on the list to happen clears the fluids, so
            // the ones after it don't get checked.
            for (size_t i = 0; i < ffit_data.len; i++) {
                fluid_fluid_into_tile* r = dynarr_at(i, &ffit_data);
                bool inside = react_inside_tile(&cells, *r);
                if (!inside && !react_with_top(&cells, &above, *r)) continue;
                TILEMAP_produce_tile_at(x, y, r->tile);
                clear_all_fluids(cx, cy, FLUIDS_SPLIT_X, FLUIDS_SPLIT_Y);
                if (!inside) clear_all_fluids(cx, cy - 1, FLUIDS_SPLIT_X, 1);

                double px = (x + 0.5) * SPRITESHEET_CELL_X;
                double py = (y + 0.5) * SPRITESHEET_CELL_Y;
                double dist = get_distance_sq(cam, px, py);
                if (!closest || dist < closest_dist) {
                    closest = dynarr_at(i, &ffit_data);
                    closest_dist = dist;
                    closest_x = px;
                    closest_y = py;
                }
                break;
            }
        }
    }
    if (closest) play_sfx(closest, closest_x, closest_y);
}



hashmap REACTIONS_get_string_reaction_products_map(void) {
    hashmap map;
    init_hashmap(&map, sizeof(reaction_product));
    set_on_hashmap(&(reaction_product){.type = product_none}, "", &map);
    REACTIONS_FLUID_PRODUCT_TYPE_MAP;
    REACTIONS_TILE_PRODUCT_TYPE_MAP;
    return map;
}

hashmap REACTIONS_get_string_reaction_sounds_map(void) {
    hashmap map;
    init_hashmap(&map, sizeof(reaction_sounds));
    REACTIONS_SOUNDS_STRING_MAP;
    return map;
}
