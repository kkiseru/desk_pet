// SPDX-License-Identifier: Apache-2.0
#include "app_hello.h"
#include <stdlib.h>
#include "bundle_gsp.h"

#define CLAMP100(v) ((v) > 100 ? 100 : ((v) < 0 ? 0 : (v)))
#define ANIMATION_TICK_MS 260

typedef enum {
    ANIMATION_IDLE,
    ANIMATION_MEOW,
    ANIMATION_HAPPY,
    ANIMATION_WALK,
    ANIMATION_EATING,
    ANIMATION_SLEEPING,
} animation_t;

struct app_hello {
    esp_gsp_handle_t ui;
    unsigned xp;
    unsigned level;
    unsigned happiness;
    animation_t animation;
    unsigned animation_frame;
    unsigned animation_ticks;
    void *animation_timer;
    esp_gsp_err_t last_error;
};

static void start_animation(struct app_hello *state, animation_t animation);

static void remember_error(struct app_hello *state, esp_gsp_err_t err)
{
    if (err != ESP_GSP_OK) state->last_error = err;
}

static void set_level_bar(struct app_hello *state)
{
    unsigned progress = (state->xp % 100) / 10;
    remember_error(state, gsp_compact_main_level_segment_1_set_visible(state->ui, progress >= 1));
    remember_error(state, gsp_compact_main_level_segment_2_set_visible(state->ui, progress >= 2));
    remember_error(state, gsp_compact_main_level_segment_3_set_visible(state->ui, progress >= 3));
    remember_error(state, gsp_compact_main_level_segment_4_set_visible(state->ui, progress >= 4));
    remember_error(state, gsp_compact_main_level_segment_5_set_visible(state->ui, progress >= 5));
    remember_error(state, gsp_compact_main_level_segment_6_set_visible(state->ui, progress >= 6));
    remember_error(state, gsp_compact_main_level_segment_7_set_visible(state->ui, progress >= 7));
    remember_error(state, gsp_compact_main_level_segment_8_set_visible(state->ui, progress >= 8));
    remember_error(state, gsp_compact_main_level_segment_9_set_visible(state->ui, progress >= 9));
    remember_error(state, gsp_compact_main_level_segment_10_set_visible(state->ui, progress >= 10));
}

static void update_state(struct app_hello *state)
{
    char text[24];
    state->level = 1 + state->xp / 100;
    snprintf(text, sizeof(text), "LEVEL %u", state->level);
    remember_error(state, gsp_compact_main_pet_level_set_text(state->ui, text));
    set_level_bar(state);
}

static void handle_event(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    struct app_hello *state = ctx;
    if (gsp_compact_main_event_is_cat_pet(event)) {
        state->xp += 10; state->happiness = CLAMP100((int)state->happiness + 7);
        start_animation(state, ANIMATION_MEOW);
        remember_error(state, gsp_compact_main_pet_message_set_text(ui, "MEOW! +10 XP"));
    } else if (gsp_compact_main_event_is_cat_feed(event)) {
        state->xp += 10; state->happiness = CLAMP100((int)state->happiness + 4);
        start_animation(state, ANIMATION_EATING);
        remember_error(state, gsp_compact_main_pet_message_set_text(ui, "YUMMY! +10 XP"));
    } else if (gsp_compact_main_event_is_cat_play(event)) {
        state->xp += 10; state->happiness = CLAMP100((int)state->happiness + 10);
        start_animation(state, ANIMATION_HAPPY);
        remember_error(state, gsp_compact_main_pet_message_set_text(ui, "PLAYTIME! +10 XP"));
    } else if (gsp_compact_main_event_is_cat_sleep(event)) {
        state->xp += 10;
        start_animation(state, ANIMATION_SLEEPING);
        remember_error(state, gsp_compact_main_pet_message_set_text(ui, "Z Z Z... +10 XP"));
    } else {
        return;
    }
    update_state(state);
}

typedef esp_gsp_err_t (*sprite_visible_fn)(esp_gsp_handle_t, bool);

