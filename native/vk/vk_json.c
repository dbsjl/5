#include "vk_json.h"
#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
typedef struct { int type,parent; size_t start,end; } Tok;
enum { OBJ=1, ARR, STR, PRIM };
/* Rutube search responses contain many nested fields per result. */
#define JSON_TOKEN_CAPACITY 8192
static Tok tok[JSON_TOKEN_CAPACITY]; static int count, at;
static void skipws(const char*s,size_t n){while(at<(int)n&&isspace((unsigned char)s[at]))at++;}
static int value(const char*s,size_t n,int parent);
static int string(const char*s,size_t n,int parent){int k=++count;if(k>=JSON_TOKEN_CAPACITY)return -1;tok[k]=(Tok){STR,parent,(size_t)++at,0};while(at<(int)n){char ch=s[at++];if(ch=='"'){tok[k].end=(size_t)at-1;return k;}if(ch=='\\'){if(at>=(int)n)return -1;if(s[at]=='u'){if(at+4>=(int)n)return -1;at+=5;}else at++;}}return -1;}
static int value(const char*s,size_t n,int p){skipws(s,n);if(at>=(int)n)return -1;if(s[at]=='"')return string(s,n,p);int k=++count;if(k>=JSON_TOKEN_CAPACITY)return -1;if(s[at]=='{'||s[at]=='['){char close=s[at]=='{'?'}':']';tok[k]=(Tok){s[at]=='{'?OBJ:ARR,p,(size_t)at++,0};skipws(s,n);while(at<(int)n&&s[at]!=close){if(tok[k].type==OBJ){if(s[at]!='"'||string(s,n,k)<0)return -1;skipws(s,n);if(at>=(int)n||s[at++]!=':')return -1;}if(value(s,n,k)<0)return -1;skipws(s,n);if(at<(int)n&&s[at]==','){at++;skipws(s,n);continue;}break;}if(at>=(int)n||s[at++]!=close)return -1;tok[k].end=(size_t)at;return k;}tok[k]=(Tok){PRIM,p,(size_t)at,0};while(at<(int)n&&s[at]!=','&&s[at]!=']'&&s[at]!='}'&&!isspace((unsigned char)s[at]))at++;tok[k].end=(size_t)at;return tok[k].end>tok[k].start?k:-1;}
static int keyeq(const char*s,int k,const char*v){return k>0&&tok[k].type==STR&&strlen(v)==tok[k].end-tok[k].start&&!memcmp(s+tok[k].start,v,tok[k].end-tok[k].start);}
static int get(const char*s,int obj,const char*name){if(obj<1||tok[obj].type!=OBJ)return -1;for(int i=1;i<count;i++)if(tok[i].parent==obj&&keyeq(s,i,name))return i+1;return -1;}
static long num(const char*s,int k){return k>0?strtol(s+tok[k].start,0,10):0;}
static void decode(const char*s,int k,char*out,size_t cap){size_t w=0;if(!cap)return;out[0]=0;if(k<1||tok[k].type!=STR)return;for(size_t p=tok[k].start;p<tok[k].end&&w+1<cap;p++){unsigned char ch=s[p];if(ch=='\\'&&p+1<tok[k].end){ch=s[++p];if(ch=='u'&&p+4<tok[k].end){unsigned cp=0;for(int z=0;z<4;z++){unsigned char q=s[++p];cp=(cp<<4)|(q>='0'&&q<='9'?q-'0':q>='a'&&q<='f'?q-'a'+10:q>='A'&&q<='F'?q-'A'+10:0);}if(cp<0x80)out[w++]=(char)cp;else if(cp<0x800&&w+2<cap){out[w++]=(char)(0xc0|(cp>>6));out[w++]=(char)(0x80|(cp&63));}else if(w+3<cap){out[w++]=(char)(0xe0|(cp>>12));out[w++]=(char)(0x80|((cp>>6)&63));out[w++]=(char)(0x80|(cp&63));}continue;}if(ch=='n'||ch=='r'||ch=='t')ch=' ';}out[w++]=(char)ch;}out[w]=0;}
int rv_vk_parse_search_json(const char*s,size_t n,RvVkSearchResult*out){
 if(!s||!out||!n)return 0;memset(out,0,sizeof(*out));count=0;at=0;int root=value(s,n,0);skipws(s,n);if(root<0||at!=(int)n||tok[root].type!=OBJ)return 0;
 int items=get(s,root,"results");if(items<0)items=get(s,root,"items");if(items<0||tok[items].type!=ARR){int detail=get(s,root,"detail");decode(s,detail,out->api_error,sizeof(out->api_error));return detail>0;}
 for(int i=1;i<=count&&out->count<RV_VK_MAX_RESULTS;i++)if(tok[i].parent==items&&tok[i].type==OBJ){RvVkVideo*v=&out->videos[out->count];int obj=get(s,i,"object");if(obj<0||tok[obj].type!=OBJ)obj=i;/* Rutube search items wrap the canonical video object in `object`.\n       Its `id` is the canonical playback ID; `video_id` may be a\n       secondary/provider identifier, so only use it as a fallback. */\n int id=get(s,obj,"id");if(id<0)id=get(s,obj,"video_id");if(id<0)id=get(s,i,"id");if(id<0)id=get(s,i,"video_id");if(id<0)id=get(s,obj,"code");if(id>0&&tok[id].type==STR)decode(s,id,v->video_id,sizeof(v->video_id));else if(id>0)snprintf(v->video_id,sizeof(v->video_id),"%ld",num(s,id));int title=get(s,obj,"title");if(title<0)title=get(s,i,"title");decode(s,title,v->title,sizeof(v->title));int duration=get(s,obj,"duration");if(duration<0)duration=get(s,i,"duration");v->duration=(unsigned)num(s,duration);if(v->video_id[0])out->count++;}
 return 1;
}

int rv_vk_parse_play_options_json(const char*s,size_t n,char*out,size_t cap){
 if(!s||!out||!cap||!n)return 0;out[0]=0;count=0;at=0;int root=value(s,n,0);skipws(s,n);if(root<0||at!=(int)n||tok[root].type!=OBJ)return 0;
 int bal=get(s,root,"video_balancer");if(bal<0||tok[bal].type!=OBJ)return 0;
 /* Tilefinch consumes HLS playlists. Prefer Rutube's explicit m3u8
    variant instead of accidentally selecting the JSON balancer or HDS URL. */
 int m3u8=get(s,bal,"m3u8");
 if(m3u8>0&&tok[m3u8].type==STR){
  decode(s,m3u8,out,cap);
  if(strncmp(out,"https://",8)==0||strncmp(out,"http://",7)==0)return 1;
  out[0]=0;
 }
 return 0;
}
