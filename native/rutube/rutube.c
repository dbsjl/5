#include "rutube.h"
#include "tilefinch/fetch.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define JSON_TOKENS 16384
#define API_LIMIT (1024u * 1024u)
#define JSON_MAX_DEPTH 32
typedef struct { int type, parent; size_t start, end; } JsonTok;
enum { JT_OBJECT=1, JT_ARRAY, JT_STRING, JT_PRIMITIVE };
static JsonTok tokens[JSON_TOKENS];
static int token_count, cursor, parse_depth;

static void ws(const char *s,size_t n){while(cursor<(int)n&&isspace((unsigned char)s[cursor]))cursor++;}
static int parse_value(const char *s,size_t n,int parent);
static int parse_value_inner(const char *s,size_t n,int parent);
static int parse_string(const char *s,size_t n,int parent){
 int k=++token_count;if(k>=JSON_TOKENS)return -1;
 tokens[k]=(JsonTok){JT_STRING,parent,(size_t)++cursor,0};
 while(cursor<(int)n){char c=s[cursor++];if(c=='"'){tokens[k].end=(size_t)cursor-1;return k;}
  if(c=='\\'){if(cursor>=(int)n)return -1;if(s[cursor]=='u'){if(cursor+4>=(int)n)return -1;cursor+=5;}else cursor++;}}
 return -1;
}
static int parse_value(const char*s,size_t n,int parent){
 if (++parse_depth > JSON_MAX_DEPTH) { parse_depth--; return -1; }
 int result = parse_value_inner(s, n, parent);
 parse_depth--;
 return result;
}
static int parse_value_inner(const char*s,size_t n,int parent){
 ws(s,n);if(cursor>=(int)n)return -1;
 if(s[cursor]=='"')return parse_string(s,n,parent);
 int k=++token_count;if(k>=JSON_TOKENS)return -1;
 if(s[cursor]=='{'||s[cursor]=='['){
  char close=s[cursor]=='{'?'}':']';tokens[k]=(JsonTok){s[cursor]=='{'?JT_OBJECT:JT_ARRAY,parent,(size_t)cursor++,0};ws(s,n);
  while(cursor<(int)n&&s[cursor]!=close){
   if(tokens[k].type==JT_OBJECT){if(s[cursor]!='"'||parse_string(s,n,k)<0)return -1;ws(s,n);if(cursor>=(int)n||s[cursor++]!=':')return -1;}
   if(parse_value(s,n,k)<0)return -1;ws(s,n);
   if(cursor<(int)n&&s[cursor]==','){cursor++;ws(s,n);continue;}break;
  }
  if(cursor>=(int)n||s[cursor++]!=close)return -1;tokens[k].end=(size_t)cursor;return k;
 }
 tokens[k]=(JsonTok){JT_PRIMITIVE,parent,(size_t)cursor,0};
 while(cursor<(int)n&&s[cursor]!=','&&s[cursor]!=']'&&s[cursor]!='}'&&!isspace((unsigned char)s[cursor]))cursor++;
 tokens[k].end=(size_t)cursor;return tokens[k].end>tokens[k].start?k:-1;
}
static int key_is(const char*s,int k,const char*name){
 return k>0&&tokens[k].type==JT_STRING&&strlen(name)==tokens[k].end-tokens[k].start
  &&!memcmp(s+tokens[k].start,name,tokens[k].end-tokens[k].start);
}
static int member(const char*s,int obj,const char*name){
 if(obj<1||tokens[obj].type!=JT_OBJECT)return -1;
 for(int i=1;i<token_count;i++)if(tokens[i].parent==obj&&key_is(s,i,name))return i+1;
 return -1;
}
static void decode(const char*s,int k,char*out,size_t cap);
static int contains_m3u8(const char *s){
 if(!s)return 0;
 for(;*s;s++)if((s[0]=='.')&&(s[1]=='m'||s[1]=='M')&&(s[2]=='3')&&(s[3]=='u'||s[3]=='U')&&(s[4]=='8'))return 1;
 return 0;
}
static void find_balancer_hls(const char*s,int obj,char*out,size_t cap){
 if(obj<1||tokens[obj].type!=JT_OBJECT||!cap)return;
 for(int i=1;i<token_count;i++){
  if(tokens[i].parent!=obj||tokens[i].type!=JT_STRING)continue;
  int value=i+1;
  if(value>token_count||tokens[value].type!=JT_STRING)continue;
  char candidate[RV_RUTUBE_URL_CAPACITY];
  decode(s,value,candidate,sizeof(candidate));
  if(contains_m3u8(candidate)){snprintf(out,cap,"%s",candidate);return;}
 }
}
static void decode(const char*s,int k,char*out,size_t cap){
 size_t w=0;if(!cap)return;out[0]=0;if(k<1||tokens[k].type!=JT_STRING)return;
 for(size_t p=tokens[k].start;p<tokens[k].end&&w+1<cap;p++){
  unsigned char c=(unsigned char)s[p];
  if(c=='\\'&&p+1<tokens[k].end){c=(unsigned char)s[++p];
   if(c=='u'&&p+4<tokens[k].end){unsigned cp=0;for(int z=0;z<4;z++){unsigned char q=(unsigned char)s[++p];cp=(cp<<4)|(q>='0'&&q<='9'?q-'0':q>='a'&&q<='f'?q-'a'+10:q>='A'&&q<='F'?q-'A'+10:0);}
    if(cp<0x80)out[w++]=(char)cp;else if(cp<0x800&&w+2<cap){out[w++]=(char)(0xc0|(cp>>6));out[w++]=(char)(0x80|(cp&63));}else if(cp<0x10000&&w+3<cap){out[w++]=(char)(0xe0|(cp>>12));out[w++]=(char)(0x80|((cp>>6)&63));out[w++]=(char)(0x80|(cp&63));}continue;}
   if(c=='n'||c=='r'||c=='t')c=' ';
  }out[w++]=(char)c;
 }out[w]=0;
}
static unsigned number(const char*s,int k){return k>0?(unsigned)strtoul(s+tokens[k].start,NULL,10):0;}
static int is_true(const char*s,int k){return k>0&&tokens[k].type==JT_PRIMITIVE
 &&tokens[k].end-tokens[k].start==4&&!memcmp(s+tokens[k].start,"true",4);}
