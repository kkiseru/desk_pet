// SPDX-License-Identifier: Apache-2.0
#include "app_hello.h"
#include <stdio.h>
#include <stdlib.h>
#include "nvs_flash.h"
#include "nvs.h"
#include "bundle_gsp.h"

#define CLAMP100(v) ((v) > 100 ? 100 : ((v) < 0 ? 0 : (v)))
#define PET_TICK_MS 1000
#define NVS_NAMESPACE "mochi_pet"

typedef enum { SCREEN_MAIN, SCREEN_GAMES, SCREEN_GAME, SCREEN_RESULTS } pet_screen_t;
typedef enum { GAME_NONE, GAME_CATCH, GAME_MEMORY, GAME_WHACK } game_kind_t;

struct app_hello {
    esp_gsp_handle_t ui;
    pet_screen_t screen;
    game_kind_t game;
    unsigned hunger;
    unsigned happiness;
    unsigned energy;
    unsigned xp;
    unsigned score;
    unsigned game_time;
    unsigned streak;
    void *timer;
    esp_gsp_err_t last_error;
};

static void remember_error(struct app_hello *state, esp_gsp_err_t err) { if (err != ESP_GSP_OK) state->last_error = err; }

static esp_err_t pet_save(const struct app_hello *state)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        nvs_set_u32(handle, "hunger", state->hunger);
        nvs_set_u32(handle, "happiness", state->happiness);
        nvs_set_u32(handle, "energy", state->energy);
        nvs_set_u32(handle, "xp", state->xp);
        nvs_commit(handle);
        nvs_close(handle);
    }
    return err;
}

static void pet_load(struct app_hello *state)
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return;
    uint32_t value;
    if (nvs_get_u32(handle, "hunger", &value) == ESP_OK) state->hunger = value;
    if (nvs_get_u32(handle, "happiness", &value) == ESP_OK) state->happiness = value;
    if (nvs_get_u32(handle, "energy", &value) == ESP_OK) state->energy = value;
    if (nvs_get_u32(handle, "xp", &value) == ESP_OK) state->xp = value;
    nvs_close(handle);
}

static void update_pet_labels(struct app_hello *state)
{
    char text[32];
    snprintf(text, sizeof(text), "%u", state->hunger); remember_error(state, gsp_cat_pet_hunger_set_text(state->ui, text));
    snprintf(text, sizeof(text), "%u", state->happiness); remember_error(state, gsp_cat_pet_happiness_set_text(state->ui, text));
    snprintf(text, sizeof(text), "%u", state->energy); remember_error(state, gsp_cat_pet_energy_set_text(state->ui, text));

    if (state->happiness >= 80) {
        remember_error(state, gsp_cat_pet_pet_message_set_text(state->ui, "Mochi is purring!"));
    } else if (state->happiness >= 45) {
        remember_error(state, gsp_cat_pet_pet_message_set_text(state->ui, "Mochi feels cozy."));
    } else {
        remember_error(state, gsp_cat_pet_pet_message_set_text(state->ui, "Mochi needs attention."));
    }
}

static void show_screen(struct app_hello *state, pet_screen_t screen)
{
    state->screen = screen;
    remember_error(state, gsp_cat_pet_main_view_set_visible(state->ui, screen == SCREEN_MAIN));
    remember_error(state, gsp_cat_pet_games_view_set_visible(state->ui, screen == SCREEN_GAMES));
    remember_error(state, gsp_cat_pet_game_view_set_visible(state->ui, screen == SCREEN_GAME));
    remember_error(state, gsp_cat_pet_results_view_set_visible(state->ui, screen == SCREEN_RESULTS));
}

static void start_game(struct app_hello *state, game_kind_t game)
{
    state->game = game;
    state->score = 0;
    state->game_time = 20;
    const char *title = "Catch the Fish";
    if (game == GAME_MEMORY) title = "Memory Match";
    if (game == GAME_WHACK) title = "Whack-a-Mouse";
    remember_error(state, gsp_cat_pet_game_title_set_text(state->ui, title));
    show_screen(state, SCREEN_GAME);
}

static void finish_game(struct app_hello *state)
{
    unsigned xp = 10 + state->score / 2;
    unsigned happiness = state->score > 0 ? 8 : 3;
    state->xp += xp;
    state->happiness = CLAMP100((int)state->happiness + happiness);
    char text[32];
    snprintf(text, sizeof(text), "Score: %u", state->score); remember_error(state, gsp_cat_pet_result_score_set_text(state->ui, text));
    snprintf(text, sizeof(text), "+%u XP • +%u Happiness", xp, happiness); remember_error(state, gsp_cat_pet_reward_text_set_text(state->ui, text));
    remember_error(state, gsp_cat_pet_result_message_set_text(state->ui, state->score >= 12 ? "Mochi is proud of you!" : "Nice try! Mochi cheers for you."));
    pet_save(state);
    show_screen(state, SCREEN_RESULTS);
}

