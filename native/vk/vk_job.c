#include "vk_job.h"
#include "vk_api.h"
#include "tilefinch/fetch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct RvVkSearchJob { Budget *budget; FetchScheduler *scheduler; FetchResult *response; uint64_t request_id; };
RvVkSearchJob *rv_vk_search_begin(Budget*b,const char*q,const char*t,char*err,size_t cap){
 if(err&&cap)err[0]=0;if(!b)return NULL;
 char url[RV_VK_URL_CAPACITY];if(!rv_vk_build_search_url(q,t,url,sizeof url)){if(err&&cap)snprintf(err,cap,"query or token is empty/too long");return NULL;}
 RvVkSearchJob*j=calloc(1,sizeof(*j));if(!j){if(err&&cap)snprintf(err,cap,"out of memory");return NULL;}
 j->budget=b;j->scheduler=fetch_scheduler_create(b,1,768u*1024u);
 if(!j->scheduler){if(err&&cap)snprintf(err,cap,"cannot create VK request scheduler");free(j);return NULL;}
 (void)fetch_scheduler_enable_background_transport(j->scheduler,true);
 j->response=fetch_result_create(b);
 if(!j->response){if(err&&cap)snprintf(err,cap,"not enough memory");fetch_scheduler_destroy(j->scheduler);free(j);return NULL;}
 j->request_id=fetch_scheduler_enqueue(j->scheduler,url,NULL,512u*1024u,30000);
 memset(url,0,sizeof(url));
 if(!j->request_id){if(err&&cap)snprintf(err,cap,"cannot queue VK request: %.100s",fetch_scheduler_last_error(j->scheduler));fetch_result_destroy(j->response);fetch_scheduler_destroy(j->scheduler);free(j);return NULL;}
 return j;
}
RvVkStatus rv_vk_search_pump(RvVkSearchJob*j,RvVkSearchResult*out,char*err,size_t cap){
 if(err&&cap)err[0]=0;if(!j||!out)return RV_VK_FAILED;
 (void)fetch_scheduler_pump(j->scheduler,1,0);
 bool success=false;if(!fetch_scheduler_take(j->scheduler,j->request_id,&success,j->response))return RV_VK_PENDING;
 if(!success||j->response->status_code<200||j->response->status_code>=300||!j->response->data){
  if(err&&cap)snprintf(err,cap,"VK HTTPS request failed (HTTP %ld): %.100s",j->response->status_code,j->response->error);
  return RV_VK_FAILED;
 }
 if(!rv_vk_parse_search_json(j->response->data,j->response->length,out)){
  if(err&&cap)snprintf(err,cap,"VK returned malformed or oversized JSON");return RV_VK_FAILED;
 }
 if(out->api_error_code){if(err&&cap)snprintf(err,cap,"VK API error %ld: %.100s",out->api_error_code,out->api_error);return RV_VK_FAILED;}
 return RV_VK_DONE;
}
void rv_vk_search_end(RvVkSearchJob*j){if(!j)return;if(j->scheduler&&j->request_id){(void)fetch_scheduler_cancel(j->scheduler,j->request_id,"VK search closed");(void)fetch_scheduler_discard(j->scheduler,j->request_id);}if(j->response)fetch_result_destroy(j->response);if(j->scheduler)fetch_scheduler_destroy(j->scheduler);free(j);}
