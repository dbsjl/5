#include "vk_search.h"
#include "vk_api.h"
#include "tilefinch/fetch.h"
#include <stdio.h>
#include <string.h>
int rv_vk_search(Budget *budget,const char *query,const char *token,
                 RvVkSearchResult *out,char *error,size_t error_size){
 if(error&&error_size)error[0]=0;
 if(!budget||!out){if(error&&error_size)snprintf(error,error_size,"invalid arguments");return 0;}
 char url[RV_VK_URL_CAPACITY];
 if(!rv_vk_build_search_url(query,token,url,sizeof url)){if(error&&error_size)snprintf(error,error_size,"search query/token too long or empty");return 0;}
 FetchResult *response=fetch_result_create(budget);
 if(!response){if(error&&error_size)snprintf(error,error_size,"not enough memory");return 0;}
 int ok=fetch_url(budget,url,512u*1024u,30000,response);
 /* Do not print or copy url: it contains the private user access token. */
 if(!ok||response->status_code<200||response->status_code>=300||!response->data){
  if(error&&error_size)snprintf(error,error_size,"Rutube request failed (HTTP %ld): %.120s",response->status_code,response->error);
  fetch_result_destroy(response);return 0;
 }
 ok=rv_vk_parse_search_json(response->data,response->length,out);
 if(!ok&&error&&error_size)snprintf(error,error_size,"Rutube вернул некорректный или слишком большой JSON");
 fetch_result_destroy(response);
 return ok;
}

int rv_vk_get_stream(Budget *budget,const char *video_id,char *stream_url,size_t stream_size,char *error,size_t error_size){
 if(error&&error_size)error[0]=0;if(stream_url&&stream_size)stream_url[0]=0;
 if(!budget||!video_id||!stream_url||!stream_size){if(error&&error_size)snprintf(error,error_size,"invalid Rutube playback arguments");return 0;}
 char url[128];if(!rv_vk_build_options_url(video_id,url,sizeof url)){if(error&&error_size)snprintf(error,error_size,"invalid Rutube video id");return 0;}
 FetchResult*r=fetch_result_create(budget);if(!r){if(error&&error_size)snprintf(error,error_size,"not enough memory");return 0;}
 int ok=fetch_url(budget,url,256u*1024u,30000,r);memset(url,0,sizeof url);
 if(!ok||r->status_code<200||r->status_code>=300||!r->data){if(error&&error_size)snprintf(error,error_size,"Rutube playback options: HTTP %ld",r->status_code);fetch_result_destroy(r);return 0;}
 ok=rv_vk_parse_play_options_json(r->data,r->length,stream_url,stream_size);fetch_result_destroy(r);
 if(!ok&&error&&error_size)snprintf(error,error_size,"Rutube did not return a playable stream");return ok;
}