static void timer_tick(esp_gsp_handle_t ui, void *ctx)
{
    struct app_hello *state = ctx;
    (void)ui;
    if (state->screen == SCREEN_GAME) {
        if (state->game_time > 0) state->game_time--;
        char text[48];
        snprintf(text, sizeof(text), "Score: %u  Time: %u", state->score, state->game_time);
        remember_error(state, gsp_cat_pet_game_status_set_text(state->ui, text));
        if (state->game_time == 0) finish_game(state);
    } else {
        if (state->hunger > 1) state->hunger--; else state->hunger = 0;
        if (state->energy > 1) state->energy--; else state->energy = 0;
        if (state->happiness > 1) state->happiness--; else state->happiness = 0;
        update_pet_labels(state);
        pet_save(state);
    }
}

static void handle_event(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    struct app_hello *state = ctx;
    if (gsp_cat_pet_event_is_open_games(event)) show_screen(state, SCREEN_GAMES);
    else if (gsp_cat_pet_event_is_back_main(event) || gsp_cat_pet_event_is_back_to_main(event)) show_screen(state, SCREEN_MAIN);
    else if (gsp_cat_pet_event_is_start_catch(event)) start_game(state, GAME_CATCH);
    else if (gsp_cat_pet_event_is_start_memory(event)) start_game(state, GAME_MEMORY);
    else if (gsp_cat_pet_event_is_start_whack(event)) start_game(state, GAME_WHACK);
    else if (gsp_cat_pet_event_is_game_hit(event) && state->screen == SCREEN_GAME) {
        state->score += 2;
        state->streak++;
        char text[48]; snprintf(text, sizeof(text), "Score: %u  Time: %u", state->score, state->game_time);
        remember_error(state, gsp_cat_pet_game_status_set_text(ui, text));
    } else if (gsp_cat_pet_event_is_finish_game(event) && state->screen == SCREEN_GAME) finish_game(state);
    else if (gsp_cat_pet_event_is_replay_game(event) && state->game != GAME_NONE) start_game(state, state->game);
    else if (gsp_cat_pet_event_is_cat_feed(event)) {
        state->hunger = CLAMP100((int)state->hunger + 12); state->happiness = CLAMP100((int)state->happiness + 4);
        remember_error(state, gsp_cat_pet_pet_message_set_text(ui, "Snack time!")); update_pet_labels(state); pet_save(state);
    } else if (gsp_cat_pet_event_is_cat_sleep(event)) {
        state->energy = CLAMP100((int)state->energy + 15); state->hunger = CLAMP100((int)state->hunger - 3);
        remember_error(state, gsp_cat_pet_pet_message_set_text(ui, "Mochi takes a cozy nap.")); update_pet_labels(state); pet_save(state);
    } else if (gsp_cat_pet_event_is_cat_pet(event)) {
        state->happiness = CLAMP100((int)state->happiness + 6); state->streak++;
        remember_error(state, gsp_cat_pet_pet_message_set_text(ui, "Purrr... Mochi loves that!")); update_pet_labels(state); pet_save(state);
    }
}

esp_gsp_err_t app_hello_create(esp_gsp_handle_t ui, app_hello_handle_t *out_handle)
{
    if (!out_handle || !ui) return ESP_GSP_ERR_INVALID_ARG;
    *out_handle = NULL;
    struct app_hello *state = calloc(1, sizeof(*state));
    if (!state) return ESP_GSP_ERR_NO_MEM;
    state->ui = ui; state->hunger = 74; state->happiness = 100; state->energy = 100;
    pet_load(state); update_pet_labels(state); show_screen(state, SCREEN_MAIN);
    state->timer = esp_gsp_timer_create(ui, PET_TICK_MS, timer_tick, state);
    esp_gsp_err_t err = state->timer ? esp_gsp_on_event(ui, handle_event, state) : ESP_GSP_ERR_NO_MEM;
    if (err != ESP_GSP_OK) { if (state->timer) esp_gsp_timer_delete(ui, state->timer); free(state); return err; }
    *out_handle = state; return ESP_GSP_OK;
}

esp_gsp_err_t app_hello_read(app_hello_handle_t handle, app_hello_snapshot_t *out_snapshot)
{
    if (!handle || !out_snapshot) return ESP_GSP_ERR_INVALID_ARG;
    *out_snapshot = (app_hello_snapshot_t){.count = handle->xp, .celebrating = handle->happiness >= 80, .last_error = handle->last_error};
    return ESP_GSP_OK;
}

esp_gsp_err_t app_hello_destroy(app_hello_handle_t *handle)
{
    if (!handle) return ESP_GSP_ERR_INVALID_ARG;
    struct app_hello *state = *handle; if (!state) return ESP_GSP_OK;
    esp_gsp_err_t err = esp_gsp_on_event(state->ui, NULL, NULL); if (err != ESP_GSP_OK) return err;
    if (state->timer) { err = esp_gsp_timer_delete(state->ui, state->timer); if (err != ESP_GSP_OK) return err; }
    free(state); *handle = NULL; return ESP_GSP_OK;
}
