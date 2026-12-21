#ifndef RV_VK_SEARCH_H
#define RV_VK_SEARCH_H
#include "tilefinch/budget.h"
#include "vk_json.h"
#include <stddef.h>
/* Direct HTTPS request via Tilefinch transport. Never logs token or URL. */
int rv_vk_search(Budget *budget, const char *query, const char *token,
                 RvVkSearchResult *result, char *error, size_t error_size);
#endif