static int parse_root(const char*s,size_t n,int *root){
 if(!s||!n)return 0;token_count=0;cursor=0;parse_depth=0;*root=parse_value(s,n,0);ws(s,n);
 return *root>0&&cursor==(int)n&&tokens[*root].type==JT_OBJECT;
}
static int encode_query(const char*src,char*out,size_t cap){
 static const char hex[]="0123456789ABCDEF";size_t w=0;
 for(const unsigned char*p=(const unsigned char*)src;*p;p++){
  unsigned char c=*p;int plain=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~';
  size_t need=plain?1:3;if(w+need+1>cap)return 0;
  if(plain)out[w++]=(char)c;else{out[w++]='%';out[w++]=hex[c>>4];out[w++]=hex[c&15];}
 }out[w]=0;return 1;
}
static int request_json(Budget*b,const char*url,const char*referer,FetchResult*r,char*err,size_t cap){
 FetchRequest req={.accept="application/json, text/plain, */*",
  .referer=referer?referer:"https://rutube.ru/",.user_agent="Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 Chrome/120.0.0.0 Safari/537.36",
  .credentials=FETCH_CREDENTIALS_OMIT,.connect_timeout_ms=5000};
 if(!fetch_request_cancelable(b,url,&req,API_LIMIT,30000,NULL,NULL,r)
    ||r->status_code<200||r->status_code>=300||!r->data){
  if(err&&cap)snprintf(err,cap,"RuTube HTTP %ld: %.100s",r->status_code,r->error);
  return 0;
 }return 1;
}
int rv_rutube_search(Budget*b,const char*q,RvRutubeSearchResult*out,char*err,size_t cap){
 if(err&&cap)err[0]=0;if(!b||!q||!q[0]||!out)return 0;
 char encoded[768],url[1024];if(!encode_query(q,encoded,sizeof(encoded))){if(err&&cap)snprintf(err,cap,"Слишком длинный запрос");return 0;}
 snprintf(url,sizeof(url),"https://rutube.ru/api/search/video/?query=%s&page=1&limit=20",encoded);
 FetchResult*r=fetch_result_create(b);if(!r){if(err&&cap)snprintf(err,cap,"Недостаточно памяти");return 0;}
 int ok=request_json(b,url,"https://rutube.ru/",r,err,cap);if(ok){
  int root;if(!parse_root(r->data,r->length,&root)){ok=0;if(err&&cap)snprintf(err,cap,"RuTube вернул неверный JSON");}
  else{memset(out,0,sizeof(*out));int arr=member(r->data,root,"results");
   if(arr<1||tokens[arr].type!=JT_ARRAY){ok=0;if(err&&cap)snprintf(err,cap,"В ответе RuTube нет списка видео");}
   else for(int i=1;i<=token_count&&out->count<RV_RUTUBE_MAX_RESULTS;i++)if(tokens[i].parent==arr&&tokens[i].type==JT_OBJECT){
    RvRutubeVideo*v=&out->videos[out->count];decode(r->data,member(r->data,i,"id"),v->id,sizeof(v->id));
    decode(r->data,member(r->data,i,"title"),v->title,sizeof(v->title));v->duration=number(r->data,member(r->data,i,"duration"));
    if(v->id[0]&&v->title[0])out->count++;
   }
  }
 }
 fetch_result_destroy(r);return ok;
}
int rv_rutube_resolve(Budget*b,const char*id,char*out,size_t outcap,char*err,size_t cap){
 if(err&&cap)err[0]=0;if(!b||!id||strlen(id)!=32||!out||outcap==0)return 0;
 for(size_t i=0;i<32;i++)if(!isxdigit((unsigned char)id[i]))return 0;
 char url[256],referer[96];snprintf(url,sizeof(url),"https://rutube.ru/api/play/options/%s/?format=json&referer=&no_404=true&sqr4374_compat=1",id);snprintf(referer,sizeof(referer),"https://rutube.ru/video/%s/",id);
 FetchResult*r=fetch_result_create(b);if(!r){if(err&&cap)snprintf(err,cap,"Недостаточно памяти");return 0;}
 int ok=request_json(b,url,referer,r,err,cap);if(ok){
  int root;if(!parse_root(r->data,r->length,&root)){ok=0;if(err&&cap){size_t preview_len=r->length<72?r->length:72;char preview[73];memcpy(preview,r->data,preview_len);preview[preview_len]=0;for(size_t z=0;z<preview_len;z++)if((unsigned char)preview[z]<32)preview[z]=' ';snprintf(err,cap,"Ответ RuTube не JSON (HTTP %ld): %.72s",r->status_code,preview);}}
  else{
   int balancer=member(r->data,root,"video_balancer");
   find_balancer_hls(r->data,balancer,out,outcap);
   if(!out[0]){
    int live=member(r->data,root,"live_streams");
    int hls=member(r->data,live,"hls");
    if(hls>0&&tokens[hls].type==JT_ARRAY){
     for(int i=hls+1;i<=token_count;i++)if(tokens[i].parent==hls&&tokens[i].type==JT_OBJECT){
      int item_url=member(r->data,i,"url");decode(r->data,item_url,out,outcap);if(out[0])break;
     }
    }
   }
   if(strncmp(out,"http://",7)==0){
    size_t olen=strlen(out);
    if(olen+1<=outcap)memmove(out+8,out+7,olen-6);
    if(outcap>8)memcpy(out,"https://",8);
   }
   if(!out[0]||strncmp(out,"https://",8)!=0){
    ok=0;
    int detail=member(r->data,root,"detail");
    int type=member(r->data,detail,"type");
    char reason[80]="";
    decode(r->data,type,reason,sizeof(reason));
    if(err&&cap)snprintf(err,cap,"Нет HLS-потока (detail=%s)",reason[0]?reason:"нет");
   }
  }
 }
 fetch_result_destroy(r);return ok;
}
