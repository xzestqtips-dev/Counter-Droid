#include "net/interp.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <random>
#include <algorithm>
using namespace netinterp;
static int fails=0;
#define CHECK(c,...) do{bool ok_=(c);printf("%s ",ok_?"PASS":"FAIL");printf(__VA_ARGS__);printf("\n");if(!ok_)++fails;}while(0)
static Sample S(double t,float x,float yaw=0,float vx=0,unsigned char fl=4){Sample s;s.t=t;s.o[0]=x;s.v[0]=vx;s.yaw=yaw;s.flags=fl;return s;}
int main(){
  Buffer b; Sample o;
  CHECK(!b.sample(1,o),"empty buffer: no data");
  b.push(S(1.0,0)); b.push(S(1.1,10)); b.push(S(1.2,30));
  CHECK(b.sample(1.05,o)&&std::fabs(o.o[0]-5)<1e-3,"midpoint 1 = %.2f",o.o[0]);
  CHECK(b.sample(1.15,o)&&std::fabs(o.o[0]-20)<1e-3,"midpoint 2 = %.2f",o.o[0]);
  CHECK(b.sample(0.5,o)&&o.o[0]==0,"before oldest: oldest");
  b.push(S(1.15,99)); CHECK(b.size()==3,"out-of-order sample ignored");
  { Buffer e; e.push(S(1.0,0,0,100)); e.push(S(1.1,10,0,100)); e.sample(1.1+0.05,o); CHECK(std::fabs(o.o[0]-15)<1e-3,"late data: extrapolates with velocity (%.1f)",o.o[0]);
    e.sample(1.1+2.0,o); CHECK(std::fabs(o.o[0]-(10+100*kMaxExtrap))<1e-3,"long gap: extrapolation capped (%.1f)",o.o[0]); }
  { Buffer e; e.push(S(1.0,0,350)); e.push(S(1.1,0,10)); e.sample(1.05,o); CHECK(std::fabs(o.yaw-360)<1e-3||std::fabs(o.yaw-0)<1e-3,"yaw 350->10 goes the short way (%.1f)",o.yaw); }
  { Buffer e; e.push(S(1.0,0)); e.push(S(1.1,500)); e.sample(1.05,o); CHECK(o.o[0]==0,"respawn jump: no blend through the map (%.0f)",o.o[0]); }
  { Buffer e; e.push(S(1.0,0,0,0,4)); e.push(S(1.1,10,0,0,0)); e.sample(1.05,o); CHECK(o.flags==4,"discrete flags come from the state already reached"); }
  { Buffer e; for(int i=0;i<50;++i) e.push(S(i*0.05,i)); CHECK(e.size()<=kKeep,"buffer capped (%zu)",e.size()); }
  // ---- adaptive delay: steady link stays near the minimum, a jittery one backs off (bounded)
  { Buffer st, jt; std::mt19937 rng(3); std::uniform_real_distribution<double> U(0,1);
    for(int i=0;i<200;++i){ double sent=1000+i/30.0; st.pushStamped(sent,sent+0.010,S(0,(float)i)); jt.pushStamped(sent,sent+0.010+U(rng)*0.12,S(0,(float)i)); }
    CHECK(st.delay()>=kMinDelay&&st.delay()<0.085,"steady link: delay stays near the minimum (%.3f s)",st.delay());
    CHECK(jt.delay()>st.delay()+0.05&&jt.delay()<=kMaxDelay,"jittery link: delay backs off (%.3f s), capped at %.2f",jt.delay(),kMaxDelay);
    Buffer c; c.push(S(1.0,0)); c.clear(); CHECK(std::fabs(c.delay()-0.105)<0.01,"after clear() the delay restarts near the old fixed 0.10 (%.3f)",c.delay()); }
  // ---- extrapolation does not sink a player who stands on the floor
  { Sample a,b; a.t=1.0; b.t=1.1; a.o[2]=b.o[2]=40; a.v[2]=b.v[2]=-300; a.flags=b.flags=4|2; Buffer g; g.push(a); g.push(b); g.sample(1.1+0.1,o);
    CHECK(std::fabs(o.o[2]-40)<1e-4,"grounded: no vertical extrapolation (z %.1f)",o.o[2]);
    a.flags=b.flags=4; Buffer f; f.push(a); f.push(b); f.sample(1.1+0.1,o); CHECK(o.o[2]<40-20,"airborne: falls on (z %.1f)",o.o[2]); }
  // ---- smoothness: remote runs 250 u/s, 20 Hz reports, jitter + loss; viewer 60 fps
  for(double loss:{0.0,0.1,0.25}){
    std::mt19937 rng(7); std::uniform_real_distribution<double> U(0,1);
    struct Arr{double t;double sent;}; std::vector<Arr> arr;
    for(double ts=0;ts<10;ts+=0.05){ if(U(rng)<loss) continue; arr.push_back({ts+0.01+U(rng)*0.04,ts}); }
    std::sort(arr.begin(),arr.end(),[](auto&a,auto&c){return a.t<c.t;});
    auto truth=[](double t){return 250.0*t;};
    Buffer nb; size_t ai=0; double oldx=0,newx=0; std::vector<double> oldSteps,newSteps; double oldErr=0,newErr=0;int n=0; bool init=false;double latest=0;
    for(double t=1;t<10;t+=1.0/60){
      while(ai<arr.size()&&arr[ai].t<=t){ nb.pushStamped(arr[ai].sent+5000.0,arr[ai].t,S(0,(float)truth(arr[ai].sent),0,250)); latest=truth(arr[ai].sent); ++ai; }
      // old: exponential chase toward latest report
      double k=1-std::exp(-18.0/60); if(!init){oldx=latest;init=true;} double po=oldx; oldx+= (latest-oldx)*k;
      Sample c; double pn=newx; if(nb.sample(t-kDelay,c)) newx=c.o[0];
      if(n>0){oldSteps.push_back(oldx-po);newSteps.push_back(newx-pn);} 
      oldErr+=std::fabs(oldx-truth(t)); newErr+=std::fabs(newx-truth(t-0.0)); ++n; }
    auto sd=[](std::vector<double>&v){double m=0;for(double x:v)m+=x;m/=v.size();double s=0;for(double x:v)s+=(x-m)*(x-m);return std::sqrt(s/v.size());};
    auto mx=[](std::vector<double>&v){double m=0;for(double x:v)m=std::max(m,std::fabs(x));return m;};
    printf("loss %2.0f%%: per-frame step (ideal 4.17) stddev old %.2f new %.2f | max step old %.1f new %.1f | avg lag(units) old %.1f new %.1f\n",loss*100,sd(oldSteps),sd(newSteps),mx(oldSteps),mx(newSteps),oldErr/n,newErr/n);
    CHECK(sd(newSteps)<sd(oldSteps),"interpolation is smoother than chase-smoothing at %.0f%% loss",loss*100);
  }
  printf("%s (%d failures)\n",fails?"FAILED":"ALL PASSED",fails); return fails?1:0; }
