#ifndef RV_VK_JSON_H
#define RV_VK_JSON_H
#include <stddef.h>
#define RV_VK_MAX_RESULTS 20
#define RV_VK_TITLE_CAPACITY 192
#define RV_VK_URL_CAPACITY 1024
typedef struct { char video_id[48]; unsigned duration; char title[RV_VK_TITLE_CAPACITY]; char mp4_url[RV_VK_URL_CAPACITY]; unsigned height; } RvVkVideo;
typedef struct { RvVkVideo videos[RV_VK_MAX_RESULTS]; size_t count; long api_error_code; char api_error[160]; } RvVkSearchResult;
int rv_vk_parse_search_json(const char *json,size_t length,RvVkSearchResult *result);\nint rv_vk_parse_play_options_json(const char *json,size_t length,char *stream_url,size_t stream_url_size);
#endif
