#include "vk_api.h"
#include <string.h>
int main(void){char url[RV_VK_URL_CAPACITY];if(!rv_vk_build_search_url("кот & dog",NULL,url,sizeof url))return 1;if(strstr(url,"https://rutube.ru/api/search/video/?query=")==0)return 2;if(strstr(url,"%D0%BA%D0%BE%D1%82%20%26%20dog")==0)return 3;if(strstr(url,"&page=1&limit=20")==0)return 4;if(rv_vk_build_search_url("",NULL,url,sizeof url))return 5;if(rv_vk_build_search_url("x",NULL,url,8))return 6;return 0;}
