// SPDX-License-Identifier: Apache-2.0

#include "app_hello.h"

#include <stdio.h>
#include <stdlib.h>

#include "bundle_gsp.h"

#define CLAMP_100(value) ((value) > 100 ? 100 : ((value) < 0 ? 0 : (value)))
#define PET_TICK_MS 10000

struct app_hello {
    esp_gsp_handle_t ui;
    uint32_t score;
    unsigned happiness;
    unsigned energy;
    unsigned streak;
    void *timer;
    esp_gsp_err_t last_error;
};

static void remember_error(struct app_hello *state, esp_gsp_err_t err)
{
    if (err != ESP_GSP_OK) {
        state->last_error = err;
    }
}

static void update_labels(struct app_hello *state)
{
    char value[32];

    snprintf(value, sizeof(value), "%u", state->score);
    remember_error(state, gsp_cat_pet_pet_score_set_text(state->ui, value));
    snprintf(value, sizeof(value), "%u%%", state->happiness);
    remember_error(state, gsp_cat_pet_happiness_set_text(state->ui, value));
    snprintf(value, sizeof(value), "%u%%", state->energy);
    remember_error(state, gsp_cat_pet_energy_set_text(state->ui, value));

    if (state->happiness >= 80) {
        remember_error(state, gsp_cat_pet_cat_mood_set_text(state->ui, "PURRING"));
        remember_error(state, gsp_cat_pet_alert_text_set_text(state->ui, "Best friend mode!"));
    } else if (state->happiness >= 45) {
        remember_error(state, gsp_cat_pet_cat_mood_set_text(state->ui, "CONTENT"));
        remember_error(state, gsp_cat_pet_alert_text_set_text(state->ui, "A cuddle sounds nice."));
    } else {
        remember_error(state, gsp_cat_pet_cat_mood_set_text(state->ui, "NEEDS LOVE"));
        remember_error(state, gsp_cat_pet_alert_text_set_text(state->ui, "Tap me for attention!"));
    }
}

static void pet_tick(esp_gsp_handle_t ui, void *ctx)
{
    struct app_hello *state = ctx;
    if (state->happiness > 2) {
        state->happiness -= 2;
    } else {
        state->happiness = 0;
    }
    if (state->energy > 1) {
        state->energy -= 1;
    } else {
        state->energy = 0;
    }
    update_labels(state);
    (void)ui;
}

static void handle_pet(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    struct app_hello *state = ctx;
    if (!gsp_cat_pet_event_is_cat_pet(event)) {
        return;
    }
    state->streak++;
    state->score += 2 + state->streak / 5;
    state->happiness = (unsigned)CLAMP_100((int)state->happiness + 7);
    state->energy = (unsigned)CLAMP_100((int)state->energy + 2);
    remember_error(state, gsp_cat_pet_alert_text_set_text(ui, "Purrr... +love!"));
    update_labels(state);
}

static void handle_feed(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    struct app_hello *state = ctx;
    if (!gsp_cat_pet_event_is_cat_feed(event)) {
        return;
    }
    state->score += 5;
    state->streak++;
    state->happiness = (unsigned)CLAMP_100((int)state->happiness + 4);
    state->energy = (unsigned)CLAMP_100((int)state->energy + 12);
    remember_error(state, gsp_cat_pet_alert_text_set_text(ui, "Snack time! +5 points"));
    update_labels(state);
}

static void handle_play(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    struct app_hello *state = ctx;
    if (!gsp_cat_pet_event_is_cat_play(event)) {
        return;
    }
    state->score += state->energy >= 10 ? 10 : 4;
    state->streak++;
    state->happiness = (unsigned)CLAMP_100((int)state->happiness + 10);
    state->energy = state->energy >= 8 ? state->energy - 8 : 0;
    remember_error(state, gsp_cat_pet_alert_text_set_text(ui, "Mini-game win! +points"));
    update_labels(state);
}

static void handle_alert(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    struct app_hello *state = ctx;
    if (!gsp_cat_pet_event_is_pet_alert(event)) {
        return;
    }
    state->score += 3;
    state->streak++;
    remember_error(state, gsp_cat_pet_alert_text_set_text(ui, "Hydration break! +3 points"));
    update_labels(state);
}

static void dispatch_pet_event(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    handle_pet(ui, event, ctx);
    handle_feed(ui, event, ctx);
    handle_play(ui, event, ctx);
    handle_alert(ui, event, ctx);
}

esp_gsp_err_t app_hello_create(esp_gsp_handle_t ui, app_hello_handle_t *out_handle)
{
    if (!out_handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out_handle = NULL;
    if (!ui) {
        return ESP_GSP_ERR_INVALID_ARG;
    }

    struct app_hello *state = calloc(1, sizeof(*state));
    if (!state) {
        return ESP_GSP_ERR_NO_MEM;
    }
    state->ui = ui;
    state->happiness = 72;
    state->energy = 84;
    state->score = 120;

    update_labels(state);
    esp_gsp_err_t err = state->last_error;
    if (err == ESP_GSP_OK) {
        state->timer = esp_gsp_timer_create(ui, PET_TICK_MS, pet_tick, state);
        if (!state->timer) {
            err = ESP_GSP_ERR_NO_MEM;
        }
    }
    if (err == ESP_GSP_OK) {
        err = esp_gsp_on_event(ui, dispatch_pet_event, state);
    }
    if (err != ESP_GSP_OK) {
        if (state->timer) {
            esp_gsp_timer_delete(ui, state->timer);
        }
        free(state);
        return err;
    }
    *out_handle = state;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_hello_read(app_hello_handle_t handle, app_hello_snapshot_t *out_snapshot)
{
    if (!handle || !out_snapshot) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out_snapshot = (app_hello_snapshot_t) {
        .count = handle->score,
        .celebrating = handle->happiness >= 80,
        .last_error = handle->last_error,
    };
    return ESP_GSP_OK;
}

esp_gsp_err_t app_hello_destroy(app_hello_handle_t *handle)
{
    if (!handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    struct app_hello *state = *handle;
    if (!state) {
        return ESP_GSP_OK;
    }
    esp_gsp_err_t err = esp_gsp_on_event(state->ui, NULL, NULL);
    if (err != ESP_GSP_OK) {
        return err;
    }
    if (state->timer) {
        err = esp_gsp_timer_delete(state->ui, state->timer);
        if (err != ESP_GSP_OK) {
            return err;
        }
    }
    free(state);
    *handle = NULL;
    return ESP_GSP_OK;
}
