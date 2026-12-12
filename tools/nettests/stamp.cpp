#include "net/net.h"
#include <cstdio>
#include <thread>
#include <chrono>
static void pump(std::vector<Net*> v,int ms){for(int i=0;i<ms/5;++i){for(auto n:v)n->update();std::this_thread::sleep_for(std::chrono::milliseconds(5));}}
int main(){ Net h,a,b; std::string e; h.host("H","m",e); a.connect("127.0.0.1",40000,"A",e); b.connect("127.0.0.1",40000,"B",e); pump({&h,&a,&b},1000);
 h.setReady(true);a.setReady(true);b.setReady(true); Net::State s; s.flags=4;
 unsigned seqA=0,prev=0,gaps=0,n=0; for(int i=0;i<100;++i){ a.setLocalState(s); b.setLocalState(s); h.setLocalState(s); pump({&h,&a,&b},10);
   for(auto&p:b.players()) if(p.id==a.selfId()&&p.stSeq!=seqA){seqA=p.stSeq; if(prev){gaps+=0;} ++n; prev=p.st.sendMs;} }
 int ok=0; for(auto&p:b.players()) if(p.id==a.selfId()) printf("B sees A: sendMs=%u seq=%u arrivalMs=%u (delta %d ms)\n",p.st.sendMs,p.stSeq,p.stMs,(int)p.stMs-(int)p.st.sendMs),ok=p.st.sendMs!=0&&p.stSeq>5;
 for(auto&p:a.players()) if(p.id==0) printf("A sees host: sendMs=%u seq=%u\n",p.st.sendMs,p.stSeq);
 printf("%s\n",ok?"PASS stamps and counters propagate client->host->client":"FAIL"); return !ok; }
