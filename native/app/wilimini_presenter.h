#ifndef RV_WILIMINI_PRESENTER_H
#define RV_WILIMINI_PRESENTER_H

#include <stdbool.h>
#include "psp_video.h"
#include "tilefinch/psp_display.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Initializes the WiliMini GE presenter for the shared RVideo display.
 * The returned presenter remains valid for the lifetime of the app. */
bool rv_wilimini_presenter_init(PspDisplay *display,
                                PspVideoPresenter *presenter);
/* Leaves the fullscreen-video surface and restores the page RGB565 scanout. */
void rv_wilimini_presenter_close(void);

#ifdef __cplusplus
}
#endif

#endif
