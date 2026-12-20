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
#include "vk_api.h"
#include "vk_job.h"
#include "vk_search.h"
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
        draw_header("Rutube");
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
    draw_header("Поиск Rutube");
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
        snprintf(meta, sizeof(meta), "Rutube");
        ui_text(v, 12, y + 20, W - 8, meta, 12, UI_TEXT_MUTED);
    }
    ui_fill(v, 0, H - FOOT, W, FOOT, UI_BAR);
    ui_text(v, 8, H - FOOT + 5, W - 8,
            button_ok == PSP_CTRL_CROSS
                ? "КРЕСТ — открыть   КРУГ — назад   START — поиск"
                : "КРУГ — открыть   КРЕСТ — назад   START — поиск", 12, UI_TEXT_MUTED);
    frame_end();
}

static bool load_search(const char *query)
{
    char error[192] = {0};
    komi_progress("rutube-search-begin");
    komi_result("search begin query-bytes=%u heap-used=%u heap-free=%u",
                (unsigned) strlen(query), komi_heap_used(), komi_heap_free());
    RvVkSearchJob *job = rv_vk_search_begin(&komi.budget, query, NULL,
                                            error, sizeof(error));
    if (!job) {
        komi_result("search begin FAILED error=%s", error[0] ? error : "unknown");
        message(error[0] ? error : "Не удалось начать поиск");
        return false;
    }
    komi_result("search job created");
    memset(&results, 0, sizeof(results));
    RvVkStatus status = RV_VK_PENDING;
    uint64_t started = komi_now_us();
    while (status == RV_VK_PENDING) {
        status = rv_vk_search_pump(job, &results, error, sizeof(error));
        draw_notice("Ищем видео на Rutube…", "Подождите");
        komi_progress("rutube-search");
        sceKernelDelayThread(10000);
        if (komi_now_us() - started > 45000000u) {
            snprintf(error, sizeof(error), "Поиск занял слишком много времени");
            status = RV_VK_FAILED;
        }
    }
    komi_result("search finished status=%d results=%u error=%s heap-used=%u heap-free=%u",
                (int) status, (unsigned) results.count,
                error[0] ? error : "none", komi_heap_used(), komi_heap_free());
    rv_vk_search_end(job);
    komi_result("search handoff status=%d results=%u heap-used=%u heap-free=%u",
                (int) status, (unsigned) results.count,
                komi_heap_used(), komi_heap_free());
    if (status != RV_VK_DONE) {
        message(error[0] ? error : "Ошибка поиска Rutube");
        return false;
    }
    message("");
    return true;
}

typedef struct { const char *title; uint64_t controls_until_us; } PlayerOverlay;

static void player_overlay(uint16_t *v, void *opaque)
{
    PlayerOverlay *overlay = (PlayerOverlay *) opaque;
    const PspUiMediaState *ui = &komi.media.ui;
    uint64_t now = komi_now_us();
    bool visible = overlay && (now < overlay->controls_until_us
                                || ui->failed || ui->ended);
    if (!visible) return;

    ui_shade(v, 0, 0, W, TOP + 4);
    if (ui->failed) {
        ui_text(v, 8, 6, W - 8, "Не удалось запустить видео", 14, UI_TEXT);
    } else if (overlay && overlay->title) {
        ui_text(v, 8, 6, W - 8, overlay->title, 14, UI_TEXT);
    }

    /* Minimal player HUD: the timeline is proportional to media time. */
    ui_shade(v, 0, H - 36, W, 36);
    ui_text(v, 8, H - 32, W - 8,
            button_ok == PSP_CTRL_CROSS
                ? "КРЕСТ — пауза   ←/→ — 10 сек   КРУГ — назад"
                : "КРУГ — пауза   ←/→ — 10 сек   КРЕСТ — назад", 12, UI_TEXT);
    unsigned current_sec = (unsigned) (ui->current_time_us / 1000000u);
    unsigned total_sec = (unsigned) (ui->duration_us / 1000000u);
    char clock[32];
    snprintf(clock, sizeof(clock), "%u:%02u / %u:%02u",
             current_sec / 60u, current_sec % 60u,
             total_sec / 60u, total_sec % 60u);
    ui_text(v, W - 112, H - 48, W - 8, clock, 10, UI_TEXT);
    int left = 12, width = W - 24, y = H - 10;
    ui_fill(v, left, y, width, 4, UI_RGB(105, 105, 105));
    if (ui->duration_us > 0) {
        uint64_t current = ui->current_time_us;
        if (current > ui->duration_us) current = ui->duration_us;
        int filled = (int) ((current * (uint64_t) width) / ui->duration_us);
        if (filled > 0) ui_fill(v, left, y, filled, 4, UI_ACCENT);
        int knob = left + filled;
        ui_fill(v, knob - 2, y - 2, 4, 8, UI_TEXT);
    }
}

