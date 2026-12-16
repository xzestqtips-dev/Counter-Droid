#include "net/net.h"
#include <cstdio>
#include <cstring>
#include <thread>
#include <chrono>
static int fails=0;
#define CHECK(c,...) do{bool ok_=(c);printf("%s ",ok_?"PASS":"FAIL");printf(__VA_ARGS__);printf("\n");if(!ok_)++fails;}while(0)
static void pump(Net& a, Net& b, int ms){ for(int i=0;i<ms/5;++i){a.update();b.update();std::this_thread::sleep_for(std::chrono::milliseconds(5));} }
int main(){
  Net h, c; std::string err;
  CHECK(h.host("Host","de_dust",err),"host starts (%s)",err.c_str());
  CHECK(c.connect("127.0.0.1",Net::kGamePort,"Client",err),"client connect call (%s)",err.c_str());
  pump(h,c,1000);
  CHECK(c.connected(),"client handshake done (%s)",c.status().c_str());
  CHECK(h.players().size()==2 && c.players().size()==2,"roster: host %zu client %zu",h.players().size(),c.players().size());
  CHECK(c.selfId()!=0,"client id %d",c.selfId());
  c.setLocal(true,5); h.setLocal(false,1); h.setReady(true); c.setReady(true); pump(h,c,300);
  { bool ok=false; for(auto&p:h.players()) if(p.id==c.selfId()) ok=p.ready&&p.ct&&p.model==5&&p.name=="Client"; CHECK(ok,"host sees client team/model/ready/name"); }
  { bool ok=false; for(auto&p:c.players()) if(p.id==0) ok=p.ready&&!p.ct&&p.model==1&&p.name=="Host"; CHECK(ok,"client sees host team/model/ready/name"); }
  // movement
  Net::State s; s.o[0]=100;s.o[1]=200;s.o[2]=30;s.yaw=90;s.flags=Net::State::kAlive|Net::State::kGround; strcpy(s.weapon,"ak47");
  for(int i=0;i<30;++i){ s.o[0]+=1; c.setLocalState(s); pump(h,c,10);} pump(h,c,200);
  { bool ok=false; float x=0; for(auto&p:h.players()) if(p.id==c.selfId()&&p.hasState){x=p.st.o[0];ok=x>120&&p.st.yaw==90&&!strcmp(p.st.weapon,"ak47");} CHECK(ok,"host receives client movement x=%.0f",x); }
  Net::State hs; hs.o[0]=-50; hs.flags=Net::State::kAlive; h.setLocalState(hs); pump(h,c,400);
  { bool ok=false; for(auto&p:c.players()) if(p.id==0&&p.hasState) ok=p.st.o[0]==-50; CHECK(ok,"client receives host movement"); }
  { std::string d; while(h.popChat(d)){} while(c.popChat(d)){} }
  // chat
  c.sendChat("hello"); pump(h,c,300); std::string l; bool got=h.popChat(l); CHECK(got&&l.find("hello")!=std::string::npos,"host got chat '%s'",l.c_str());
  got=c.popChat(l); CHECK(got&&l.find("hello")!=std::string::npos,"client got relayed chat '%s'",l.c_str());
  h.sendChat("yo"); pump(h,c,300); got=c.popChat(l); CHECK(got&&l.find("yo")!=std::string::npos,"client got host chat '%s'",l.c_str());
  // combat
  Net::Shot sh; sh.weapon=3; sh.o[0]=1; sh.f[2]=1; c.sendShot(sh); pump(h,c,300);
  int from=-9; Net::Shot rs; got=h.popShot(from,rs); CHECK(got&&from==c.selfId()&&rs.weapon==3,"host got shot from %d",from);
  Net::Hit ht; ht.other=0; ht.dmg=27; ht.hitgroup=2; ht.weapon=3; c.sendHit(ht); pump(h,c,300);
  Net::Hit rh; got=h.popHit(rh); CHECK(got&&rh.other==c.selfId()&&rh.dmg==27&&rh.hitgroup==2,"host got hit (attacker %d dmg %.0f)",rh.other,rh.dmg);
  Net::Hit h2; h2.other=c.selfId(); h2.dmg=40; h.sendHit(h2); pump(h,c,300);
  got=c.popHit(rh); CHECK(got&&rh.other==0&&rh.dmg==40,"client got hit from host");
  h.sendKill(c.selfId(),3,true); pump(h,c,300);
  Net::Kill k; got=c.popKill(k); CHECK(got&&k.killer==c.selfId()&&k.victim==0&&k.headshot,"client got kill (killer %d victim %d)",k.killer,k.victim);
  got=h.popKill(k); (void)got;
  // phase 5
  Net::CfgMsg cfg; cfg.mode=1; cfg.winRounds=11; strcpy(cfg.map,"de_dust"); h.sendCfg(cfg); pump(h,c,300);
  Net::CfgMsg rc; got=c.popCfg(rc); CHECK(got&&rc.winRounds==11&&!strcmp(rc.map,"de_dust"),"client got cfg");
  Net::RoundMsg rm; rm.phase=2; rm.round=4; rm.wins[0]=2; rm.wins[1]=1; strcpy(rm.banner,"CT win"); h.sendRound(rm,true); pump(h,c,300);
  Net::RoundMsg rr; got=c.popRound(rr); CHECK(got&&rr.round==4&&rr.wins[0]==2&&!strcmp(rr.banner,"CT win"),"client got round");
  Net::DropMsg d; d.kind=0; d.uid=77; d.weapon=5; d.clip=30; d.pos[0]=9; c.sendDrop(d); pump(h,c,300);
  Net::DropMsg rd; got=h.popDrop(rd); CHECK(got&&rd.uid==77&&rd.clip==30,"host got drop"); 
  // late joiner gets cfg
  Net c2; CHECK(c2.connect("127.0.0.1",Net::kGamePort,"Late",err),"second client connects");
  pump(h,c2,1000); CHECK(c2.connected()&&h.players().size()==3,"3 players (%zu)",h.players().size());
  Net::CfgMsg lc; got=c2.popCfg(lc); CHECK(got&&lc.winRounds==11,"late joiner receives stored cfg");
  // ping / info
  CHECK(c.pingMs()>=0,"ping %d",c.pingMs()); printf("pauseInfo: %s\n",c.pauseInfo().c_str());
  // disconnect
  c2.stop(); pump(h,c,800); CHECK(h.players().size()==2,"host drops departed client (%zu)",h.players().size());
  c.stop(); pump(h,c,800); CHECK(h.players().size()==1,"host alone after leave (%zu)",h.players().size());
  // host quits -> client
  Net c3; c3.connect("127.0.0.1",Net::kGamePort,"C3",err); pump(h,c3,800); h.stop(); pump(h,c3,1500);
  CHECK(!c3.connected()||c3.mode()==Net::Mode::Off,"client notices host gone (%s)",c3.status().c_str());
  // bad connect
  Net c4; c4.connect("127.0.0.1",45999,"X",err); pump(c4,c4,6000); CHECK(!c4.connected(),"connect to nothing fails (%s)",c4.status().c_str());
  // discovery
  Net h5, s5; h5.host("Disc","de_x",err); s5.scan(); pump(h5,s5,2500); printf("found %zu servers\n",s5.found().size());
  CHECK(s5.found().size()>=1,"LAN discovery finds host"); if(!s5.found().empty()) printf("  %s %s %s %d/%d\n",s5.found()[0].ip.c_str(),s5.found()[0].name.c_str(),s5.found()[0].map.c_str(),s5.found()[0].players,s5.found()[0].max);
  printf("%s (%d failures)\n",fails?"FAILED":"ALL PASSED",fails); return fails?1:0; }
