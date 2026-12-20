#ifndef RV_VK_JOB_H
#define RV_VK_JOB_H
#include "tilefinch/budget.h"
#include "vk_json.h"
#include <stddef.h>
typedef struct RvVkSearchJob RvVkSearchJob;
typedef enum { RV_VK_PENDING=0, RV_VK_DONE, RV_VK_FAILED } RvVkStatus;
/* Starts a cooperative PSP search. token is copied into a bounded URL owned
 * by the job; never log that URL or expose it in diagnostics. */
RvVkSearchJob *rv_vk_search_begin(Budget *budget,const char *query,
                                  const char *token,char *error,size_t error_size);
/* Advance one scheduler slice. On DONE, result is filled. */
RvVkStatus rv_vk_search_pump(RvVkSearchJob *job,RvVkSearchResult *result,
                             char *error,size_t error_size);
void rv_vk_search_end(RvVkSearchJob *job);
#endif
