#include "tests/data-integrity.h"
#include "../../out/paths.h" // Actual filepaths, not the mocked ones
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
#include "tests.h"
#include <SDL3/SDL.h>
#include <stdio.h>

// Type a CSV value must have to be read by its loader.
typedef enum {
    val_double,
    val_int,
    val_uint8,
    val_sint8,
    val_uint32,
    val_bool,
    val_fluid,
    val_tile,
    val_energy,
    val_energy_interaction,
    val_particle,
    val_particle_shader,
    val_reaction_sound,
    val_reaction_product,
    val_bgs_track,
    val_jump_class,
    val_fall_class,
    val_run_class,
    val_swim_class,
    val_fly_class,
    val_size_class,
} val_type;

// For associative tables
typedef enum {
    associative_tile,
    associative_fluid,
    associative_energy
} associative_type;

// Row of a key/value CSV, a key followed by `min` up to `max` values if it's an
// array.
typedef struct {
    const char* key;
    val_type type;
    size_t min;
    size_t max;
} key_spec;

// Column of a CSV with a header row, each row having a value under it.
typedef struct {
    const char* name;
    val_type type;
} column_spec;

static const char bloom_csv[] = {
#embed RENDERER_BLOOM_CSV_PATH suffix(, '\0')
};
static const char ripples_csv[] = {
#embed FLUIDS_RIPPLES_CSV_PATH suffix(, '\0')
};
static const char flames_csv[] = {
#embed PROPS_FLAMES_CSV_PATH suffix(, '\0')
};
static const char props_csv[] = {
#embed PHYSICS_PROPS_CSV_PATH suffix(, '\0')
};
static const char camera_csv[] = {
#embed CAMERA_CSV_PATH suffix(, '\0')
};
static const char core_csv[] = {
#embed PLAYER_BASE_CSV_PATH suffix(, '\0')
};
static const char presentation_csv[] = {
#embed PLAYER_PRESENTATION_CSV_PATH suffix(, '\0')
};
static const char entity_classes_csv[] = {
#embed ENTITY_CLASSES_CSV_PATH suffix(, '\0')
};
static const char frog_csv[] = {
#embed FROG_CSV_PATH suffix(, '\0')
};
static const char spider_csv[] = {
#embed SPIDER_CSV_PATH suffix(, '\0')
};
static const char wisp_csv[] = {
#embed WISP_CSV_PATH suffix(, '\0')
};
static const char fluid_particles_csv[] = {
#embed FLUIDS_PARTICLES_CSV_PATH suffix(, '\0')
};
static const char fluids_csv[] = {
#embed FLUIDS_CSV_PATH suffix(, '\0')
};
static const char energies_csv[] = {
#embed ENERGIES_CSV_PATH suffix(, '\0')
};
static const char reactions_fluid_fluid_csv[] = {
#embed REACTIONS_FLUID_FLUID_CSV_PATH suffix(, '\0')
};
static const char platforms_csv[] = {
#embed CHUNKS_PLATFORMS_CSV_PATH suffix(, '\0')
};
static const char tiles_csv[] = {
#embed TILEMAP_TILES_CSV_PATH suffix(, '\0')
};
static const char particles_csv[] = {
#embed PARTICLES_CSV_PATH suffix(, '\0')
};
static const char fluids_audio_csv[] = {
#embed FLUIDS_AUDIO_CSV_PATH suffix(, '\0')
};
static const char tiles_audio_csv[] = {
#embed TILEMAP_AUDIO_CSV_PATH suffix(, '\0')
};
static const char reactions_audio_csv[] = {
#embed REACTIONS_AUDIO_CSV_PATH suffix(, '\0')
};
static const char tracks_csv[] = {
#embed BGS_TRACKS_CSV_PATH suffix(, '\0')
};

static hashmap tile_names = (hashmap){0};
static hashmap fluid_names = (hashmap){0};
static hashmap energy_names = (hashmap){0};
static hashmap energy_interaction_names = (hashmap){0};
static hashmap particle_names = (hashmap){0};
static hashmap particle_shader_names = (hashmap){0};
static hashmap reaction_product_names = (hashmap){0};
static hashmap reaction_sounds_names = (hashmap){0};
static hashmap bgs_track_names = (hashmap){0};
static hashmap jump_class_names = (hashmap){0};
static hashmap fall_class_names = (hashmap){0};
static hashmap run_class_names = (hashmap){0};
static hashmap swim_class_names = (hashmap){0};
static hashmap fly_class_names = (hashmap){0};
static hashmap size_class_names = (hashmap){0};

static void finish(const char* path, report* r) {
    char desc[FAIL_MESSAGE_MAX] = "";
    sprintf(desc, "Checking %s...", path);
    finish_report(desc, r);
}

static bool is_val(const char* s, val_type type) {
    if (type == val_fluid) return get_from_hashmap(s, &fluid_names);
    if (type == val_tile) return get_from_hashmap(s, &tile_names);
    if (type == val_energy) return get_from_hashmap(s, &energy_names);
    if (type == val_energy_interaction)
        return get_from_hashmap(s, &energy_interaction_names);
    if (type == val_particle)
        return !s[0] || get_from_hashmap(s, &particle_names);
    if (type == val_particle_shader)
        return !s[0] || get_from_hashmap(s, &particle_shader_names);
    if (type == val_reaction_product)
        return get_from_hashmap(s, &reaction_product_names);
    if (type == val_reaction_sound)
        return !s[0] || get_from_hashmap(s, &reaction_sounds_names);
    if (type == val_bgs_track) return get_from_hashmap(s, &bgs_track_names);
    if (type == val_jump_class) return get_from_hashmap(s, &jump_class_names);
    if (type == val_fall_class) return get_from_hashmap(s, &fall_class_names);
    if (type == val_run_class) return get_from_hashmap(s, &run_class_names);
    if (type == val_swim_class) return get_from_hashmap(s, &swim_class_names);
    if (type == val_fly_class) return get_from_hashmap(s, &fly_class_names);
    if (type == val_size_class) return get_from_hashmap(s, &size_class_names);

    // `SDL_strtod()` and `SDL_strtol()` skip leading spaces, which we don't
    // want, and the whole string must be the number.
    size_t len = SDL_strlen(s);
    if (len == 0 || s[0] == ' ' || s[0] == '\t') return false;
    char* end = NULL;
    if (type == val_double) {
        SDL_strtod(s, &end);
        return end == s + len;
    }
    long n = SDL_strtol(s, &end, 10);
    if (end != s + len) return false;
    if (type == val_uint8) return n >= 0 && n <= 255;
    if (type == val_sint8) return n >= -128 && n <= 127;
    if (type == val_uint32) return n >= 0 && n <= SDL_MAX_UINT32;
    if (type == val_bool) return n == 0 || n == 1;
    return true;
}

