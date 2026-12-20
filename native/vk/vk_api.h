#ifndef RV_VK_API_H
#define RV_VK_API_H

#include <stddef.h>

/* Builds a bounded VK video.search request URL. The caller owns query/token and must keep the token out of logs and Git. Returns 1 on success, 0 for invalid input or insufficient output space. */
#define RV_VK_URL_CAPACITY 4096
#define RV_VK_RESULTS_PER_PAGE 20
#define RV_VK_API_VERSION "5.199"

int rv_vk_build_search_url(const char *query, const char *access_token,
                           char *url, size_t url_size);

#endif
