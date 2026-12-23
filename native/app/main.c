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
#include "tilefinch/user_agent.h"
#include "hls_tilefinch_source.h"
#include "hls_byte_source.h"
#include "wilimini_presenter.h"
#include "psp_video.h"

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
static uint32_t previous_buttons;
static uint32_t pressed_buttons;
static uint32_t button_ok = PSP_CTRL_CIRCLE;
static uint32_t button_back = PSP_CTRL_CROSS;
static bool media_transport_ready;

/* WiliMini's profile helper queries the PSP-1000 vs Slim memory model
 * through the optional CFW KU bridge. RVideo targets PSP-3004 (Slim), so
 * provide the known model value without requiring a custom firmware import. */
int kuKernelGetModel(void)
{
    return 1;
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

static RvHlsByteLayout g_hls_layout;
static RvHlsVirtualSource g_hls_virtual_source;
static RvHlsTilefinchSource g_hls_transport_source;
static volatile int g_video_cancel_requested;

typedef struct {
    const PspVideoOptions *options;
    PspVideoResult result;
    int result_code;
    volatile int done;
} RvVideoWorker;

static int rvideo_worker_thread(SceSize args, void *opaque)
{
    (void) args;
    RvVideoWorker *worker = opaque;
    worker->result_code = psp_video_play(worker->options, &worker->result);
    __atomic_store_n(&worker->done, 1, __ATOMIC_RELEASE);
    sceKernelExitThread(0);
    return 0;
}

static void rvideo_source_interrupt(void *opaque, int interrupted)
{
    (void) opaque;
    rv_hls_tilefinch_source_interrupt(&g_hls_transport_source, interrupted);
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
    int64_t duration_ms = 0;
    draw_notice("Получаем видеопоток…", video->title);
    komi_progress("rutube-resolve");
    if (!rv_rutube_resolve(&komi.budget, video->id, hls_url,
                           sizeof(hls_url), error, sizeof(error))) {
        message(error[0] ? error : "Не удалось получить HLS");
        komi_result("rutube resolve failed: %s", notice);
        draw_notice("Видео недоступно", notice);
        sceKernelDelayThread(1800000);
        return;
    }

    char document_url[96];
    snprintf(document_url, sizeof(document_url),
             "https://rutube.ru/video/%s/", video->id);
    komi_result("rutube HLS manifest loading started");
    draw_notice("Подготавливаем HLS…", video->title);
    fetch_background_transport_set_media_priority(true);
    komi_set_watchdog_seconds(300);
    bool hls_ready = rv_hls_tilefinch_open_vod(
            &komi.budget, &komi.session, TILEFINCH_BROWSER_USER_AGENT,
            document_url, hls_url, TILEFINCH_REQUEST_MODE_NO_CORS,
            TILEFINCH_CREDENTIALS_OMIT, &g_hls_layout, &duration_ms,
            error, sizeof(error));
    komi_set_watchdog_seconds(90);
    if (!hls_ready) {
        fetch_background_transport_set_media_priority(false);
        message(error[0] ? error : "Не удалось подготовить HLS");
        komi_result("rutube HLS manifest failed: %s", notice);
        memset(hls_url, 0, sizeof(hls_url));
        draw_notice("HLS недоступен", notice);
        sceKernelDelayThread(1800000);
        return;
    }
    memset(hls_url, 0, sizeof(hls_url));
    komi_result("rutube HLS manifest ready spans=%u bytes=%llu duration-ms=%llu",
                (unsigned) g_hls_layout.count,
                (unsigned long long) g_hls_layout.size,
                (unsigned long long) duration_ms);

    if (!rv_hls_tilefinch_source_init(
            &g_hls_transport_source, &komi.budget, &komi.session,
            TILEFINCH_BROWSER_USER_AGENT, document_url,
            TILEFINCH_REQUEST_MODE_NO_CORS, TILEFINCH_CREDENTIALS_OMIT)) {
        fetch_background_transport_set_media_priority(false);
        draw_notice("Ошибка источника HLS", "Не удалось создать транспорт");
        return;
    }

    RvHlsByteSource resource = {
        .opaque = &g_hls_transport_source,
        .read_resource = rv_hls_tilefinch_source_read_resource,
        .cancel = rv_hls_tilefinch_source_cancel
    };
    if (!rv_hls_virtual_source_init(
            &g_hls_virtual_source, &g_hls_layout, &resource)) {
        fetch_background_transport_set_media_priority(false);
        draw_notice("Ошибка источника HLS", "Некорректная карта сегментов");
        return;
    }

    PspVideoSource source = {
        .opaque = &g_hls_virtual_source,
        .size = rv_hls_virtual_source_size(&g_hls_virtual_source),
        .read_at = rv_hls_virtual_source_read_at,
        .cancel = rv_hls_virtual_source_cancel,
        .interrupt_reads = rvideo_source_interrupt
    };
    PspVideoPresenter presenter = {0};
    if (!rv_wilimini_presenter_init(&komi.display, &presenter)) {
        fetch_background_transport_set_media_priority(false);
        draw_notice("Ошибка видеовывода", "Не удалось запустить GE");
        rv_hls_virtual_source_cancel(&g_hls_virtual_source);
        return;
    }

    g_video_cancel_requested = 0;
    PspVideoOptions options = {
        .log_root = ".",
        .source = &source,
        .start_ms = 0,
        .buffer_frames = 4,
        .skip_nonref_frames = 1,
        .backend = PSP_VIDEO_BACKEND_NATIVE_ME,
        .cancel_button = button_back == PSP_CTRL_CROSS
            ? PSP_VIDEO_CANCEL_CROSS : PSP_VIDEO_CANCEL_CIRCLE,
        .presenter = &presenter,
        .cancel_requested = &g_video_cancel_requested
    };
    RvVideoWorker worker = {
        .options = &options,
        .result = {0},
        .result_code = -1,
        .done = 0
    };

    SceUID thread = sceKernelCreateThread(
        "rvideo-wilimini", rvideo_worker_thread, 32, 256 * 1024,
        PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU, NULL);
    if (thread < 0
        || sceKernelStartThread(thread, sizeof(worker), &worker) < 0) {
        if (thread >= 0) sceKernelDeleteThread(thread);
        rv_hls_virtual_source_cancel(&g_hls_virtual_source);
        rv_wilimini_presenter_close();
        fetch_background_transport_set_media_priority(false);
        draw_notice("Не удалось запустить декодер", "Ошибка PSP-потока");
        return;
    }

    komi_result("rutube WiliMini playback worker started size=%lld",
                (long long) source.size);
    previous_buttons = ~0u;
    while (__atomic_load_n(&worker.done, __ATOMIC_ACQUIRE) == 0) {
        rv_hls_tilefinch_source_pump(&g_hls_transport_source);
        fetch_background_transport_cooperate(sceKernelGetSystemTimeWide());
        input_update();
        if (hit(button_back) || hit(PSP_CTRL_START)) {
            __atomic_store_n(&g_video_cancel_requested, 1, __ATOMIC_RELEASE);
            psp_video_stop();
            rv_hls_virtual_source_cancel(&g_hls_virtual_source);
        }
        komi_progress("rutube-wilimini");
        sceKernelDelayThread(1000);
    }

    (void) sceKernelWaitThreadEnd(thread, NULL);
    (void) sceKernelDeleteThread(thread);
    fetch_background_transport_set_media_priority(false);
    rv_hls_virtual_source_cancel(&g_hls_virtual_source);
    rv_wilimini_presenter_close();
    previous_buttons = ~0u;

    if (worker.result.cancelled || g_video_cancel_requested) {
        komi_result("rutube WiliMini playback cancelled frames=%u position-ms=%lld",
                    worker.result.frames,
                    (long long) worker.result.position_ms);
        draw_notice("Воспроизведение остановлено", video->title);
    } else if (worker.result_code == 0 && worker.result.error == 0) {
        komi_result("rutube WiliMini playback finished frames=%u position-ms=%lld",
                    worker.result.frames,
                    (long long) worker.result.position_ms);
        draw_notice("Воспроизведение завершено", video->title);
    } else {
        const char *stage = psp_video_stage_name(worker.result.error_stage);
        komi_result("rutube WiliMini playback failed rc=%d error=%d stage=%s cleanup=%d",
                    worker.result_code, worker.result.error,
                    stage != NULL ? stage : "unknown",
                    worker.result.cleanup_error);
        draw_notice("Ошибка WiliMini", stage != NULL ? stage : "см. лог");
    }
    sceKernelDelayThread(900000);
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
