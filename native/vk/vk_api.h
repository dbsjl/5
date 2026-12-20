#ifndef RV_VK_API_H
#define RV_VK_API_H
#include <stddef.h>
#define RV_VK_URL_CAPACITY 4096
#define RV_VK_RESULTS_PER_PAGE 20
#define RV_VK_API_VERSION "rutube"
int rv_vk_build_search_url(const char *query,const char *unused,char *url,size_t url_size);\nint rv_vk_build_options_url(const char *video_id,char *url,size_t url_size);
#endif
