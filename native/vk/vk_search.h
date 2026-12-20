#ifndef RV_VK_SEARCH_H
#define RV_VK_SEARCH_H
#include "vk_json.h"
#include <stddef.h>
/* Performs one direct HTTPS VK API request using Tilefinch transport.
 * Returns 1 on transport + JSON success (API errors are in result), 0 on
 * network/HTTP/JSON failure. Never logs the URL or access token. */
int rv_vk_search(Budget *budget, const char *query, const char *token,
                 RvVkSearchResult *result, char *error, size_t error_size);
#endif