static const char* val_type_name(val_type type) {
    switch (type) {
    case val_double:
        return "a number";
    case val_int:
        return "an integer";
    case val_uint8:
        return "an integer from 0 to 255";
    case val_sint8:
        return "an integer from -128 to 127";
    case val_uint32:
        return "an integer from 0 to 4294967295";
    case val_bool:
        return "0 or 1";
    case val_fluid:
        return "a fluid type";
    case val_tile:
        return "a tile type";
    case val_energy:
        return "an energy type";
    case val_energy_interaction:
        return "an energy interaction";
    case val_particle:
        return "a particle type or empty";
    case val_particle_shader:
        return "a particle shader or empty";
    case val_reaction_product:
        return "a reaction product";
    case val_reaction_sound:
        return "a reaction sound";
    case val_bgs_track:
        return "a background sound track";
    case val_jump_class:
        return "a jump class";
    case val_fall_class:
        return "a fall class";
    case val_run_class:
        return "a run class";
    case val_swim_class:
        return "a swim class";
    case val_fly_class:
        return "a fly class";
    case val_size_class:
        return "a size class";
    }
    return "";
}

static const char* associative_type_name(associative_type type) {
    switch (type) {
    case associative_tile:
        return "a tile type";
    case associative_fluid:
        return "a fluid type";
    case associative_energy:
        return "an energy type";
    }
    return "";
}

static dynarr* get_row(dynarr* parsed, const char* key) {
    for (size_t i = 0; i < parsed->len; i++) {
        dynarr* row = CSV_row(i, parsed);
        if (SDL_strcmp(CSV_cell(0, row), key) == 0) return row;
    }
    return NULL;
}

// Checks a CSV of rows starting with a key followed by its values. Each key on
// `specs` must be there exactly once, with no other keys. Single cell rows
// that aren't keys are section headers and are skipped, while ones that are
// keys have no values, which is fine for lists that can be empty.
static void
check_keys_csv(report* r, dynarr* parsed, const key_spec* specs, size_t n) {
    size_t counts[MAX_EXPECTATIONS] = {0};
    for (size_t i = 0; i < parsed->len; i++) {
        dynarr* row = CSV_row(i, parsed);
        char* key = CSV_cell(0, row);

        size_t s = 0;
        while (s < n && SDL_strcmp(specs[s].key, key) != 0)
            s++;
        if (row->len < 2 && s == n) continue;
        check(r, s < n, "Row %lu: unknown key \"%s\"", i + 1, key);
        if (s == n) continue;
        counts[s]++;

        size_t vals = row->len - 1;
        check(r,
              vals >= specs[s].min && vals <= specs[s].max,
              "Row %lu: \"%s\" has %lu values, expected %lu to %lu",
              i + 1,
              key,
              vals,
              specs[s].min,
              specs[s].max);
        for (size_t j = 1; j < row->len; j++)
            check(r,
                  is_val(CSV_cell(j, row), specs[s].type),
                  "Row %lu: \"%s\" value \"%s\" should be %s",
                  i + 1,
                  key,
                  CSV_cell(j, row),
                  val_type_name(specs[s].type));
    }
    for (size_t s = 0; s < n; s++)
        check(r,
              counts[s] == 1,
              "Key \"%s\" found %lu times, expected once",
              specs[s].key,
              counts[s]);
}

// Index of the row naming the columns of a CSV, the first one that isn't a
// single cell section header, or `-1` if missing.
static int get_header(dynarr* parsed) {
    for (size_t i = 0; i < parsed->len; i++)
        if (CSV_row(i, parsed)->len >= 2) return i;
    return -1;
}

// Checks a CSV whose first row is a header naming its columns, and each row
// after it has a value under every column. Every column on `specs` must be on
// the header exactly once, with no other columns. Single cell rows are section
// headers and are skipped, like their loaders do. `CSV_parse()` drops the
// empty cells at the end of a row, so rows can be shorter than the header, and
// the cells past their end are checked as empty, like their loaders read them.
static void check_columns_csv(report* r,
                              dynarr* parsed,
                              const column_spec* specs,
                              size_t n) {
    int h = get_header(parsed);
    check(r, h >= 0, "Missing the header row");
    if (h < 0) return;

    dynarr* header = CSV_row(h, parsed);
    size_t indexes[MAX_EXPECTATIONS] = {0};
    size_t counts[MAX_EXPECTATIONS] = {0};
    for (size_t c = 0; c < header->len; c++) {
        size_t s = 0;
        while (s < n && SDL_strcmp(specs[s].name, CSV_cell(c, header)) != 0)
            s++;
        check(r, s < n, "Unknown column \"%s\"", CSV_cell(c, header));
        indexes[c] = s;
        if (s < n) counts[s]++;
    }
    for (size_t s = 0; s < n; s++)
        check(r,
              counts[s] == 1,
              "Column \"%s\" found %lu times, expected once",
              specs[s].name,
              counts[s]);

    for (size_t i = h + 1; i < parsed->len; i++) {
        dynarr* row = CSV_row(i, parsed);
        if (row->len < 2) continue;
        check(r,
              row->len <= header->len,
              "Row %lu has %lu values, expected up to %lu",
              i + 1,
              row->len,
              header->len);
        for (size_t c = 0; c < header->len; c++) {
            if (indexes[c] == n) continue;
            const char* cell = c < row->len ? CSV_cell(c, row) : "";
            check(r,
                  is_val(cell, specs[indexes[c]].type),
                  "Row %lu: \"%s\" value \"%s\" should be %s",
                  i + 1,
                  specs[indexes[c]].name,
                  cell,
                  val_type_name(specs[indexes[c]].type));
        }
    }
}

// Index of column `name` on the header, or `-1` if missing.
static int get_column(dynarr* parsed, const char* name) {
    int h = get_header(parsed);
    if (h < 0) return -1;
    dynarr* header = CSV_row(h, parsed);
    for (size_t c = 0; c < header->len; c++)
        if (SDL_strcmp(CSV_cell(c, header), name) == 0) return c;
    return -1;
}

