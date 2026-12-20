#ifndef RV_VK_SEARCH_H
#define RV_VK_SEARCH_H
#include "tilefinch/budget.h"
#include "vk_json.h"
#include <stddef.h>
int rv_vk_search(Budget *budget,const char *query,const char *unused,RvVkSearchResult *result,char *error,size_t error_size);
int rv_vk_get_stream(Budget *budget,const char *video_id,char *stream_url,size_t stream_url_size,char *error,size_t error_size);
#endif
