#include <stdio.h>
#include <vector>
#include "clipcore.h"
using namespace cl;
struct MemR:Reader{std::vector<uint8_t> d;size_t p=0;size_t read(uint8_t*b,size_t n){size_t m=std::min(n,d.size()-p);memcpy(b,&d[p],m);p+=m;return m;}bool seek(size_t q){if(q>d.size())return false;p=q;return true;}size_t size(){return d.size();}};
struct Col:Sink{std::vector<int16_t> v;bool put(const int16_t*m,int n){v.insert(v.end(),m,m+n);return true;}};
static std::vector<uint8_t> load(const char*f){std::vector<uint8_t> d;FILE*fp=fopen(f,"rb");if(!fp)return d;uint8_t b[4096];size_t n;while((n=fread(b,1,4096,fp))>0)d.insert(d.end(),b,b+n);fclose(fp);return d;}
static double freq(const std::vector<int16_t>&v,size_t from){ // zero-crossing frequency at 16k
  int z=0;size_t n=std::min<size_t>(v.size()-from,16000);for(size_t i=from+1;i<from+n;i++)if((v[i-1]<0)!=(v[i]<0))z++;return z/2.0*16000.0/n;}
int main(){
  int fails=0;
  for(const char*f:{"t44.wav","t8s.wav","t22m.wav"}){
    MemR r;r.d=load(f);WavInfo w=wavParse(r);Col c;volatile bool st=false;
    bool ok=w.ok&&wavPlayOnce(r,w,c,st);
    printf("%s ok=%d rate=%d ch=%d samples=%zu dur=%.2fs f=%.0fHz\n",f,ok,w.rate,w.ch,c.v.size(),c.v.size()/16000.0,c.v.size()>8000?freq(c.v,4000):0);
    if(!ok||c.v.size()<15000||fabs(freq(c.v,4000)-440)>15){puts("FAIL");fails++;}
  }
  {MemR r;r.d=load("tone.mp3");Mp3Work*W=new Mp3Work;Col c;volatile bool st=false;
   bool ok=mp3PlayOnce(r,*W,c,st);printf("mp3 ok=%d samples=%zu dur=%.2fs f=%.0fHz\n",ok,c.v.size(),c.v.size()/16000.0,c.v.size()>8000?freq(c.v,4000):0);
   if(!ok||c.v.size()<30000||fabs(freq(c.v,4000)-440)>15){puts("FAIL");fails++;}}
  {MemR r;r.d=load("tone_id3.mp3");Mp3Work*W=new Mp3Work;Col c;volatile bool st=false;
   bool ok=mp3PlayOnce(r,*W,c,st);printf("mp3+id3 ok=%d dur=%.2fs\n",ok,c.v.size()/16000.0);if(!ok||c.v.size()<30000){puts("FAIL");fails++;}}
  {MemR r;r.d=load("t_adpcm.wav");WavInfo w=wavParse(r);printf("adpcm ok=%d err=%s\n",w.ok,w.err);if(w.ok)fails++;}
  {MemR r;r.d={1,2,3,4,5,6,7,8,9,10,11,12};WavInfo w=wavParse(r);if(w.ok)fails++;MemR q;q.d.assign(3000,0x55);Mp3Work*W=new Mp3Work;Col c;volatile bool st=false;printf("garbage mp3 -> %d\n",mp3PlayOnce(q,*W,c,st));}
  // alarm logic
  int last=-1;int ok=1;
  ok&=cl::alarmDue(true,420,0x3E,1,420,100,last);      // Monday 7:00 fires
  ok&=!cl::alarmDue(true,420,0x3E,1,420,100,last);     // same minute again: no
  ok&=!cl::alarmDue(true,420,0x3E,0,420,101,last);     // Sunday not set
  ok&=!cl::alarmDue(false,420,0x3E,1,420,102,last);    // off
  ok&=!cl::alarmDue(true,420,0x3E,1,421,102,last);     // wrong minute
  ok&=cl::alarmDue(true,420,0x3E,1,420,103,last);      // next day fires
  printf("alarm logic %s\n",ok?"ok":"FAIL");if(!ok)fails++;
  // stop flag
  {MemR r;r.d=load("t44.wav");WavInfo w=wavParse(r);struct S:Sink{int n=0;bool put(const int16_t*,int k){n+=k;return n<2000;}}s;volatile bool st=false;wavPlayOnce(r,w,s,st);printf("sink stop after %d\n",s.n);if(s.n>6000)fails++;}
  printf("fails=%d\n",fails);return fails;}
