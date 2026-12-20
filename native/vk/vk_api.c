#include "vk_api.h"
#include <stdio.h>
#include <string.h>

static int append_encoded(char *out,size_t cap,size_t *used,const unsigned char *src){
 static const char hex[]="0123456789ABCDEF";
 for(;*src;++src){unsigned char c=*src;int safe=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~';size_t need=safe?1u:3u;if(*used+need+1u>cap)return 0;if(safe)out[(*used)++]=(char)c;else{out[(*used)++]='%';out[(*used)++]=hex[c>>4];out[(*used)++]=hex[c&15u];}}
 out[*used]=0;return 1;
}
int rv_vk_build_search_url(const char *query,const char *unused,char *url,size_t cap){
 static const char prefix[]="https://rutube.ru/api/search/video/?query=";
 static const char suffix[]="&page=1&limit=20";
 size_t used=0;(void)unused;
 if(!query||!url||!cap||!query[0])return 0;url[0]=0;
 if(sizeof(prefix)-1>=cap)return 0;memcpy(url,prefix,sizeof(prefix)-1);used=sizeof(prefix)-1;
 if(!append_encoded(url,cap,&used,(const unsigned char*)query))return 0;
 if(used+sizeof(suffix)>cap)return 0;memcpy(url+used,suffix,sizeof(suffix));return 1;
}

int rv_vk_build_options_url(const char *id,char *url,size_t cap){
 static const char prefix[]="https://rutube.ru/api/play/options/";
 static const char suffix[]="/?format=json&no_404=true&referer=https%3A%2F%2Frutube.ru&pver=v2";
 if(!id||!id[0]||!url||cap<sizeof(prefix)+sizeof(suffix))return 0;
 size_t n=strlen(id);if(n>40||sizeof(prefix)+n+sizeof(suffix)-1>cap)return 0;
 for(size_t i=0;i<n;i++){char c=id[i];if(!((c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='-'))return 0;}
 memcpy(url,prefix,sizeof(prefix)-1);memcpy(url+sizeof(prefix)-1,id,n);
 memcpy(url+sizeof(prefix)-1+n,suffix,sizeof(suffix));return 1;
}