// Checks as a CSV that's an associative table, that's a table with top and side
// headers. The ones on the side are type `type_a` while the ones on top are
// `type_b`, both containing all of the possible enums in any order and without
// repeating. Each other cell is of type `val`. This will check if the CSV has
// all of the enums, no repetitions and all filled cells are of type `val`.
// Always assume `parsed` is
static void check_associative_csv(report* r,
                                  dynarr* parsed,
                                  associative_type type_a,
                                  associative_type type_b,
                                  val_type val) {
    int h = get_header(parsed);
    check(r, h >= 0, "Missing the top associative header row");
    if (h < 0) return;

    int side_total = 0;
    int side_start = 0;
    val_type side_val = 0;
    switch (type_a) {
    case associative_tile:
        side_total = TILEMAP_TILE_TYPES_TOTAL;
        side_start = 1;
        side_val = val_tile;
        break;
    case associative_fluid:
        side_total = FLUIDS_TOTAL;
        side_start = 0;
        side_val = val_fluid;
        break;
    case associative_energy:
        side_total = ENERGIES_TOTAL;
        side_start = 0;
        side_val = val_energy;
        break;
    }
    check(r,
          parsed->len == (side_total - side_start) + 1 - h,
          "Associative table's side values col with wrong size");
    for (int i = 1; i <= side_total - side_start - h; i++) {
        char* cell = CSV_cell(0, CSV_row(i, parsed));
        check(r,
              is_val(cell, side_val),
              "Associative table's side values col with a non %s",
              associative_type_name(type_a));
        for (int j = 1; j < i; j++) {
            check(r,
                  SDL_strcmp(cell, CSV_cell(0, CSV_row(j, parsed))) != 0,
                  "Associative table's side values col with repeating values");
        }
    }

    int top_total = 0;
    int top_start = 0;
    val_type top_val = 0;
    switch (type_b) {
    case associative_tile:
        top_total = TILEMAP_TILE_TYPES_TOTAL;
        top_start = 1;
        top_val = val_tile;
        break;
    case associative_fluid:
        top_total = FLUIDS_TOTAL;
        top_start = 0;
        top_val = val_fluid;
        break;
    case associative_energy:
        top_total = ENERGIES_TOTAL;
        top_start = 0;
        top_val = val_energy;
        break;
    }
    dynarr* top = CSV_row(h, parsed);
    check(r,
          top->len == (top_total - top_start) + 1,
          "Associative table's top values row with wrong size");
    for (int i = 1; i <= top_total - top_start; i++) {
        char* cell = CSV_cell(i, top);
        check(r,
              is_val(cell, top_val),
              "Associative table's top row's %d's entry not %s",
              i,
              associative_type_name(type_b));
        for (int j = 1; j < i; j++) {
            check(r,
                  SDL_strcmp(cell, CSV_cell(j, top)) != 0,
                  "Associative table's top values row with repeating values");
        }
    }

    for (int i = 1; i <= top_total - top_start; i++) {
        for (int j = 1; j <= side_total - side_start - h; j++) {
            dynarr* row = CSV_row(j, parsed);
            char* cell = row->len > i ? CSV_cell(i, row) : "";
            check(r,
                  is_val(cell, val) || SDL_strlen(cell) == 0,
                  "Entry %d,%d not %s",
                  i,
                  j,
                  val_type_name(val));
        }
    }
}

