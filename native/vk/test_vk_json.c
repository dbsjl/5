#include "vk_json.h"
#include <string.h>
int main(void) {
 const char *j="{\"response\":{\"items\":[{\"id\":12,\"owner_id\":-4,\"title\":\"Тест\\u0020видео\",\"duration\":91,\"files\":{\"mp4_360\":\"https://cdn.example/v.mp4\",\"mp4_480\":\"https://cdn.example/v480.mp4\"}},{\"id\":13,\"title\":\"Без файла\"}]}}";
 RvVkSearchResult r;
 if(!rv_vk_parse_search_json(j,strlen(j),&r))return 1;
 if(r.count!=2||r.videos[0].video_id!=12||r.videos[0].owner_id!=-4)return 2;
 if(strcmp(r.videos[0].title,"Тест видео")!=0)return 3;
 if(r.videos[0].height!=360||strstr(r.videos[0].mp4_url,"v.mp4")==0)return 4;
 if(r.videos[1].mp4_url[0])return 5;
 return 0;
}
