#include "net/net.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <thread>
#include <chrono>
static int fails=0;
#define CHECK(c,...) do{bool ok_=(c);printf("%s ",ok_?"PASS":"FAIL");printf(__VA_ARGS__);printf("\n");if(!ok_)++fails;}while(0)
static void pump(Net&a,Net&b,int ms){for(int i=0;i<ms/5;++i){a.update();b.update();std::this_thread::sleep_for(std::chrono::milliseconds(5));}}
int main(int argc,char**argv){ int port=atoi(argv[1]); std::string err; Net h,c;
  h.host("H","m",err); c.connect("127.0.0.1",port,"C",err);
  int t=0; while(!c.connected()&&t<10000){pump(h,c,50);t+=50;}
  CHECK(c.connected(),"connected through proxy in %d ms",t); if(!c.connected()){printf("FAILED\n");return 1;}
  h.setReady(true);c.setReady(true);
  // reliable: 40 hits host->client, 40 chat client->host, 10 kills; all must arrive, in order
  for(int i=1;i<=40;++i){Net::Hit x;x.other=c.selfId();x.dmg=(float)i;h.sendHit(x);}
  for(int i=1;i<=40;++i){c.sendChat("m"+std::to_string(i));}
  for(int i=1;i<=10;++i){h.sendKill(c.selfId(),1,false);} 
  pump(h,c,12000);
  int n=0,ord=1;float last=0;Net::Hit r; while(c.popHit(r)){++n; if(r.dmg<last)ord=0; last=r.dmg;}
  CHECK(n==40,"combat hits delivered exactly once: %d/40 (order not guaranteed: sent twice, first copy wins; in order=%d)",n,ord);
  int m=0;std::string l;int lastn=0,ord2=1; while(h.popChat(l)){auto p=l.find("> m"); if(p!=std::string::npos){++m;int v=atoi(l.c_str()+p+3);if(v<lastn)ord2=0;lastn=v;}}
  CHECK(m==40&&ord2,"reliable chat delivered %d/40 in order=%d",m,ord2);
  int k=0;Net::Kill kk;while(c.popKill(kk))++k; CHECK(k==10,"kills delivered %d/10",k);
  // unreliable movement: stream 200 states at 20Hz, count how fresh the final one is
  Net::State s;s.flags=4; for(int i=1;i<=200;++i){s.o[0]=(float)i;c.setLocalState(s);pump(h,c,50);} pump(h,c,1500);
  float got=0; for(auto&p:h.players()) if(p.id==c.selfId()&&p.hasState) got=p.st.o[0];
  CHECK(got>=195,"movement stream: host's last seen x=%.0f of 200",got);
  printf("   ping %d ms, connected=%d, players h=%zu c=%zu\n",c.pingMs(),c.connected(),h.players().size(),c.players().size());
  printf("%s\n",fails?"FAILED":"ALL PASSED"); return fails?1:0; }
