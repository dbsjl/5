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
#include "rutube.h"
#include "tilefinch/request_context.h"
#include "tilefinch/psp_media_session.h"
#include "tilefinch/fetch.h"
#include "tilefinch/psp_media_hls.h"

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
static RvRutubeSearchResult results;
static char notice[192];
static uint64_t generation;
static uint32_t previous_buttons;
static uint32_t pressed_buttons;
static uint32_t button_ok = PSP_CTRL_CIRCLE;
static uint32_t button_back = PSP_CTRL_CROSS;
static bool media_transport_ready;
static uint64_t media_report_at_us;
static uint32_t playback_frame_sequence;

static void report_media_progress(void)
{
    uint64_t now_us = sceKernelGetSystemTimeWide();
    if (media_report_at_us != 0 && now_us - media_report_at_us < UINT64_C(500000))
        return;
    media_report_at_us = now_us;

    MediaHlsStats hls = {0};
    MediaBackendStats backend = {0};
    bool have_hls = psp_media_hls_stats(komi.media.hls, &hls);
    bool have_backend = psp_media_backend_stats_snapshot(&komi.media, &backend);
    komi_result(
        "rutube playback tick t=%llu state=%d buffering=%d "
        "hls=%d seg=%zu/%zu bytes=%zu queue=%zu/%zu active=%u "
        "buffered-us=%llu hls-failed=%d "
        "backend=%d submitted-v=%zu submitted-a=%zu decoded-v=%zu "
        "decoded-a=%llu refused-v=%zu presented-us=%llu native=0x%08X",
        (unsigned long long) komi.media.ui.current_time_us,
        (int) komi.media.machine.state,
        komi.media.ui.buffering ? 1 : 0,
        have_hls ? 1 : 0, hls.segments_completed, hls.segments_started,
        hls.bytes_received, hls.queued_samples, hls.queued_bytes,
        hls.active_requests, (unsigned long long) hls.buffered_until_us,
        psp_media_hls_failed(komi.media.hls) ? 1 : 0,
        have_backend ? 1 : 0, backend.submitted_video_packets,
        backend.submitted_audio_packets, backend.decoded_video_frames,
        (unsigned long long) backend.decoded_audio_samples,
        backend.refused_video_packets,
        (unsigned long long) backend.presented_video_us,
        (unsigned) backend.last_native_error);
}

static void input_update(void)
{
    SceCtrlData pad;
    sceCtrlPeekBufferPositive(&pad, 1);
    pressed_buttons = pad.Buttons & ~previous_buttons;
    previous_buttons = pad.Buttons;
}

static bool hit(uint32_t button) { return (pressed_buttons & button) != 0; }

static const char *accept_label(void)
{
    return button_ok == PSP_CTRL_CIRCLE ? "O" : "X";
}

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
        draw_header("RuTube");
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
    draw_header("Поиск RuTube");
    if (results.count == 0)
        ui_text(v, 20, H / 2 - 8, W - 10, "Ничего не найдено", 16, UI_TEXT);
    size_t first = selected > 3 ? selected - 3 : 0;
    for (size_t i = first; i < results.count && i < first + 6; i++) {
        int y = TOP + (int)(i - first) * ROW_H;
        if (i == selected) ui_fill(v, 0, y - 2, W, ROW_H, UI_ROW_SELECTED);
        char duration[24];
        unsigned sec = results.videos[i].duration;
        snprintf(duration, sizeof(duration), "%u:%02u", sec / 60u, sec % 60u);
        ui_text(v, 10, y + 3, W - 58, results.videos[i].title, 16, UI_TEXT);
        ui_text(v, W - 54, y + 3, W - 6, duration, 12, UI_TEXT_MUTED);
        ui_text(v, 12, y + 20, W - 8, "HLS — поток RuTube", 12, UI_TEXT_MUTED);
    }
    ui_fill(v, 0, H - FOOT, W, FOOT, UI_BAR);
    char controls[96];
    snprintf(controls, sizeof(controls), "%s — открыть   %s — назад   START — новый поиск",
             accept_label(), button_ok == PSP_CTRL_CIRCLE ? "X" : "O");
    ui_text(v, 8, H - FOOT + 5, W - 8, controls, 12, UI_TEXT_MUTED);
    frame_end();
}

