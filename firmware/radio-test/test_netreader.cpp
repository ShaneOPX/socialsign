#include <stdio.h>
#include <string.h>
#include <vector>
#include <algorithm>
#include "clipcore.h"
#include <unistd.h>
using namespace cl;
volatile bool clipStop=false;
static void delay(int){}
static uint32_t millis(){ static uint32_t t=0; return t+=1; }
struct Client{ std::vector<uint8_t> d; size_t p=0; size_t chunk=700; size_t avail_=0; int tick=0;
  bool connected(){ return p<d.size()||avail_>0; }
  int available(){ if(avail_==0 && p<d.size()){ avail_=std::min(chunk,d.size()-p); (void)tick; } return (int)avail_; }
  int read(uint8_t*b,size_t n){ if(!available()) return -1; size_t m=std::min(n,avail_); memcpy(b,&d[p],m); p+=m; avail_-=m; return (int)m; } };
#include "netreader.h"   // the NetReader class cut out of the sketch by sync_core.sh
struct Col:Sink{std::vector<int16_t> v;bool put(const int16_t*m,int n){v.insert(v.end(),m,m+n);return true;}};
static std::vector<uint8_t> load(const char*f){std::vector<uint8_t> d;FILE*fp=fopen(f,"rb");if(!fp)return d;uint8_t b[4096];size_t n;while((n=fread(b,1,4096,fp))>0)d.insert(d.end(),b,b+n);fclose(fp);return d;}
static double freq(const std::vector<int16_t>&v,size_t from){int z=0;size_t n=std::min<size_t>(v.size()-from,16000);for(size_t i=from+1;i<from+n;i++)if((v[i-1]<0)!=(v[i]<0))z++;return z/2.0*16000.0/n;}
int main(){ int fails=0;
 for(const char*f:{"tone.mp3","tone_id3.mp3"}) for(size_t chunk:{1,37,700,1460}){
  Client c; c.d=load(f); c.chunk=chunk; NetReader r; r.c=&c; Mp3Work*W=new Mp3Work; Col o; volatile bool st=false;
  bool ok=mp3PlayOnce(r,*W,o,st); double fr=o.v.size()>8000?freq(o.v,4000):0;
  printf("%s chunk %zu ok=%d dur=%.2fs f=%.0f\n",f,chunk,ok,o.v.size()/16000.0,fr);
  if(!ok||o.v.size()<30000||fabs(fr-440)>15){puts("FAIL");fails++;} delete W; }
 printf("fails=%d\n",fails); return fails; }
