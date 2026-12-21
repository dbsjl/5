#include "vk_token.h"
#include <stdio.h>
#include <string.h>
int rv_vk_load_token_file(const char *path,char *token,size_t cap){
 if(!path||!token||cap<2)return 0;token[0]=0;
 FILE*f=fopen(path,"rb");if(!f)return 0;
 size_t n=fread(token,1,cap,f);int extra=fgetc(f);fclose(f);
 if(extra!=EOF||n==0||n>=cap){token[0]=0;return 0;}
 while(n&&(token[n-1]=='\r'||token[n-1]=='\n'||token[n-1]==' '||token[n-1]=='\t'))n--;
 size_t start=0;while(start<n&&(token[start]==' '||token[start]=='\t'))start++;
 if(start)memmove(token,token+start,n-start);
 n-=start;token[n]=0;
 if(!n){token[0]=0;return 0;}
 for(size_t i=0;i<n;i++)if(token[i]<=0x20||token[i]==0x7f){token[0]=0;return 0;}
 return 1;
}