static bool load_search(const char *query)
{
    char error[192] = {0};
    memset(&results, 0, sizeof(results));
    draw_notice("Ищем видео RuTube…", "Подождите");
    komi_progress("rutube-search");
    if (!rv_rutube_search(&komi.budget, query, &results, error, sizeof(error))) {
        message(error[0] ? error : "Ошибка поиска RuTube");
        komi_result("rutube search failed: %s", notice);
        return false;
    }
    komi_result("rutube search completed: results=%u", (unsigned) results.count);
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
    char controls[96];
    snprintf(controls, sizeof(controls), "%s — пауза   ←/→ — перемотка   %s — назад",
             accept_label(), button_ok == PSP_CTRL_CIRCLE ? "X" : "O");
    ui_text(v, 8, H - FOOT + 5, W - 8, controls, 12, UI_TEXT);
    if (overlay && overlay->title && overlay->title[0]) {
        ui_shade(v, 0, 0, W, TOP);
        ui_text(v, 8, 6, W - 8, overlay->title, 14, UI_TEXT);
    }
}

static void play_video(const RvRutubeVideo *video)
{
    if (!media_transport_ready) {
        draw_notice("Сетевой плеер не запущен", "Перезапустите RVideo");
        sceKernelDelayThread(1800000);
        return;
    }
    char hls_url[RV_RUTUBE_URL_CAPACITY] = {0};
    char error[192] = {0};
    draw_notice("Получаем видеопоток…", video->title);
    komi_progress("rutube-resolve");
    komi_result("rutube resolve started");
    if (!rv_rutube_resolve(&komi.budget, video->id, hls_url,
                           sizeof(hls_url), error, sizeof(error))) {
        message(error[0] ? error : "Не удалось получить HLS");
        komi_result("rutube resolve failed: %s", notice);
        draw_notice("Видео недоступно", notice);
        sceKernelDelayThread(2200000);
        return;
    }
    /*
     * Keep the resolved manifest URL out of the persistent log (RuTube URLs
     * may contain short-lived signatures), but record its shape so failures
     * can be separated into resolver and transport problems.
     */
    size_t hls_length = strlen(hls_url);
    const char *path = strstr(hls_url, "://");
    path = path ? strchr(path + 3, '/') : NULL;
    size_t path_length = path ? strcspn(path, "?#") : 0;
    komi_result("rutube resolve completed url-length=%u path-length=%u https=%d m3u8=%d",
                (unsigned) hls_length, (unsigned) path_length,
                strncmp(hls_url, "https://", 8) == 0 ? 1 : 0,
                strstr(hls_url, ".m3u8") != NULL ? 1 : 0);
    draw_notice("Открываем видео…", video->title);
    char document_url[96];
    snprintf(document_url, sizeof(document_url), "https://rutube.ru/video/%s/", video->id);
    bool accepted = psp_media_open_page_hls(
        &komi.media, hls_url, document_url,
        ++generation, 1, TILEFINCH_REQUEST_MODE_NO_CORS,
        TILEFINCH_CREDENTIALS_OMIT, true, true);
    komi_result("rutube HLS open accepted=%d", accepted ? 1 : 0);
    memset(hls_url, 0, sizeof(hls_url));
    if (!accepted) {
        message("Плеер не принял HLS-поток");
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
        uint64_t frame_started_us = sceKernelGetSystemTimeWide();
        uint32_t frame_sequence = ++playback_frame_sequence;
        /* Leave a durable breadcrumb before entering the native media pump.
           If a PSP firmware/GE/codec call wedges inside komi_playback_frame,
           the last completed-frame log alone cannot identify that boundary. */
        if (frame_sequence == 1 || frame_sequence % 15u == 0u) {
            komi_result("rutube playback frame enter seq=%u state=%d playing=%d buffering=%d",
                        frame_sequence, (int) komi.media.machine.state,
                        komi.media.ui.playing ? 1 : 0,
                        komi.media.ui.buffering ? 1 : 0);
        }
        komi_playback_frame(&playback, player_overlay, &overlay, true);
        uint64_t frame_elapsed_us = sceKernelGetSystemTimeWide() - frame_started_us;
        if (frame_elapsed_us >= UINT64_C(100000)) {
            komi_result("rutube playback frame slow elapsed-us=%llu state=%d buffering=%d",
                        (unsigned long long) frame_elapsed_us,
                        (int) komi.media.machine.state,
                        komi.media.ui.buffering ? 1 : 0);
        }
        report_media_progress();
        komi_progress(komi.media.ui.playing ? "rutube-playing" : "rutube-opening");
        if (komi.media.ui.ended || komi.media.ui.failed) {
            komi_result("playback stopped ended=%d failed=%d",
                        komi.media.ui.ended ? 1 : 0,
                        komi.media.ui.failed ? 1 : 0);
            /* A terminal media state cannot recover in this open session. */
            break;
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
        if (!osk_input("Поиск видео RuTube", "", query, sizeof(query)) || !query[0])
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
            if (hit(PSP_CTRL_START)) { another_search = true; break; }
            if (hit(button_ok) && results.count) play_video(&results.videos[selected]);
            komi_progress("rutube-list");
            sceDisplayWaitVblankStart();
        }
        if (!another_search) return true;
    }
}

