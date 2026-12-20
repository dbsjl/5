#include <pspctrl.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <psputility.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "komi_runtime.h"
#include "osk.h"
#include "ui.h"
#include "vk_job.h"
#include "vk_token.h"
#include "tilefinch/request_context.h"

PSP_MODULE_INFO("RVideo", PSP_MODULE_USER, 0, 1);
PSP_MAIN_THREAD_PRIORITY(32);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);
PSP_MAIN_THREAD_STACK_SIZE_KB(2560);
PSP_HEAP_SIZE_KB(-1);
PSP_HEAP_THRESHOLD_SIZE_KB(2048);

#define W KOMI_SCREEN_WIDTH
#define H KOMI_SCREEN_HEIGHT
#define ROW_H 36
#define TOP 30
#define FOOT 24

static Budget ui_budget;
static RvVkSearchResult results;
static char vk_token[512];
static char notice[192];
static uint64_t generation;
static uint32_t previous_buttons;
static uint32_t pressed_buttons;
static uint32_t button_ok = PSP_CTRL_CIRCLE;
static uint32_t button_back = PSP_CTRL_CROSS;

static void input_update(void)
{
    SceCtrlData pad;
    sceCtrlPeekBufferPositive(&pad, 1);
    pressed_buttons = pad.Buttons & ~previous_buttons;
    previous_buttons = pad.Buttons;
}

static bool hit(uint32_t button) { return (pressed_buttons & button) != 0; }

static void message(const char *value)
{
    snprintf(notice, sizeof(notice), "%s", value ? value : "");
}

static void frame_begin(void)
{
    uint16_t *v = psp_display_back_buffer(&komi.display);
    if (v) ui_fill(v, 0, 0, W, H, UI_BACKGROUND);
}

static void frame_end(void) { (void) psp_display_publish(&komi.display); }

static void draw_header(const char *title)
{
    uint16_t *v = psp_display_back_buffer(&komi.display);
    if (!v) return;
    ui_fill(v, 0, 0, W, TOP, UI_BAR);
    ui_text(v, 10, 7, W - 10, "RVideo", 16, UI_ACCENT);
    ui_text(v, 94, 7, W - 8, title ? title : "", 16, UI_TEXT);
}

static void draw_notice(const char *line1, const char *line2)
{
    frame_begin();
    uint16_t *v = psp_display_back_buffer(&komi.display);
    if (v) {
        draw_header("VK Видео");
        int width = ui_text_width(line1 ? line1 : "", 16);
        if (width > W - 20) width = W - 20;
        ui_text(v, (W - width) / 2, H / 2 - 20, W - 10,
                line1 ? line1 : "", 16, UI_TEXT);
        if (line2 && line2[0]) {
            width = ui_text_width(line2, 16);
            if (width > W - 20) width = W - 20;
            ui_text(v, (W - width) / 2, H / 2 + 8, W - 10,
                    line2, 16, UI_TEXT_MUTED);
        }
    }
    frame_end();
}

static void draw_list(size_t selected)
{
    frame_begin();
    uint16_t *v = psp_display_back_buffer(&komi.display);
    if (!v) return;
    draw_header("Поиск VK Видео");
    if (results.count == 0) {
        ui_text(v, 20, H / 2 - 8, W - 10, "Ничего не найдено", 16, UI_TEXT);
    }
    size_t first = selected > 3 ? selected - 3 : 0;
    for (size_t i = first; i < results.count && i < first + 6; i++) {
        int y = TOP + (int)(i - first) * ROW_H;
        if (i == selected) ui_fill(v, 0, y - 2, W, ROW_H, UI_ROW_SELECTED);
        char duration[24];
        unsigned sec = results.videos[i].duration;
        snprintf(duration, sizeof(duration), "%u:%02u", sec / 60u, sec % 60u);
        ui_text(v, 10, y + 3, W - 58, results.videos[i].title, 16, UI_TEXT);
        ui_text(v, W - 54, y + 3, W - 6, duration, 12, UI_TEXT_MUTED);
        char meta[64];
        if (results.videos[i].mp4_url[0])
            snprintf(meta, sizeof(meta), "MP4 %up", results.videos[i].height);
        else
            snprintf(meta, sizeof(meta), "Нет MP4 для PSP");
        ui_text(v, 12, y + 20, W - 8, meta, 12, UI_TEXT_MUTED);
    }
    ui_fill(v, 0, H - FOOT, W, FOOT, UI_BAR);
    ui_text(v, 8, H - FOOT + 5, W - 8,
            "O — открыть   X — назад   START — новый поиск", 12, UI_TEXT_MUTED);
    frame_end();
}

