// SPDX-License-Identifier: Apache-2.0
#include "app_hello.h"
#include <stdio.h>
#include <stdlib.h>
#include "bundle_gsp.h"

#define CLAMP100(v) ((v) > 100 ? 100 : ((v) < 0 ? 0 : (v)))
#define PET_TICK_MS 10000
#define MEOW_MS 900

struct app_hello {
    esp_gsp_handle_t ui;
    unsigned hunger;
    unsigned happiness;
    unsigned energy;
    unsigned xp;
    unsigned level;
    unsigned pet_streak;
    void *timer;
    void *meow_timer;
    esp_gsp_err_t last_error;
};

static void remember_error(struct app_hello *state, esp_gsp_err_t err) { if (err != ESP_GSP_OK) state->last_error = err; }

static void update_pet(struct app_hello *state)
{
    char text[24];
    state->level = 1 + state->xp / 100;
    snprintf(text, sizeof(text), "LEVEL %u", state->level); remember_error(state, gsp_mochi_main_pet_level_set_text(state->ui, text));

    if (state->happiness >= 85) remember_error(state, gsp_mochi_main_pet_message_set_text(state->ui, "PURRING WITH JOY!"));
    else if (state->happiness >= 50) remember_error(state, gsp_mochi_main_pet_message_set_text(state->ui, "MOCHI FEELS COZY."));
    else remember_error(state, gsp_mochi_main_pet_message_set_text(state->ui, "NEEDS SOME LOVE."));
}

static void pet_timer(esp_gsp_handle_t ui, void *ctx)
{
    struct app_hello *state = ctx; (void)ui;
    state->hunger = state->hunger > 1 ? state->hunger - 1 : 0;
    state->happiness = state->happiness > 1 ? state->happiness - 1 : 0;
    state->energy = state->energy > 1 ? state->energy - 1 : 0;
    update_pet(state); 
}

static void meow_close(esp_gsp_handle_t ui, void *ctx) { (void)ui; (void)ctx; }

static void start_meow(struct app_hello *state) { (void)state; }

static void handle_event(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    struct app_hello *state = ctx;
    if (gsp_mochi_main_event_is_cat_pet(event)) {
        state->pet_streak++; state->xp += 10; state->happiness = CLAMP100((int)state->happiness + 7); state->energy = CLAMP100((int)state->energy + 2);
        start_meow(state);
        remember_error(state, gsp_mochi_main_pet_message_set_text(ui, "MEOW! +10 XP"));
    } else if (gsp_mochi_main_event_is_cat_feed(event)) {
        state->hunger = CLAMP100((int)state->hunger + 12); state->happiness = CLAMP100((int)state->happiness + 4); state->xp += 10;
        start_meow(state);
        remember_error(state, gsp_mochi_main_pet_message_set_text(ui, "MEOW! YUMMY! +10 XP"));
    } else if (gsp_mochi_main_event_is_cat_play(event)) {
        state->happiness = CLAMP100((int)state->happiness + 10); state->energy = state->energy > 8 ? state->energy - 8 : 0; state->xp += 10;
        start_meow(state);
        remember_error(state, gsp_mochi_main_pet_message_set_text(ui, "MEOW! PLAY! +10 XP"));
    } else if (gsp_mochi_main_event_is_cat_sleep(event)) {
        state->energy = CLAMP100((int)state->energy + 15); state->hunger = state->hunger > 3 ? state->hunger - 3 : 0; state->xp += 10;
        remember_error(state, gsp_mochi_main_pet_message_set_text(ui, "Z Z Z... RESTED! +10 XP"));
    } else return;
    update_pet(state); 
}

esp_gsp_err_t app_hello_create(esp_gsp_handle_t ui, app_hello_handle_t *out_handle)
{
    if (!out_handle || !ui) return ESP_GSP_ERR_INVALID_ARG;
    *out_handle = NULL;
    struct app_hello *state = calloc(1, sizeof(*state));
    if (!state) return ESP_GSP_ERR_NO_MEM;
    state->ui = ui; state->hunger = 74; state->happiness = 100; state->energy = 100;
    update_pet(state);
    state->timer = esp_gsp_timer_create(ui, PET_TICK_MS, pet_timer, state);
    esp_gsp_err_t err = state->timer ? esp_gsp_on_event(ui, handle_event, state) : ESP_GSP_ERR_NO_MEM;
    if (err != ESP_GSP_OK) { if (state->timer) esp_gsp_timer_delete(ui, state->timer); free(state); return err; }
    *out_handle = state; return ESP_GSP_OK;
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
    struct app_hello *state = *handle; if (!state) return ESP_GSP_OK;
    esp_gsp_err_t err = esp_gsp_on_event(state->ui, NULL, NULL); if (err != ESP_GSP_OK) return err;
    if (state->timer) { err = esp_gsp_timer_delete(state->ui, state->timer); if (err != ESP_GSP_OK) return err; }
    if (state->meow_timer) { err = esp_gsp_timer_delete(state->ui, state->meow_timer); if (err != ESP_GSP_OK) return err; }
    free(state); *handle = NULL; return ESP_GSP_OK;
}