int main(int argc, char **argv)
{
    komi_log_open(argc > 0 ? argv[0] : NULL, "rvideo.txt");
    komi_result("boot: RVideo RuTube starting");
    komi_platform_init(false);
    komi_result("boot: platform initialized");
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
    /*
     * Do not terminate the application when Wi-Fi is unavailable at launch.
     * PSP users may need to reconnect a saved access point first; leaving the
     * app alive also makes startup/network failures visible instead of looking
     * like a crash back to the XMB.
     */
    bool services_ready = false;
    draw_notice("Подключаемся к Wi-Fi…", "Подождите");
    services_ready = komi_services_init();
    komi_result("boot: services initialized=%d", services_ready ? 1 : 0);
    if (services_ready) {
        media_transport_ready = fetch_background_transport_initialize(&komi.budget);
        komi_result("boot: background transport initialized=%d available=%d",
                    media_transport_ready ? 1 : 0,
                    fetch_background_transport_available() ? 1 : 0);
    }
    komi_set_watchdog_seconds(90);
    for (;;) {
        if (services_ready) {
            draw_notice("RVideo — RuTube", "O — поиск   START — выход");
        } else {
            char retry[64];
            snprintf(retry, sizeof(retry), "%s — повторить   START — выход",
                     accept_label());
            draw_notice("Нет подключения к Wi-Fi", retry);
        }
        input_update();
        if (hit(PSP_CTRL_START)) break;
        if (hit(button_ok) || hit(PSP_CTRL_TRIANGLE)) {
            if (!services_ready) {
                draw_notice("Подключаемся к Wi-Fi…", "Проверьте сохранённую сеть");
                services_ready = komi_services_init();
                komi_result("network retry initialized=%d",
                            services_ready ? 1 : 0);
            } else {
                (void) search_dialog();
            }
        }
        komi_progress(services_ready ? "home" : "offline");
        sceDisplayWaitVblankStart();
    }
    if (services_ready) psp_media_close(&komi.media);
    komi_result("shutdown: user requested exit");
    komi_log_close("normal");
    sceKernelExitGame();
    return 0;
}