static void check_bloom(void) {
    const key_spec specs[] = {
        {"threshold", val_double, 1, 1},
        {"soft_threshold", val_double, 1, 1},
        {"intensities", val_double, 1, RENDERER_BLOOM_MAX_ITERATIONS},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(bloom_csv);
    check_keys_csv(&r, &parsed, specs, SDL_arraysize(specs));
    CSV_free(&parsed);
    finish(RENDERER_BLOOM_CSV_PATH, &r);
}

static void check_ripples(void) {
    const key_spec specs[] = {
        {"body_max_speed", val_double, 1, 1},
        {"prop_max_speed", val_double, 1, 1},
        {"prop_min_speed", val_double, 1, 1},
        {"new_body_ripple_pix_size", val_int, 1, 1},
        {"new_prop_ripple_pix_size", val_int, 1, 1},
        {"body_ripple_strength", val_double, 1, 1},
        {"prop_ripple_strength", val_double, 1, 1},
        {"refraction", val_double, 1, 1},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(ripples_csv);
    check_keys_csv(&r, &parsed, specs, SDL_arraysize(specs));
    CSV_free(&parsed);
    finish(FLUIDS_RIPPLES_CSV_PATH, &r);
}

static void check_flames(void) {
    const key_spec specs[] = {
        {"emit_w", val_double, 1, 1},
        {"emit_h", val_double, 1, 1},
        {"base_time", val_double, 1, 1},
        {"spark_min_time", val_double, 1, 1},
        {"spark_max_time", val_double, 1, 1},
        {"emit_base_speed", val_double, 1, 1},
        {"emit_spark_speed", val_double, 1, 1},
        {"spread", val_double, 1, 1},
        {"speed_jitter", val_double, 1, 1},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(flames_csv);
    check_keys_csv(&r, &parsed, specs, SDL_arraysize(specs));
    CSV_free(&parsed);
    finish(PROPS_FLAMES_CSV_PATH, &r);
}

static void check_props(void) {
    const key_spec specs[] = {
        {"prop_body_collision_pad", val_double, 1, 1},
        {"prop_global_damping", val_double, 1, 1},
        {"vine_color", val_uint8, 4, 4},
        {"vine_gravity", val_double, 1, 1},
        {"vine_fluid_gravity", val_double, 1, 1},
        {"vine_destroyer_fluids", val_fluid, 0, FLUIDS_TOTAL},
        {"vine_cut_duration", val_double, 1, 1},
        {"vine_fade_time", val_double, 1, 1},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(props_csv);
    check_keys_csv(&r, &parsed, specs, SDL_arraysize(specs));
    CSV_free(&parsed);
    finish(PHYSICS_PROPS_CSV_PATH, &r);
}

static void check_camera(void) {
    const key_spec specs[] = {{"smoothing_range", val_double, 1, 1},
                              {"smoothing_min_speed", val_double, 1, 1},
                              {"smoothing_max_speed", val_double, 1, 1},
                              {"target_center_range", val_double, 1, 1}};
    report r = (report){0};
    dynarr parsed = CSV_parse(camera_csv);
    check_keys_csv(&r, &parsed, specs, SDL_arraysize(specs));
    CSV_free(&parsed);
    finish(CAMERA_CSV_PATH, &r);
}

static void check_player_core(void) {
    const key_spec specs[] = {
        {"max_speed", val_double, 1, 1},
        {"acceleration", val_double, 1, 1},
        {"friction", val_double, 1, 1},
        {"gravity", val_double, 1, 1},
        {"max_fall_speed", val_double, 1, 1},
        {"jump_speed", val_double, 1, 1},
        {"jump_cut", val_double, 1, 1},
        {"coyote_jump_time", val_double, 1, 1},
        {"jump_buffer_time", val_double, 1, 1},
        {"swimming_max_speed", val_double, 1, 1},
        {"swimming_max_fall_speed", val_double, 1, 1},
        {"swimming_acceleration", val_double, 1, 1},
        {"swimming_friction", val_double, 1, 1},
        {"swimming_gravity", val_double, 1, 1},
        {"swimming_swim_speed", val_double, 1, 1},
        {"width", val_uint8, 1, 1},
        {"height", val_uint8, 1, 1},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(core_csv);
    check_keys_csv(&r, &parsed, specs, SDL_arraysize(specs));
    CSV_free(&parsed);
    finish(PLAYER_BASE_CSV_PATH, &r);
}

// Each class on `names` must be on a row of its own, `<prefix>_<name>`, with
// `n` values of `type`, and there must be no other classes.
static size_t add_class_specs(key_spec* specs,
                              char (*keys)[KEY_MAX_SIZE],
                              const hashmap* names,
                              const char* prefix,
                              val_type type,
                              size_t n) {
    for (size_t i = 0; i < names->len; i++) {
        sprintf(keys[i], "%s_%s", prefix, hashmap_key_at(i, names));
        specs[i] = (key_spec){keys[i], type, n, n};
    }
    return names->len;
}

static void check_entity_classes(void) {
    static key_spec specs[MAX_EXPECTATIONS];
    static char keys[MAX_EXPECTATIONS][KEY_MAX_SIZE];
    size_t n = 0;
    n += add_class_specs(
        specs + n, keys + n, &jump_class_names, "jump", val_double, 1);
    n += add_class_specs(
        specs + n, keys + n, &fall_class_names, "fall", val_double, 2);
    n += add_class_specs(
        specs + n, keys + n, &run_class_names, "run", val_double, 3);
    n += add_class_specs(
        specs + n, keys + n, &swim_class_names, "swim", val_double, 4);
    n += add_class_specs(
        specs + n, keys + n, &fly_class_names, "fly", val_double, 3);
    n += add_class_specs(
        specs + n, keys + n, &size_class_names, "size", val_uint8, 2);
    report r = (report){0};
    dynarr parsed = CSV_parse(entity_classes_csv);
    check_keys_csv(&r, &parsed, specs, n);
    CSV_free(&parsed);
    finish(ENTITY_CLASSES_CSV_PATH, &r);
}

static void check_frog(void) {
    const char* anims[] = {
        "idle_anim", "airborne_up_anim", "airborne_down_anim"};
    char keys[SDL_arraysize(anims)][3][KEY_MAX_SIZE] = {0};
    const key_spec base_specs[] = {
        {"jump_class", val_jump_class, 1, 1},
        {"fall_class", val_fall_class, 1, 1},
        {"run_class", val_run_class, 1, 1},
        {"swim_class", val_swim_class, 1, 1},
        {"size_class", val_size_class, 1, 1},
        {"follow_distance", val_double, 1, 1},
        {"out_of_reach_retry", val_double, 1, 1},
        {"coords", val_uint8, 4, 4},
        {"offset", val_sint8, 2, 2},
        {"weight", val_double, 1, 1},
    };
    key_spec specs[SDL_arraysize(base_specs) + 3 * SDL_arraysize(anims)];
    SDL_memcpy(specs, base_specs, sizeof(base_specs));
    for (size_t a = 0; a < SDL_arraysize(anims); a++) {
        sprintf(keys[a][0], "%s_x", anims[a]);
        sprintf(keys[a][1], "%s_y", anims[a]);
        sprintf(keys[a][2], "%s_dur", anims[a]);
        size_t at = SDL_arraysize(base_specs) + 3 * a;
        specs[at] =
            (key_spec){keys[a][0], val_uint8, 1, SPRITES_ANIM_MAX_KEYFRAMES};
        specs[at + 1] =
            (key_spec){keys[a][1], val_uint8, 1, SPRITES_ANIM_MAX_KEYFRAMES};
        specs[at + 2] =
            (key_spec){keys[a][2], val_double, 1, SPRITES_ANIM_MAX_KEYFRAMES};
    }
    report r = (report){0};
    dynarr parsed = CSV_parse(frog_csv);
    check_keys_csv(&r, &parsed, specs, SDL_arraysize(specs));

    // Each keyframe of an animation needs its x, y and duration.
    for (size_t a = 0; a < SDL_arraysize(anims); a++) {
        dynarr* x = get_row(&parsed, keys[a][0]);
        dynarr* y = get_row(&parsed, keys[a][1]);
        dynarr* dur = get_row(&parsed, keys[a][2]);
        if (!x || !y || !dur) continue;
        check(&r,
              x->len == y->len && y->len == dur->len,
              "\"%s\" has %lu x, %lu y and %lu durations, expected the same",
              anims[a],
              x->len - 1,
              y->len - 1,
              dur->len - 1);
    }
    CSV_free(&parsed);
    finish(FROG_CSV_PATH, &r);
}

static void check_spider(void) {
    const char* anims[] = {"idle_anim", "walk_anim", "airborne_anim"};
    char keys[SDL_arraysize(anims)][3][KEY_MAX_SIZE] = {0};
    const key_spec base_specs[] = {
        {"fall_class", val_fall_class, 1, 1},
        {"run_class", val_run_class, 1, 1},
        {"size_class", val_size_class, 1, 1},
        {"follow_distance", val_double, 1, 1},
        {"out_of_reach_retry", val_double, 1, 1},
        {"coords", val_uint8, 4, 4},
        {"offset", val_sint8, 2, 2},
        {"weight", val_double, 1, 1},
        {"ceiling_offset", val_sint8, 2, 2},
        {"left_wall_offset", val_sint8, 2, 2},
        {"right_wall_offset", val_sint8, 2, 2},
    };
    key_spec specs[SDL_arraysize(base_specs) + 3 * SDL_arraysize(anims)];
    SDL_memcpy(specs, base_specs, sizeof(base_specs));
    for (size_t a = 0; a < SDL_arraysize(anims); a++) {
        sprintf(keys[a][0], "%s_x", anims[a]);
        sprintf(keys[a][1], "%s_y", anims[a]);
        sprintf(keys[a][2], "%s_dur", anims[a]);
        size_t at = SDL_arraysize(base_specs) + 3 * a;
        specs[at] =
            (key_spec){keys[a][0], val_uint8, 1, SPRITES_ANIM_MAX_KEYFRAMES};
        specs[at + 1] =
            (key_spec){keys[a][1], val_uint8, 1, SPRITES_ANIM_MAX_KEYFRAMES};
        specs[at + 2] =
            (key_spec){keys[a][2], val_double, 1, SPRITES_ANIM_MAX_KEYFRAMES};
    }
    report r = (report){0};
    dynarr parsed = CSV_parse(spider_csv);
    check_keys_csv(&r, &parsed, specs, SDL_arraysize(specs));

    // Each keyframe of an animation needs its x, y and duration.
    for (size_t a = 0; a < SDL_arraysize(anims); a++) {
        dynarr* x = get_row(&parsed, keys[a][0]);
        dynarr* y = get_row(&parsed, keys[a][1]);
        dynarr* dur = get_row(&parsed, keys[a][2]);
        if (!x || !y || !dur) continue;
        check(&r,
              x->len == y->len && y->len == dur->len,
              "\"%s\" has %lu x, %lu y and %lu durations, expected the same",
              anims[a],
              x->len - 1,
              y->len - 1,
              dur->len - 1);
    }
    CSV_free(&parsed);
    finish(SPIDER_CSV_PATH, &r);
}

static void check_wisp(void) {
    const key_spec specs[] = {
        {"fly_class", val_fly_class, 1, 1},
        {"size_class", val_size_class, 1, 1},
        {"weight", val_double, 1, 1},
        {"follow_distance", val_double, 1, 1},
        {"out_of_reach_retry", val_double, 1, 1},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(wisp_csv);
    check_keys_csv(&r, &parsed, specs, SDL_arraysize(specs));
    CSV_free(&parsed);
    finish(WISP_CSV_PATH, &r);
}

// Checks the pins of the player's prop `prop`, mapped by frame on its
// `<prop>_anim_x` and `<prop>_anim_y` rows with a value on each of `pin_keys`
// for each frame. Frames are mapped by spritesheet cell, so they must be cells
// of the spritesheet, and every keyframe of the animations must be mapped,
// otherwise the prop falls back to the pins of whichever frame was mapped
// before. Mapped frames no animation uses are fine, they're drawn on the
// spritesheet and ready to be used.
static void check_pins(report* r,
                       dynarr* parsed,
                       const char* prop,
                       const char** pin_keys,
                       size_t n,
                       const char** anims,
                       char (*keys)[3][KEY_MAX_SIZE],
                       size_t anims_n) {
    char x_key[KEY_MAX_SIZE] = "";
    char y_key[KEY_MAX_SIZE] = "";
    sprintf(x_key, "%s_anim_x", prop);
    sprintf(y_key, "%s_anim_y", prop);
    dynarr* anim_x = get_row(parsed, x_key);
    dynarr* anim_y = get_row(parsed, y_key);
    if (!anim_x || !anim_y) return;

    for (size_t k = 0; k < n; k++) {
        dynarr* row = get_row(parsed, pin_keys[k]);
        if (!row) continue;
        check(r,
              row->len == anim_x->len,
              "\"%s\" has %lu values, expected %lu like \"%s\"",
              pin_keys[k],
              row->len - 1,
              anim_x->len - 1,
              x_key);
    }

    bool is_mapped[SPRITESHEET_X / SPRITESHEET_CELL_X]
                  [SPRITESHEET_Y / SPRITESHEET_CELL_Y] = {0};
    for (size_t i = 1; i < anim_x->len && i < anim_y->len; i++) {
        long x = SDL_strtol(CSV_cell(i, anim_x), NULL, 10);
        long y = SDL_strtol(CSV_cell(i, anim_y), NULL, 10);
        bool inside = x < SPRITESHEET_X / SPRITESHEET_CELL_X &&
                      y < SPRITESHEET_Y / SPRITESHEET_CELL_Y;
        check(r,
              inside,
              "%s frame %lu at %ld,%ld is outside the spritesheet",
              prop,
              i,
              x,
              y);
        if (inside) is_mapped[x][y] = true;
    }
    for (size_t a = 0; a < anims_n; a++) {
        dynarr* x = get_row(parsed, keys[a][0]);
        dynarr* y = get_row(parsed, keys[a][1]);
        for (size_t i = 1; x && y && i < x->len && i < y->len; i++) {
            long cx = SDL_strtol(CSV_cell(i, x), NULL, 10);
            long cy = SDL_strtol(CSV_cell(i, y), NULL, 10);
            if (cx >= SPRITESHEET_X / SPRITESHEET_CELL_X ||
                cy >= SPRITESHEET_Y / SPRITESHEET_CELL_Y)
                continue;
            check(r,
                  is_mapped[cx][cy],
                  "\"%s\" keyframe %lu at %ld,%ld has no %s pins",
                  anims[a],
                  i,
                  cx,
                  cy,
                  prop);
        }
    }
}

static void check_player_presentation(void) {
    const char* anims[] = {"idle_anim",
                           "moving_anim",
                           "airborne_anim",
                           "crouch_idle_anim",
                           "crouch_moving_anim",
                           "swimming_anim"};
    char keys[SDL_arraysize(anims)][3][KEY_MAX_SIZE] = {0};
    // Every cell of the spritesheet can be mapped once
    const size_t cells = (SPRITESHEET_X / SPRITESHEET_CELL_X) *
                         (SPRITESHEET_Y / SPRITESHEET_CELL_Y);
    const key_spec base_specs[] = {
        {"coords", val_uint8, 4, 4},
        {"offset", val_sint8, 2, 2},
        {"hair_col", val_uint8, 4, 4},
        {"hair_gravity", val_double, 1, 1},
        {"hair_fluid_gravity", val_double, 1, 1},
        {"hair_damping", val_double, 1, 1},
        {"hair_fluid_damping", val_double, 1, 1},
        {"hair_segments", val_uint8, 1, 1},
        {"hair_segments_length", val_double, 1, 1},
        {"hair_segments_two_ways", val_bool, 1, 1},
        {"hair_anim_x", val_uint8, 1, cells},
        {"hair_anim_y", val_uint8, 1, cells},
        {"hair_pin_x", val_uint8, 1, cells},
        {"hair_pin_y", val_uint8, 1, cells},
        {"cloak_out_col", val_uint8, 4, 4},
        {"cloak_in_col", val_uint8, 4, 4},
        {"cloak_gravity", val_double, 1, 1},
        {"cloak_fluid_gravity", val_double, 1, 1},
        {"cloak_damping", val_double, 1, 1},
        {"cloak_fluid_damping", val_double, 1, 1},
        {"cloak_horiz_segments", val_uint8, 1, 1},
        {"cloak_vert_segments", val_uint8, 1, 1},
        {"cloak_horiz_segment_length", val_double, 1, 1},
        {"cloak_vert_segment_length", val_double, 1, 1},
        {"cloak_horiz_segment_two_ways", val_bool, 1, 1},
        {"cloak_vert_segment_two_ways", val_bool, 1, 1},
        {"cloak_anim_x", val_uint8, 1, cells},
        {"cloak_anim_y", val_uint8, 1, cells},
        {"cloak_pin_l_x", val_uint8, 1, cells},
        {"cloak_pin_l_y", val_uint8, 1, cells},
        {"cloak_pin_r_x", val_uint8, 1, cells},
        {"cloak_pin_r_y", val_uint8, 1, cells},
        {"step_func_x", val_uint8, 1, cells},
        {"step_func_y", val_uint8, 1, cells},
    };
    const size_t base_n = SDL_arraysize(base_specs);
    key_spec specs[SDL_arraysize(base_specs) + 3 * SDL_arraysize(anims)];
    SDL_memcpy(specs, base_specs, sizeof(base_specs));
    for (size_t a = 0; a < SDL_arraysize(anims); a++) {
        sprintf(keys[a][0], "%s_x", anims[a]);
        sprintf(keys[a][1], "%s_y", anims[a]);
        sprintf(keys[a][2], "%s_dur", anims[a]);
        specs[base_n + 3 * a] =
            (key_spec){keys[a][0], val_uint8, 1, SPRITES_ANIM_MAX_KEYFRAMES};
        specs[base_n + 1 + 3 * a] =
            (key_spec){keys[a][1], val_uint8, 1, SPRITES_ANIM_MAX_KEYFRAMES};
        specs[base_n + 2 + 3 * a] =
            (key_spec){keys[a][2], val_double, 1, SPRITES_ANIM_MAX_KEYFRAMES};
    }
    report r = (report){0};
    dynarr parsed = CSV_parse(presentation_csv);
    check_keys_csv(&r, &parsed, specs, SDL_arraysize(specs));

    // Each keyframe of an animation needs its x, y and duration.
    for (size_t a = 0; a < SDL_arraysize(anims); a++) {
        dynarr* x = get_row(&parsed, keys[a][0]);
        dynarr* y = get_row(&parsed, keys[a][1]);
        dynarr* dur = get_row(&parsed, keys[a][2]);
        if (!x || !y || !dur) continue;
        check(&r,
              x->len == y->len && y->len == dur->len,
              "\"%s\" has %lu x, %lu y and %lu durations, expected the same",
              anims[a],
              x->len - 1,
              y->len - 1,
              dur->len - 1);
    }

    // Each frame calling the step function needs its x and y.
    dynarr* step_x = get_row(&parsed, "step_func_x");
    dynarr* step_y = get_row(&parsed, "step_func_y");
    if (step_x && step_y)
        check(&r,
              step_x->len == step_y->len,
              "\"step_func\" has %lu x and %lu y, expected the same",
              step_x->len - 1,
              step_y->len - 1);

    // The hair's and cloak's points are kept on arrays of fixed size.
    const char* segment_keys[] = {
        "hair_segments", "cloak_horiz_segments", "cloak_vert_segments"};
    const long segment_maxes[] = {PLAYER_HAIR_MAX_SEGMENTS,
                                  PLAYER_CLOAK_MAX_HORIZ_SEGMENTS,
                                  PLAYER_CLOAK_MAX_VERT_SEGMENTS};
    for (size_t k = 0; k < SDL_arraysize(segment_keys); k++) {
        dynarr* row = get_row(&parsed, segment_keys[k]);
        if (!row || row->len < 2) continue;
        long n = SDL_strtol(CSV_cell(1, row), NULL, 10);
        check(&r,
              n >= 1 && n <= segment_maxes[k],
              "\"%s\" is %ld, expected 1 to %ld",
              segment_keys[k],
              n,
              segment_maxes[k]);
    }

    const char* hair_keys[] = {"hair_anim_y", "hair_pin_x", "hair_pin_y"};
    const char* cloak_keys[] = {"cloak_anim_y",
                                "cloak_pin_l_x",
                                "cloak_pin_l_y",
                                "cloak_pin_r_x",
                                "cloak_pin_r_y"};
    check_pins(&r,
               &parsed,
               "hair",
               hair_keys,
               SDL_arraysize(hair_keys),
               anims,
               keys,
               SDL_arraysize(anims));
    check_pins(&r,
               &parsed,
               "cloak",
               cloak_keys,
               SDL_arraysize(cloak_keys),
               anims,
               keys,
               SDL_arraysize(anims));
    CSV_free(&parsed);
    finish(PLAYER_PRESENTATION_CSV_PATH, &r);
}

static void check_fluid_particles(void) {
    const key_spec specs[] = {
        {"gravity", val_double, 1, 1},
        {"size_threshold", val_double, 1, 1},
        {"fan_angle", val_double, 1, 1},
        {"angle_jitter", val_double, 1, 1},
        {"particle_max_speed", val_double, 1, 1},
        {"volume", val_double, 1, 1},
        {"body_max_speed", val_double, 1, 1},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(fluid_particles_csv);
    check_keys_csv(&r, &parsed, specs, SDL_arraysize(specs));
    CSV_free(&parsed);
    finish(FLUIDS_PARTICLES_CSV_PATH, &r);
}

// Checks the table has exactly one row for each of `names`, on its `column`,
// like its loader reads it. `what` names them on the errors.
static void check_each_name_once(report* r,
                                 dynarr* parsed,
                                 const char* column,
                                 const hashmap* names,
                                 const char* what) {
    int h = get_header(parsed);
    int col = get_column(parsed, column);
    size_t rows = 0;
    for (size_t j = h + 1; h >= 0 && j < parsed->len; j++)
        if (CSV_row(j, parsed)->len >= 2) rows++;
    for (size_t i = 0; i < names->len; i++) {
        const char* name = hashmap_key_at(i, names);
        size_t count = 0;
        for (size_t j = h + 1; h >= 0 && j < parsed->len; j++) {
            dynarr* row = CSV_row(j, parsed);
            if (row->len < 2) continue;
            if (col >= 0 && col < row->len &&
                SDL_strcmp(CSV_cell(col, row), name) == 0)
                count++;
        }
        check(r,
              count == 1,
              "%s \"%s\" found %lu times, expected once",
              what,
              name,
              count);
    }
    check(
        r, rows == names->len, "Has %lu rows, expected %lu", rows, names->len);
}

static void check_fluids(void) {
    const column_spec specs[] = {
        {"fluid", val_fluid},
        {"density", val_double},
        {"move_down_time", val_double},
        {"move_diag_time", val_double},
        {"move_side_time", val_double},
        {"min_spread", val_double},
        {"particle_vol", val_double},
        {"ripples_damping", val_double},
        {"slow_ripples", val_bool},
        {"col_r", val_uint8},
        {"col_g", val_uint8},
        {"col_b", val_uint8},
        {"col_a", val_uint8},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(fluids_csv);
    check_columns_csv(&r, &parsed, specs, SDL_arraysize(specs));

    check_each_name_once(&r, &parsed, "fluid", &fluid_names, "Fluid");
    CSV_free(&parsed);
    finish(FLUIDS_CSV_PATH, &r);
}

// Its first section has the fluids' SFX banks' cooldowns and their falloff
// range, and its second the table of each fluid's volumes, the step and land
// ones read by the tilemap.
static void check_fluids_audio(void) {
    const key_spec keys[] = {
        {"splash_cooldown", val_double, 1, 1},
        {"ripple_cooldown", val_double, 1, 1},
        {"falloff_range", val_double, 1, 1},
    };
    const column_spec specs[] = {
        {"fluid", val_fluid},
        {"static_max_vol", val_double},
        {"static_max_vol_at", val_double},
        {"running_max_vol", val_double},
        {"running_max_vol_at", val_double},
        {"splash_vol", val_double},
        {"ripple_vol", val_double},
        {"step_vol", val_double},
        {"land_vol", val_double},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse_section(fluids_audio_csv, 0);
    check_keys_csv(&r, &parsed, keys, SDL_arraysize(keys));
    CSV_free(&parsed);
    parsed = CSV_parse_section(fluids_audio_csv, 1);
    check_columns_csv(&r, &parsed, specs, SDL_arraysize(specs));
    check_each_name_once(&r, &parsed, "fluid", &fluid_names, "Fluid");
    CSV_free(&parsed);
    finish(FLUIDS_AUDIO_CSV_PATH, &r);
}

// Its first section has the steps' and landings' cooldown and falloff range,
// and its second the table of each tile type's volumes.
static void check_tiles_audio(void) {
    const key_spec keys[] = {
        {"sfx_cooldown", val_double, 1, 1},
        {"falloff_range", val_double, 1, 1},
    };
    const column_spec specs[] = {
        {"tile", val_tile},
        {"step_vol", val_double},
        {"land_vol", val_double},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse_section(tiles_audio_csv, 0);
    check_keys_csv(&r, &parsed, keys, SDL_arraysize(keys));
    CSV_free(&parsed);
    parsed = CSV_parse_section(tiles_audio_csv, 1);
    check_columns_csv(&r, &parsed, specs, SDL_arraysize(specs));
    check_each_name_once(&r, &parsed, "tile", &tile_names, "Tile");
    CSV_free(&parsed);
    finish(TILEMAP_AUDIO_CSV_PATH, &r);
}

static void check_energies(void) {
    dynarr parsed = CSV_parse(energies_csv);
    report r = (report){0};
    check_associative_csv(&r,
                          &parsed,
                          associative_energy,
                          associative_energy,
                          val_energy_interaction);
    CSV_free(&parsed);
    finish(ENERGIES_CSV_PATH, &r);
}

static void check_reactions_fluid_fluid(void) {
    dynarr parsed = CSV_parse(reactions_fluid_fluid_csv);
    report r = (report){0};
    check_associative_csv(&r,
                          &parsed,
                          associative_fluid,
                          associative_fluid,
                          val_reaction_product);
    CSV_free(&parsed);
    finish(REACTIONS_FLUID_FLUID_CSV_PATH, &r);
}

static void check_reactions_audio(void) {
    report r = (report){0};
    const key_spec keys[] = {
        {"sfx_cooldown", val_double, 1, 1},
        {"falloff_range", val_double, 1, 1},
    };
    dynarr parsed = CSV_parse_section(reactions_audio_csv, 0);
    check_keys_csv(&r, &parsed, keys, SDL_arraysize(keys));
    CSV_free(&parsed);

    parsed = CSV_parse_section(reactions_audio_csv, 1);
    check_associative_csv(
        &r, &parsed, associative_fluid, associative_fluid, val_reaction_sound);
    CSV_free(&parsed);

    parsed = CSV_parse_section(reactions_audio_csv, 2);
    check_associative_csv(
        &r, &parsed, associative_fluid, associative_fluid, val_double);
    CSV_free(&parsed);

    finish(REACTIONS_AUDIO_CSV_PATH, &r);
}

static void check_platforms(void) {
    const column_spec specs[] = {
        {"x", val_uint8},
        {"y", val_uint8},
        {"w", val_uint8},
        {"h", val_uint8},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(platforms_csv);
    check_columns_csv(&r, &parsed, specs, SDL_arraysize(specs));
    CSV_free(&parsed);
    finish(CHUNKS_PLATFORMS_CSV_PATH, &r);
}

static void check_tiles(void) {
    const column_spec specs[] = {
        {"type", val_tile},
        {"x", val_uint8},
        {"y", val_uint8},
        {"w", val_uint8},
        {"h", val_uint8},
        {"prod_x", val_uint8},
        {"prod_y", val_uint8},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(tiles_csv);
    check_columns_csv(&r, &parsed, specs, SDL_arraysize(specs));
    CSV_free(&parsed);
    finish(TILEMAP_TILES_CSV_PATH, &r);
}

static void check_particles(void) {
    const column_spec specs[] = {
        {"particle", val_particle},
        {"shader", val_particle_shader},
        {"sprite_x", val_uint8},
        {"sprite_y", val_uint8},
        {"sprite_w", val_uint8},
        {"sprite_h", val_uint8},
        {"lifetime", val_double},
        {"lifetime_jitter", val_double},
        {"fade_time", val_double},
        {"ignore_fluids", val_double},
        {"face_vel", val_bool},
        {"acc_x", val_double},
        {"acc_y", val_double},
        {"damping", val_double},
        {"tan_acc", val_double},
        {"slither_amp", val_double},
        {"slither_freq", val_double},
        {"bounce_count", val_uint8},
        {"bounce", val_double},
        {"bounce_until", val_double},
        {"col_r", val_uint8},
        {"col_g", val_uint8},
        {"col_b", val_uint8},
        {"col_a", val_uint8},
        {"col_str", val_double},
        {"col_jitter_r", val_uint8},
        {"col_jitter_g", val_uint8},
        {"col_jitter_b", val_uint8},
        {"col_jitter_a", val_uint8},
        {"death_particles", val_particle},
        {"death_count", val_int},
        {"death_speed", val_double},
        {"death_spread", val_double},
        {"death_speed_jitter", val_double},
        {"trail_particles", val_particle},
        {"trail_freq", val_double},
        {"trail_speed", val_double},
        {"trail_spread", val_double},
        {"trail_speed_jitter", val_double},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(particles_csv);
    check_columns_csv(&r, &parsed, specs, SDL_arraysize(specs));

    // The loader reads exactly one row for each particle type, `particle_none`
    // having none, so none of them can be empty either.
    int h = get_header(&parsed);
    int col = get_column(&parsed, "particle");
    size_t particles = 0;
    for (size_t j = h + 1; h >= 0 && j < parsed.len; j++)
        if (CSV_row(j, &parsed)->len >= 2) particles++;
    for (size_t i = 0; i < particle_names.len; i++) {
        const char* name = hashmap_key_at(i, &particle_names);
        size_t count = 0;
        for (size_t j = h + 1; j < parsed.len; j++) {
            dynarr* row = CSV_row(j, &parsed);
            if (row->len < 2) continue;
            if (col < row->len && SDL_strcmp(CSV_cell(col, row), name) == 0)
                count++;
        }
        check(&r,
              count == 1,
              "Particle \"%s\" found %lu times, expected once",
              name,
              count);
    }
    check(&r,
          particles == PARTICLES_TOTAL - 1,
          "Has %lu particles, expected %d",
          particles,
          PARTICLES_TOTAL - 1);
    CSV_free(&parsed);
    finish(PARTICLES_CSV_PATH, &r);
}


// Each track's loop points and whether it stops when silent, one row per
// track, which a track without loops its whole file for and doesn't stop.
static void check_tracks(void) {
    const column_spec specs[] = {
        {"track", val_bgs_track},
        {"loop_start", val_uint32},
        {"loop_end", val_uint32},
        {"stop_when_silent", val_bool},
    };
    report r = (report){0};
    dynarr parsed = CSV_parse(tracks_csv);
    check_columns_csv(&r, &parsed, specs, SDL_arraysize(specs));

    int h = get_header(&parsed);
    int track_col = get_column(&parsed, "track");
    int start_col = get_column(&parsed, "loop_start");
    int end_col = get_column(&parsed, "loop_end");
    for (size_t i = 0; i < bgs_track_names.len; i++) {
        const char* name = hashmap_key_at(i, &bgs_track_names);
        size_t count = 0;
        for (size_t j = h + 1; h >= 0 && j < parsed.len; j++) {
            dynarr* row = CSV_row(j, &parsed);
            if (row->len < 2) continue;
            if (track_col >= 0 && track_col < row->len &&
                SDL_strcmp(CSV_cell(track_col, row), name) == 0)
                count++;
        }
        check(&r,
              count == 1,
              "Track \"%s\" found %lu times, expected once",
              name,
              count);
    }

    // A `loop_end` of `0` is the end of the file.
    for (size_t j = h + 1;
         h >= 0 && start_col >= 0 && end_col >= 0 && j < parsed.len;
         j++) {
        dynarr* row = CSV_row(j, &parsed);
        if (row->len <= (size_t)SDL_max(start_col, end_col)) continue;
        long start = SDL_strtol(CSV_cell(start_col, row), NULL, 10);
        long end = SDL_strtol(CSV_cell(end_col, row), NULL, 10);
        check(&r,
              end == 0 || start < end,
              "Row %lu loops from %ld to %ld, expected start before end",
              j + 1,
              start,
              end);
    }
    CSV_free(&parsed);
    finish(BGS_TRACKS_CSV_PATH, &r);
}



void test_data_integrity(void) {
    printf(YELLOW "\nTesting data integrity...\n" RESET);

    fluid_names = FLUIDS_get_string_fluid_types_map();
    tile_names = TILEMAP_get_string_tile_types_map();
    energy_names = ENERGIES_get_string_energy_types_map();
    energy_interaction_names = ENERGIES_get_string_energy_interactions_map();
    particle_names = PARTICLES_get_string_particle_types_map();
    particle_shader_names = PARTICLES_get_string_particle_shaders_map();
    reaction_product_names = REACTIONS_get_string_reaction_products_map();
    reaction_sounds_names = REACTIONS_get_string_reaction_sounds_map();
    bgs_track_names = BGS_get_string_tracks_map();
    jump_class_names = ENTITY_get_string_jump_classes_map();
    fall_class_names = ENTITY_get_string_fall_classes_map();
    run_class_names = ENTITY_get_string_run_classes_map();
    swim_class_names = ENTITY_get_string_swim_classes_map();
    fly_class_names = ENTITY_get_string_fly_classes_map();
    size_class_names = ENTITY_get_string_size_classes_map();

    check_bloom();
    check_ripples();
    check_props();
    check_flames();
    check_camera();
    check_player_core();
    check_player_presentation();
    check_entity_classes();
    check_frog();
    check_spider();
    check_wisp();
    check_fluid_particles();
    check_fluids();
    check_fluids_audio();
    check_tiles_audio();
    check_reactions_fluid_fluid();
    check_reactions_audio();
    check_platforms();
    check_tiles();
    check_energies();
    check_particles();
    check_tracks();

    deinit_hashmap(&tile_names);
    deinit_hashmap(&fluid_names);
    deinit_hashmap(&energy_names);
    deinit_hashmap(&energy_interaction_names);
    deinit_hashmap(&particle_names);
    deinit_hashmap(&particle_shader_names);
    deinit_hashmap(&bgs_track_names);
    deinit_hashmap(&jump_class_names);
    deinit_hashmap(&fall_class_names);
    deinit_hashmap(&run_class_names);
    deinit_hashmap(&swim_class_names);
    deinit_hashmap(&fly_class_names);
    deinit_hashmap(&size_class_names);
}
