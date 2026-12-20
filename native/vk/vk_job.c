#include "vk_job.h"
#include "komi_runtime.h"
#include "vk_api.h"
#include "tilefinch/fetch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct RvVkSearchJob { Budget *budget; FetchScheduler *scheduler; FetchResult *response; uint64_t request_id; };
RvVkSearchJob *rv_vk_search_begin(Budget*b,const char*q,const char*unused,char*err,size_t cap){
 if(err&&cap)err[0]=0;if(!b)return NULL;char url[RV_VK_URL_CAPACITY];
 if(!rv_vk_build_search_url(q,unused,url,sizeof url)){if(err&&cap)snprintf(err,cap,"пустой или слишком длинный запрос");return NULL;}
 RvVkSearchJob*j=calloc(1,sizeof(*j));if(!j){if(err&&cap)snprintf(err,cap,"не хватает памяти");return NULL;}
 j->budget=b;j->scheduler=fetch_scheduler_create(b,1,768u*1024u);
 if(!j->scheduler){if(err&&cap)snprintf(err,cap,"не удалось создать сетевой запрос");free(j);return NULL;}
 (void)fetch_scheduler_enable_background_transport(j->scheduler,true);j->response=fetch_result_create(b);
 if(!j->response){if(err&&cap)snprintf(err,cap,"не хватает памяти");fetch_scheduler_destroy(j->scheduler);free(j);return NULL;}
 j->request_id=fetch_scheduler_enqueue(j->scheduler,url,NULL,512u*1024u,30000);memset(url,0,sizeof(url));
 if(!j->request_id){if(err&&cap)snprintf(err,cap,"не удалось запустить запрос: %.100s",fetch_scheduler_last_error(j->scheduler));komi_result("search enqueue FAILED error=%s",fetch_scheduler_last_error(j->scheduler));fetch_result_destroy(j->response);fetch_scheduler_destroy(j->scheduler);free(j);return NULL;}komi_result("search enqueue OK request=%llu",(unsigned long long)j->request_id);return j;
}
RvVkStatus rv_vk_search_pump(RvVkSearchJob*j,RvVkSearchResult*out,char*err,size_t cap){
 if(err&&cap)err[0]=0;if(!j||!out)return RV_VK_FAILED;(void)fetch_scheduler_pump(j->scheduler,1,0);
 bool success=false;if(!fetch_scheduler_take(j->scheduler,j->request_id,&success,j->response))return RV_VK_PENDING;
 if(!success||j->response->status_code<200||j->response->status_code>=300||!j->response->data){komi_result("search HTTP FAILED success=%d status=%ld bytes=%u error=%s",success?1:0,j->response->status_code,(unsigned)j->response->length,j->response->error);if(err&&cap)snprintf(err,cap,"Rutube HTTPS: HTTP %ld %.100s",j->response->status_code,j->response->error);return RV_VK_FAILED;}
 komi_result("search HTTP OK status=%ld bytes=%u",j->response->status_code,(unsigned)j->response->length);
 if(!rv_vk_parse_search_json(j->response->data,j->response->length,out)){komi_result("search JSON parse FAILED bytes=%u",(unsigned)j->response->length);if(err&&cap)snprintf(err,cap,"Rutube вернул некорректный JSON");return RV_VK_FAILED;}
 komi_result("search JSON parsed count=%u api-error=%d",(unsigned)out->count,out->api_error_code);
 if(out->api_error_code){if(err&&cap)snprintf(err,cap,"ошибка Rutube: %.100s",out->api_error);return RV_VK_FAILED;}return RV_VK_DONE;
}
void rv_vk_search_end(RvVkSearchJob*j){if(!j)return;if(j->scheduler&&j->request_id){(void)fetch_scheduler_cancel(j->scheduler,j->request_id,"search closed");(void)fetch_scheduler_discard(j->scheduler,j->request_id);}if(j->response)fetch_result_destroy(j->response);if(j->scheduler)fetch_scheduler_destroy(j->scheduler);free(j);}
