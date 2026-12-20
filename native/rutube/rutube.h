#ifndef RV_RUTUBE_H
#define RV_RUTUBE_H
#include "tilefinch/budget.h"
#include <stddef.h>
#define RV_RUTUBE_MAX_RESULTS 20
#define RV_RUTUBE_TITLE_CAPACITY 192
#define RV_RUTUBE_ID_CAPACITY 40
#define RV_RUTUBE_URL_CAPACITY 1024
typedef struct {
    char id[RV_RUTUBE_ID_CAPACITY];
    char title[RV_RUTUBE_TITLE_CAPACITY];
    unsigned duration;
    char hls_url[RV_RUTUBE_URL_CAPACITY];
} RvRutubeVideo;
typedef struct {
    RvRutubeVideo videos[RV_RUTUBE_MAX_RESULTS];
    size_t count;
} RvRutubeSearchResult;
int rv_rutube_search(Budget *budget, const char *query,
                     RvRutubeSearchResult *out,
                     char *error, size_t error_size);
int rv_rutube_resolve(Budget *budget, const char *video_id,
                      char *hls_url, size_t hls_url_size,
                      char *error, size_t error_size);
#endif