static bool load_search(const char *query)
{
    char error[192] = {0};
    RvVkSearchJob *job = rv_vk_search_begin(&komi.budget, query, vk_token,
                                            error, sizeof(error));
    if (!job) {
        message(error[0] ? error : "Не удалось начать поиск");
        return false;
    }
    memset(&results, 0, sizeof(results));
    RvVkStatus status = RV_VK_PENDING;
    uint64_t started = komi_now_us();
    while (status == RV_VK_PENDING) {
        status = rv_vk_search_pump(job, &results, error, sizeof(error));
        draw_notice("Ищем видео во VK…", "Подождите");
        komi_progress("vk-search");
        sceKernelDelayThread(10000);
        if (komi_now_us() - started > 45000000u) {
            snprintf(error, sizeof(error), "Поиск занял слишком много времени");
            status = RV_VK_FAILED;
        }
    }
    rv_vk_search_end(job);
    if (status != RV_VK_DONE) {
        message(error[0] ? error : "Ошибка поиска VK");
        return false;
    }
    message("");
    return true;
}

typedef struct { const char *title; } PlayerOverlay;

static void player_overlay(uint16_t *v, void *opaque)
{
    PlayerOverlay *overlay = (PlayerOverlay *) opaque;
    const PspUiMediaState *ui = &komi.media.ui;
    if (ui->failed || (!ui->playing && !ui->buffering)) {
        ui_shade(v, 0, 0, W, TOP);
        ui_text(v, 8, 6, W - 8, ui->failed ? "Не удалось запустить видео" : "Загрузка…",
                16, UI_TEXT);
    }
    ui_shade(v, 0, H - FOOT, W, FOOT);
    ui_text(v, 8, H - FOOT + 5, W - 8,
            "O — пауза   ←/→ — перемотка   X — назад", 12, UI_TEXT);
    if (overlay && overlay->title && overlay->title[0]) {
        ui_shade(v, 0, 0, W, TOP);
        ui_text(v, 8, 6, W - 8, overlay->title, 14, UI_TEXT);
    }
}

static void play_video(const RvVkVideo *video)
{
    if (!video->mp4_url[0]) {
        message("У этого видео нет подходящего MP4-потока");
        draw_notice("Нельзя воспроизвести", notice);
        sceKernelDelayThread(1800000);
        return;
    }
    draw_notice("Открываем видео…", video->title);
    bool accepted = psp_media_open_page_source(
        &komi.media, video->mp4_url, "https://vk.com/",
        ++generation, 1, TILEFINCH_REQUEST_MODE_NO_CORS,
        TILEFINCH_CREDENTIALS_OMIT, true, true);
    if (!accepted) {
        message("Плеер отклонил этот MP4-поток");
        draw_notice("Не удалось открыть видео", notice);
        sceKernelDelayThread(1800000);
        return;
    }
    PlayerOverlay overlay = { video->title };
    KomiPlayback playback = {0};
    previous_buttons = ~0u;
    for (;;) {
        input_update();
        if (hit(button_back)) break;
        if (hit(button_ok)) {
            PspUiMediaIntent intent = { .action = PSP_UI_MEDIA_ACTION_PLAY_PAUSE };
            psp_media_execute_intent(&komi.media, intent);
        }
        if (hit(PSP_CTRL_LEFT) || hit(PSP_CTRL_RIGHT)) {
            uint64_t at = komi.media.ui.current_time_us;
            uint64_t step = UINT64_C(10000000);
            uint64_t target = hit(PSP_CTRL_RIGHT) ? at + step : (at > step ? at - step : 0);
            if (komi.media.ui.duration_us && target >= komi.media.ui.duration_us)
                target = komi.media.ui.duration_us - 1000000u;
            (void) psp_media_request_seek(&komi.media, target, false);
        }
        (void) psp_media_open_watchdog(&komi.media);
        komi_playback_frame(&playback, player_overlay, &overlay, true);
        komi_progress(komi.media.ui.playing ? "vk-playing" : "vk-opening");
        if (komi.media.ui.ended || komi.media.ui.failed) {
            /* Keep the error/status visible until the user returns. */
            sceKernelDelayThread(10000);
        }
        if (hit(PSP_CTRL_START)) break;
    }
    komi_playback_close(&playback);
    previous_buttons = ~0u;
}

