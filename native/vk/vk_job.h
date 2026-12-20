#ifndef RV_VK_JOB_H
#define RV_VK_JOB_H
#include "tilefinch/budget.h"
#include "vk_json.h"
#include <stddef.h>
typedef struct RvVkSearchJob RvVkSearchJob;
typedef enum { RV_VK_PENDING=0,RV_VK_DONE,RV_VK_FAILED } RvVkStatus;
RvVkSearchJob *rv_vk_search_begin(Budget *budget,const char *query,const char *unused,char *error,size_t error_size);
RvVkStatus rv_vk_search_pump(RvVkSearchJob *job,RvVkSearchResult *result,char *error,size_t error_size);
void rv_vk_search_end(RvVkSearchJob *job);
#endif
