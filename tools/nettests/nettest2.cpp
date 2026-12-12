#include "net/net.h"
#include <enet/enet.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <thread>
#include <chrono>
#include <vector>
#include <cstdlib>
static int fails=0;
#define CHECK(c,...) do{bool ok_=(c);printf("%s ",ok_?"PASS":"FAIL");printf(__VA_ARGS__);printf("\n");if(!ok_)++fails;}while(0)
static void pumpN(std::vector<Net*> v,int ms){for(int i=0;i<ms/5;++i){for(auto n:v)n->update();std::this_thread::sleep_for(std::chrono::milliseconds(5));}}
static const Net::Player* find(const Net& n,int id){for(auto&p:n.players())if(p.id==id)return &p;return nullptr;}
int main(){
  std::string err;
  {  // ---- 3 players: client<->client relay
    Net h,a,b; h.host("H","m",err); a.connect("127.0.0.1",40000,"A",err); b.connect("127.0.0.1",40000,"B",err);
    pumpN({&h,&a,&b},1200);
    CHECK(h.players().size()==3&&a.players().size()==3&&b.players().size()==3,"3 players everywhere (%zu %zu %zu)",h.players().size(),a.players().size(),b.players().size());
    int ia=a.selfId(), ib=b.selfId(); CHECK(ia!=ib&&ia>0&&ib>0,"distinct ids %d %d",ia,ib);
    h.setReady(true);a.setReady(true);b.setReady(true);a.setLocal(true,4);b.setLocal(false,2);
    Net::State sa,sb; sa.o[0]=111;sa.yaw=33;sa.flags=4;strcpy(sa.weapon,"awp"); sb.o[0]=-222;sb.yaw=66;sb.flags=4;strcpy(sb.weapon,"m4a1");
    Net::State sh0; sh0.flags=4; for(int i=0;i<60;++i){if(getenv("HOSTSTATE"))h.setLocalState(sh0);a.setLocalState(sa);b.setLocalState(sb);pumpN({&h,&a,&b},10);}
    const Net::Player*pb=find(a,ib),*pa=find(b,ia);
    CHECK(pb&&pb->hasState&&pb->st.o[0]==-222&&pb->st.yaw==66&&!strcmp(pb->st.weapon,"m4a1"),"A sees B's state");
    CHECK(pa&&pa->hasState&&pa->st.o[0]==111&&pa->st.yaw==33&&!strcmp(pa->st.weapon,"awp"),"B sees A's state");
    CHECK(pb&&!pb->ct&&pb->model==2&&pb->ready&&pb->name=="B","A sees B's team/model/name");
    // shots relayed to other clients (not echoed to shooter)
    Net::Shot sh; sh.weapon=7; sh.o[0]=5; sh.f[1]=1; a.sendShot(sh); pumpN({&h,&a,&b},400);
    int from=-9; Net::Shot r; bool gb=b.popShot(from,r); CHECK(gb&&from==ia&&r.weapon==7,"B got A's shot (from %d)",from);
    CHECK(!a.popShot(from,r),"shooter not echoed own shot");
    // hit A->B through host to victim; kill B announces to everyone
    Net::Hit ht; ht.other=ib; ht.dmg=33; ht.hitgroup=1; ht.weapon=7; a.sendHit(ht); pumpN({&h,&a,&b},400);
    Net::Hit rh; bool g=b.popHit(rh); CHECK(g&&rh.other==ia&&rh.dmg==33,"victim B got hit from A (attacker %d)",rh.other);
    CHECK(!h.popHit(rh),"host did not get a hit meant for B");
    b.sendKill(ia,7,true); pumpN({&h,&a,&b},400);
    Net::Kill k; CHECK(a.popKill(k)&&k.killer==ia&&k.victim==ib&&k.headshot,"A got kill (victim %d)",k.victim);
    CHECK(h.popKill(k)&&k.victim==ib,"host got kill");
    // drop relayed client->all
    Net::DropMsg d; d.uid=5;d.weapon=2;d.clip=9; a.sendDrop(d); pumpN({&h,&a,&b},400);
    Net::DropMsg rd; CHECK(b.popDrop(rd)&&rd.uid==5,"B got A's drop"); 
    // chat between clients
    a.sendChat("hi all"); pumpN({&h,&a,&b},300); std::string l; bool seen=false; while(b.popChat(l)) if(l.find("hi all")!=std::string::npos) seen=true; CHECK(seen,"B got A's chat");
    // B leaves: A roster shrinks, others keep working
    b.stop(); pumpN({&h,&a},1500); CHECK(a.players().size()==2&&h.players().size()==2,"after B leaves: %zu/%zu",a.players().size(),h.players().size());
    // 8 player cap
    std::vector<Net*> v; for(int i=0;i<9;++i){v.push_back(new Net); v.back()->connect("127.0.0.1",40000,"P"+std::to_string(i),err);} 
    std::vector<Net*> all={&h,&a}; for(auto n:v)all.push_back(n); pumpN(all,2500);
    CHECK(h.players().size()<=(size_t)Net::kMaxPlayers,"host roster capped at %d (is %zu)",Net::kMaxPlayers,h.players().size());
    int conn=0; for(auto n:v) if(n->connected()) ++conn; printf("   %d of 9 extra clients connected\n",conn);
    for(auto n:v) delete n;
  }
  {  // ---- malformed packets from a raw ENet client
    Net h; h.host("H","m",err); enet_initialize();
    auto session=[&](const char* label,auto fn){
      ENetHost* c=enet_host_create(nullptr,1,2,0,0); ENetAddress ad; enet_address_set_host(&ad,"127.0.0.1"); ad.port=40000;
      ENetPeer* p=enet_host_connect(c,&ad,2,0); ENetEvent ev; bool up=false;
      for(int i=0;i<100;++i){h.update(); if(enet_host_service(c,&ev,5)>0&&ev.type==ENET_EVENT_TYPE_CONNECT){up=true;break;}}
      if(up) fn(c,p); for(int i=0;i<40;++i){h.update();enet_host_service(c,&ev,2);} enet_peer_disconnect_now(p,0); enet_host_destroy(c); (void)label; };
    auto send=[&](ENetHost* c,ENetPeer* p,const std::vector<unsigned char>& b,bool rel=true){ ENetPacket* k=enet_packet_create(b.data(),b.size(),rel?ENET_PACKET_FLAG_RELIABLE:0); enet_peer_send(p,0,k); enet_host_flush(c); };
    for(int t=0;t<=18;++t){ // every message type with no body, before Hello
      session("pre-hello",[&](ENetHost*c,ENetPeer*p){ send(c,p,{(unsigned char)t}); }); }
    session("empty",[&](ENetHost*c,ENetPeer*p){ ENetPacket*k=enet_packet_create("",0,ENET_PACKET_FLAG_RELIABLE); enet_peer_send(p,0,k); enet_host_flush(c);});
    session("huge",[&](ENetHost*c,ENetPeer*p){ std::vector<unsigned char> b(60000,'A'); b[0]=1; send(c,p,b); b[0]=3; send(c,p,b); b[0]=7; send(c,p,b);});
    session("hello-then-garbage",[&](ENetHost*c,ENetPeer*p){ std::vector<unsigned char> hello={1}; for(char ch:std::string("Evil|1|2|3")) hello.push_back(ch); send(c,p,hello);
        for(int t=2;t<=18;++t){ for(size_t len:{0,1,3,7,50,500}){ std::vector<unsigned char> b(len+1,0xFF); b[0]=t; send(c,p,b);} }
        std::vector<unsigned char> nan(1+sizeof(Net::State),0xFF); nan[0]=7; send(c,p,nan,false);
        std::vector<unsigned char> shot(1+1+24,0); shot[0]=9; float nf=NAN; memcpy(&shot[2],&nf,4); send(c,p,shot);
        std::vector<unsigned char> hit(1+7,0); hit[0]=11; hit[1]=250; send(c,p,hit);       // victim id 250
        std::vector<unsigned char> kill(1+4,0); kill[0]=13; kill[1]=200; kill[4]=99; send(c,p,kill);
        std::vector<unsigned char> chat={3}; for(int i=0;i<500;++i)chat.push_back('x'); send(c,p,chat);
        std::vector<unsigned char> chat2={3,'h','i',0,1,2,'\n','\r',27}; send(c,p,chat2); });
    session("hello-longname",[&](ENetHost*c,ENetPeer*p){ std::vector<unsigned char> hello={1}; for(int i=0;i<3000;++i) hello.push_back('N'); send(c,p,hello); });
    session("silent connect",[&](ENetHost*,ENetPeer*){});
    // host must still serve a real client
    Net c; c.connect("127.0.0.1",40000,"Real",err); pumpN({&h,&c},1500);
    CHECK(c.connected(),"host survives garbage and still accepts a real client (%s)",c.status().c_str());
    printf("   host roster after garbage: %zu players\n",h.players().size());
    // garbage from the host side to a real client: fake host
    enet_deinitialize();
  }
  printf("%s (%d failures)\n",fails?"FAILED":"ALL PASSED",fails); return fails?1:0; }