static bool search_dialog(void)
{
    for (;;) {
        char query[256] = "";
        if (!osk_input("Поиск видео VK", "", query, sizeof(query)) || !query[0])
            return false;
        if (!load_search(query)) {
            draw_notice("Ошибка поиска", notice);
            sceKernelDelayThread(1800000);
            continue;
        }

        size_t selected = 0;
        previous_buttons = ~0u;
        bool another_search = false;
        for (;;) {
            draw_list(selected);
            input_update();
            if (hit(button_back)) return true;
            if (hit(PSP_CTRL_UP) && selected > 0) selected--;
            if (hit(PSP_CTRL_DOWN) && selected + 1 < results.count) selected++;
            if (hit(PSP_CTRL_START)) {
                another_search = true;
                break;
            }
            if (hit(button_ok) && results.count) play_video(&results.videos[selected]);
            komi_progress("vk-list");
            sceDisplayWaitVblankStart();
        }
        if (!another_search) return true;
    }
}

int main(int argc, char **argv)
{
    komi_log_open(argc > 0 ? argv[0] : NULL, "rvideo.txt");
    komi_platform_init(false);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    int accept = 0;
    if (sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_UNKNOWN, &accept) >= 0
        && accept == 1) {
        button_ok = PSP_CTRL_CROSS;
        button_back = PSP_CTRL_CIRCLE;
    }
    budget_init(&ui_budget, 4u * 1024u * 1024u);
    char path[256];
    komi_sibling_path(path, sizeof(path), "fonts/TilefinchSans-Regular.ttf");
    (void) ui_init(&ui_budget, path);
    komi_sibling_path(path, sizeof(path), "vk_token.txt");
    if (!rv_vk_load_token_file(path, vk_token, sizeof(vk_token))) {
        draw_notice("Не найден vk_token.txt", "Положите токен рядом с EBOOT.PBP");
        sceKernelDelayThread(3500000);
        komi_log_close("missing-token");
        sceKernelExitGame();
        return 0;
    }
    draw_notice("Подключаемся к Wi-Fi…", NULL);
    if (!komi_services_init()) {
        draw_notice("Нет подключения к Wi-Fi", "Проверьте сохранённую сеть 2.4 ГГц");
        sceKernelDelayThread(3500000);
        komi_log_close("offline");
        sceKernelExitGame();
        return 0;
    }
    komi_set_watchdog_seconds(90);
    for (;;) {
        draw_notice("RVideo — VK Видео", "O — поиск   START — выход");
        input_update();
        if (hit(PSP_CTRL_START)) break;
        if (hit(button_ok) || hit(PSP_CTRL_TRIANGLE)) (void) search_dialog();
        komi_progress("home");
        sceDisplayWaitVblankStart();
    }
    psp_media_close(&komi.media);
    memset(vk_token, 0, sizeof(vk_token));
    komi_log_close("normal");
    sceKernelExitGame();
    return 0;
}