static void play_video(const RvVkVideo *video)
{
    char stream_url[RV_VK_URL_CAPACITY] = {0};
    char error[160] = {0};
    komi_result("play selected id=%s title-bytes=%u heap-free=%u",
                video->video_id, (unsigned) strlen(video->title), komi_heap_free());
    draw_notice("Получаем поток Rutube…", video->title);
    komi_result("play options request begin");
    if (!rv_vk_get_stream(&komi.budget, video->video_id, stream_url,
                          sizeof(stream_url), error, sizeof(error))) {
        komi_result("play options FAILED error=%s heap-free=%u",
                    error[0] ? error : "unknown", komi_heap_free());
        message(error[0] ? error : "Не удалось получить поток Rutube");
        draw_notice("Видео недоступно", notice);
        sceKernelDelayThread(1800000);
        return;
    }
    komi_result("play options ready url-bytes=%u heap-free=%u",
                (unsigned) strlen(stream_url), komi_heap_free());
    draw_notice("Открываем видео…", video->title);
    komi_result("play media open begin");
    bool accepted = psp_media_open_page_source(
        &komi.media, stream_url, "https://rutube.ru/",
        ++generation, 1, TILEFINCH_REQUEST_MODE_NO_CORS,
        TILEFINCH_CREDENTIALS_OMIT, true, true);
    komi_result("play media open accepted=%d", accepted ? 1 : 0);
    if (!accepted) {
        message("Плеер не смог открыть поток Rutube");
        draw_notice("Не удалось открыть видео", notice);
        sceKernelDelayThread(1800000);
        return;
    }
    PlayerOverlay overlay = { video->title, komi_now_us() + UINT64_C(4000000) };
    KomiPlayback playback = {0};
    previous_buttons = ~0u;
    for (;;) {
        input_update();
        if (pressed_buttons) overlay.controls_until_us = komi_now_us() + UINT64_C(3000000);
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
        komi_progress(komi.media.ui.playing ? "rutube-playing" : "rutube-opening");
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
        if (!osk_input("Поиск видео Rutube", "", query, sizeof(query)) || !query[0])
            return false;
        if (!load_search(query)) {
            draw_notice("Ошибка поиска", notice);
            sceKernelDelayThread(1800000);
            continue;
        }

        komi_result("search list enter results=%u heap-free=%u",
                    (unsigned) results.count, komi_heap_free());
        size_t selected = 0;
        bool first_draw = true;
        previous_buttons = ~0u;
        bool another_search = false;
        for (;;) {
            if (first_draw) komi_result("search list first draw begin");
            draw_list(selected);
            if (first_draw) {
                komi_result("search list first draw done heap-free=%u", komi_heap_free());
                first_draw = false;
            }
            input_update();
            if (pressed_buttons) komi_result("search list buttons=0x%08x selected=%u",
                                             (unsigned) pressed_buttons, (unsigned) selected);
            if (hit(button_back)) return true;
            if (hit(PSP_CTRL_UP) && selected > 0) selected--;
            if (hit(PSP_CTRL_DOWN) && selected + 1 < results.count) selected++;
            if (hit(PSP_CTRL_START)) {
                another_search = true;
                break;
            }
            if (hit(button_ok) && results.count) {
                komi_result("search list open selected=%u", (unsigned) selected);
                play_video(&results.videos[selected]);
            }
            komi_progress("rutube-list");
            sceDisplayWaitVblankStart();
        }
        if (!another_search) return true;
    }
}

int main(int argc, char **argv)
{
    komi_log_open(argc > 0 ? argv[0] : NULL, "rvideo.txt");
    komi_result("stage boot: platform init begin heap-used=%u", komi_heap_used());
    komi_platform_init(false);
    komi_result("stage boot: platform init done heap-used=%u", komi_heap_used());
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    int accept = 0;
    if (sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_BUTTON_SWAP, &accept) >= 0
        && accept == 1) {
        button_ok = PSP_CTRL_CROSS;
        button_back = PSP_CTRL_CIRCLE;
    }
    budget_init(&ui_budget, 4u * 1024u * 1024u);
    char path[256];
    komi_sibling_path(path, sizeof(path), "fonts/TilefinchSans-Regular.ttf");
    (void) ui_init(&ui_budget, path);
    draw_notice("Подключаемся к Wi-Fi…", NULL);
    komi_result("stage boot: services init begin");
    bool services_ok = komi_services_init();
    komi_result("stage boot: services init %s heap-used=%u heap-free=%u",
                services_ok ? "done" : "failed", komi_heap_used(), komi_heap_free());
    if (!services_ok) {
        draw_notice("Нет подключения к Wi-Fi", "Проверьте сохранённую сеть 2.4 ГГц");
        sceKernelDelayThread(3500000);
        komi_log_close("offline");
        sceKernelExitGame();
        return 0;
    }
    komi_set_watchdog_seconds(90);
    for (;;) {
        draw_notice("RVideo — Rutube", button_ok == PSP_CTRL_CROSS ? "КРЕСТ — поиск   START — выход" : "КРУГ — поиск   START — выход");
        input_update();
        if (hit(PSP_CTRL_START)) break;
        if (hit(button_ok) || hit(PSP_CTRL_TRIANGLE)) (void) search_dialog();
        komi_progress("home");
        sceDisplayWaitVblankStart();
    }
    psp_media_close(&komi.media);
    komi_log_close("normal");
    sceKernelExitGame();
    return 0;
}
