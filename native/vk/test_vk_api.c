#include "vk_api.h"
#include <string.h>
int main(void){
 char url[RV_VK_URL_CAPACITY];
 if(!rv_vk_build_search_url("кот & dog",NULL,url,sizeof url))return 1;
 if(strstr(url,"https://rutube.ru/api/search/video/?query=")==0)return 2;
 if(strstr(url,"%D0%BA%D0%BE%D1%82%20%26%20dog")==0)return 3;
 if(strstr(url,"&page=1&limit=20")==0)return 4;
 if(rv_vk_build_search_url("",NULL,url,sizeof url))return 5;
 if(rv_vk_build_search_url("x",NULL,url,8))return 6;
 /* Search returns canonical 32-character Rutube IDs. The full options URL
    must fit; this was previously rejected by rv_vk_get_stream's 128-byte
    stack buffer before the HTTP request could start. */
 if(!rv_vk_build_options_url("0123456789abcdef0123456789abcdef",url,sizeof url))return 7;
 if(strstr(url,"/api/play/options/0123456789abcdef0123456789abcdef/?") == 0)return 8;
 if(strlen(url) >= sizeof url)return 9;
 return 0;
}
