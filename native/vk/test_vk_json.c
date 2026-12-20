#include "vk_json.h"
#include <string.h>
int main(void){const char*j="{\"results\":[{\"id\":\"0123456789abcdef0123456789abcdef\",\"title\":\"Тест\\u0020видео\",\"duration\":91},{\"id\":\"abcdef0123456789abcdef0123456789\",\"title\":\"Второе видео\",\"duration\":45}]}";RvVkSearchResult r;if(!rv_vk_parse_search_json(j,strlen(j),&r))return 1;if(r.count!=2)return 2;if(strcmp(r.videos[0].video_id,"0123456789abcdef0123456789abcdef"))return 3;if(strcmp(r.videos[0].title,"Тест видео"))return 4;if(r.videos[0].duration!=91)return 5;if(r.videos[1].mp4_url[0])return 6;return 0;}