static sprite_visible_fn idle_frames[] = {
    gsp_compact_main_idle_1_set_visible, gsp_compact_main_idle_2_set_visible,
    gsp_compact_main_idle_3_set_visible, gsp_compact_main_idle_4_set_visible,
};
static sprite_visible_fn meow_frames[] = {
    gsp_compact_main_meow_1_set_visible, gsp_compact_main_meow_2_set_visible,
    gsp_compact_main_meow_3_set_visible, gsp_compact_main_meow_4_set_visible,
};
static sprite_visible_fn happy_frames[] = {
    gsp_compact_main_happy_1_set_visible, gsp_compact_main_happy_2_set_visible,
    gsp_compact_main_happy_3_set_visible, gsp_compact_main_happy_4_set_visible,
};
static sprite_visible_fn walk_frames[] = {
    gsp_compact_main_walk_1_set_visible, gsp_compact_main_walk_2_set_visible,
    gsp_compact_main_walk_3_set_visible, gsp_compact_main_walk_4_set_visible,
};
static sprite_visible_fn eating_frames[] = {
    gsp_compact_main_eating_1_set_visible, gsp_compact_main_eating_2_set_visible,
    gsp_compact_main_eating_3_set_visible, gsp_compact_main_eating_4_set_visible,
};
static sprite_visible_fn sleeping_frames[] = {
    gsp_compact_main_sleeping_1_set_visible, gsp_compact_main_sleeping_2_set_visible,
    gsp_compact_main_sleeping_3_set_visible, gsp_compact_main_sleeping_4_set_visible,
};

static void hide_all_frames(struct app_hello *state)
{
    sprite_visible_fn *families[] = {idle_frames, meow_frames, happy_frames, walk_frames, eating_frames, sleeping_frames};
    for (unsigned family = 0; family < 6; ++family) {
        for (unsigned frame = 0; frame < 4; ++frame) {
            remember_error(state, families[family][frame](state->ui, false));
        }
    }
}

static void show_animation_frame(struct app_hello *state)
{
    hide_all_frames(state);
    sprite_visible_fn *frames = idle_frames;
    if (state->animation == ANIMATION_MEOW) frames = meow_frames;
    else if (state->animation == ANIMATION_HAPPY) frames = happy_frames;
    else if (state->animation == ANIMATION_WALK) frames = walk_frames;
    else if (state->animation == ANIMATION_EATING) frames = eating_frames;
    else if (state->animation == ANIMATION_SLEEPING) frames = sleeping_frames;
    remember_error(state, frames[state->animation_frame % 4](state->ui, true));
}

static void animation_tick(esp_gsp_handle_t ui, void *ctx)
{
    struct app_hello *state = ctx;
    (void)ui;
    state->animation_frame = (state->animation_frame + 1) % 4;
    if (state->animation != ANIMATION_IDLE) {
        state->animation_ticks++;
        if (state->animation_ticks >= 12) {
            state->animation = ANIMATION_IDLE;
            state->animation_frame = 0;
            state->animation_ticks = 0;
        }
    }
    show_animation_frame(state);
}

static void start_animation(struct app_hello *state, animation_t animation)
{
    state->animation = animation;
    state->animation_frame = 0;
    state->animation_ticks = 0;
    show_animation_frame(state);
}

esp_gsp_err_t app_hello_create(esp_gsp_handle_t ui, app_hello_handle_t *out_handle)
{
    if (!out_handle || !ui) return ESP_GSP_ERR_INVALID_ARG;
    *out_handle = NULL;
    struct app_hello *state = calloc(1, sizeof(*state));
    if (!state) return ESP_GSP_ERR_NO_MEM;
    state->ui = ui;
    state->happiness = 100;
    state->animation = ANIMATION_IDLE;
    state->animation_timer = esp_gsp_timer_create(ui, ANIMATION_TICK_MS, animation_tick, state);
    if (!state->animation_timer) return ESP_GSP_ERR_NO_MEM;
    show_animation_frame(state);
    update_state(state);
    esp_gsp_err_t err = esp_gsp_on_event(ui, handle_event, state);
    if (err != ESP_GSP_OK) {
        esp_gsp_timer_delete(ui, state->animation_timer);
        free(state);
        return err;
    }
    *out_handle = state;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_hello_read(app_hello_handle_t handle, app_hello_snapshot_t *out_snapshot)
{
    if (!handle || !out_snapshot) return ESP_GSP_ERR_INVALID_ARG;
    *out_snapshot = (app_hello_snapshot_t){.count = handle->xp, .celebrating = handle->happiness >= 85, .last_error = handle->last_error};
    return ESP_GSP_OK;
}

esp_gsp_err_t app_hello_destroy(app_hello_handle_t *handle)
{
    if (!handle) return ESP_GSP_ERR_INVALID_ARG;
    struct app_hello *state = *handle;
    if (!state) return ESP_GSP_OK;
    esp_gsp_err_t err = esp_gsp_on_event(state->ui, NULL, NULL);
    if (err != ESP_GSP_OK) return err;
    if (state->animation_timer) {
        err = esp_gsp_timer_delete(state->ui, state->animation_timer);
        if (err != ESP_GSP_OK) return err;
    }
    free(state);
    *handle = NULL;
    return ESP_GSP_OK;
}
