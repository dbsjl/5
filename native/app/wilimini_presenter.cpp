#include "wilimini_presenter.h"

#include "ge_yuv_renderer.hpp"

#include <cstdint>
#include <cstring>
#include <new>
#include <pspgu.h>
#include <pspge.h>
#include <pspkernel.h>

namespace {
constexpr unsigned kListWords = 4096;
constexpr unsigned kStride = PSP_DISPLAY_STRIDE;
constexpr uintptr_t kPhysicalMask = 0x1fffffffu;
constexpr uintptr_t kUncachedBit = 0x40000000u;

alignas(64) unsigned int g_list[kListWords];
alignas(pspapp::GeYuvRenderer) unsigned char g_renderer_storage[sizeof(pspapp::GeYuvRenderer)];
pspapp::GeYuvRenderer *g_renderer;
PspDisplay *g_display;
bool g_gu_ready;

void update_settings(void *, PspVideoSettings *)
{
    /* RVideo's first integration exposes decoder defaults; the native
       settings overlay will be connected separately. */
}

int present_frame(void *, const void *pixels, PspVideoPixelFormat format,
                  const PspVideoStatus *)
{
    if (pixels == nullptr) return 0; /* No retained decoder slot is safe here. */
    if (format != PSP_VIDEO_PIXEL_FORMAT_YUV420P || g_display == nullptr)
        return -1;

    const auto *frame = static_cast<const PspVideoYuvFrame *>(pixels);
    if (!psp_display_video_active(g_display)
        && !psp_display_video_begin(g_display))
        return -1;

    uint32_t *destination = psp_display_video_back_buffer(g_display);
    void *edram = sceGeEdramGetAddr();
    if (destination == nullptr || edram == nullptr) return -1;

    const uintptr_t base = reinterpret_cast<uintptr_t>(edram) & kPhysicalMask;
    const uintptr_t target =
        reinterpret_cast<uintptr_t>(destination) & kPhysicalMask;
    if (target < base || target - base >= PSP_DISPLAY_EDRAM_BYTES)
        return -1;
    const uintptr_t offset = target - base;

    const size_t surfaceBytes =
        static_cast<size_t>(kStride) * PSP_DISPLAY_SCREEN_HEIGHT * sizeof(uint32_t);
    /* Retire dirty CPU lines before GE ownership, and invalidate after the
       synchronous GE completion before the display service scans the buffer. */
    sceKernelDcacheWritebackInvalidateRange(destination,
                                             static_cast<unsigned>(surfaceBytes));
    sceGuStart(GU_DIRECT,
               reinterpret_cast<void *>(reinterpret_cast<uintptr_t>(g_list)
                                         | kUncachedBit));
    sceGuDrawBufferList(GU_PSM_8888, reinterpret_cast<void *>(offset), kStride);
    sceGuOffset(2048u - PSP_DISPLAY_SCREEN_WIDTH / 2u,
                2048u - PSP_DISPLAY_SCREEN_HEIGHT / 2u);
    sceGuViewport(2048, 2048, PSP_DISPLAY_SCREEN_WIDTH,
                  PSP_DISPLAY_SCREEN_HEIGHT);
    sceGuScissor(0, 0, PSP_DISPLAY_SCREEN_WIDTH, PSP_DISPLAY_SCREEN_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDepthMask(GU_TRUE);
    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_DITHER);
    sceGuShadeModel(GU_FLAT);

    g_renderer->draw(*frame, PSP_DISPLAY_SCREEN_WIDTH,
                    PSP_DISPLAY_SCREEN_HEIGHT, 270, 480, 270);

    const int finished = sceGuFinish();
    const int synced = sceGuSync(GU_SYNC_FINISH, GU_SYNC_WAIT);
    sceKernelDcacheInvalidateRange(destination,
                                   static_cast<unsigned>(surfaceBytes));
    if (finished < 0 || synced < 0) return -1;
    return psp_display_publish(g_display) ? 0 : -1;
}
} // namespace

extern "C" bool rv_wilimini_presenter_init(PspDisplay *display,
                                            PspVideoPresenter *presenter)
{
    if (display == nullptr || presenter == nullptr) return false;
    if (!g_gu_ready) {
        if (sceGuInit() < 0) return false;
        g_gu_ready = true;
    }
    if (g_renderer == nullptr)
        g_renderer = new (g_renderer_storage) pspapp::GeYuvRenderer();
    g_display = display;
    presenter->opaque = nullptr;
    presenter->present = present_frame;
    presenter->update_settings = update_settings;
    return true;
}

extern "C" void rv_wilimini_presenter_close(void)
{
    if (g_display != nullptr)
        (void) psp_display_video_end(g_display);
    g_display = nullptr;
}
