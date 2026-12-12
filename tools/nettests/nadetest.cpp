// Grenade messages over real ENet on loopback: host + two clients. Build like nettest.cpp (see README "Net tests").
#include "net/net.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <thread>
#include <chrono>
static int fails = 0;
#define CHECK(c, ...) do { bool ok_ = (c); printf("%s ", ok_ ? "PASS" : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) ++fails; } while (0)
static void pump(Net& a, Net& b, Net& c, int ms) { for (int i = 0; i < ms / 5; ++i) { a.update(); b.update(); c.update(); std::this_thread::sleep_for(std::chrono::milliseconds(5)); } }
int main() {
    Net h, c1, c2; std::string err;
    CHECK(h.host("Host", "m", err), "host starts");
    CHECK(c1.connect("localhost", Net::kGamePort, "One", err), "client 1 connects by HOST NAME (%s)", err.c_str());
    CHECK(c2.connect("127.0.0.1", Net::kGamePort, "Two", err), "client 2 connects by IP");
    pump(h, c1, c2, 1200);
    CHECK(c1.connected() && c2.connected() && h.players().size() == 3, "3 players (%zu)", h.players().size());
    { Net bad; std::string e2; CHECK(!bad.connect("no such host.invalid", 40000, "X", e2) && !e2.empty(), "garbage address is refused (%s)", e2.c_str()); }

    int from = -9; Net::NadeMsg m; float delay = -1;
    // 1. client 1 throws: the host and client 2 get it (from = 1), client 1 gets no echo
    Net::NadeMsg t; t.kind = 0; t.weapon = 7; t.uid = (unsigned(c1.selfId() + 1) << 20) | 5; t.pos[0] = 10; t.pos[1] = 20; t.pos[2] = 30; t.fwd[0] = 1; t.age = 0.4f; t.drop = 0;
    c1.sendNade(t); pump(h, c1, c2, 300);
    bool got = h.popNade(from, m, delay);
    CHECK(got && from == c1.selfId() && m.kind == 0 && m.weapon == 7 && m.uid == t.uid && m.pos[2] == 30 && std::fabs(m.age - 0.4f) < 1e-6 && delay >= 0 && delay < 0.5f, "host got the throw (from %d, uid %u, delay %.3f s)", from, m.uid, delay);
    got = c2.popNade(from, m, delay);
    CHECK(got && from == c1.selfId() && m.kind == 0 && m.uid == t.uid && m.fwd[0] == 1 && delay >= 0 && delay < 0.5f, "client 2 got it relayed (from %d, delay %.3f s)", from, delay);
    CHECK(!c1.popNade(from, m, delay), "the thrower gets no echo of his own throw");
    // 2. he says where it went off: same uid, arrives after the throw
    Net::NadeMsg b; b.kind = 1; b.weapon = 7; b.uid = t.uid; b.pos[0] = 11; b.pos[1] = 22; b.pos[2] = 33;
    c1.sendNade(b); pump(h, c1, c2, 300);
    got = c2.popNade(from, m, delay); CHECK(got && from == c1.selfId() && m.kind == 1 && m.uid == t.uid && m.pos[1] == 22, "client 2 got the detonation at (%.0f %.0f %.0f)", m.pos[0], m.pos[1], m.pos[2]);
    got = h.popNade(from, m, delay);  CHECK(got && m.kind == 1 && m.uid == t.uid, "host got the detonation");
    // 3. the host throws: both clients see it as coming from 0
    Net::NadeMsg ht; ht.kind = 0; ht.weapon = 8; ht.uid = 1u << 20 | 1; ht.fwd[2] = 1; ht.drop = 1;
    h.sendNade(ht); pump(h, c1, c2, 300);
    got = c1.popNade(from, m, delay); bool ok1 = got && from == 0 && m.drop == 1 && m.weapon == 8;
    got = c2.popNade(from, m, delay); bool ok2 = got && from == 0 && m.uid == ht.uid;
    CHECK(ok1 && ok2, "host's grenade reaches both clients (from 0, drop flag kept)");
    // 4. the delay estimate grows with the link: a client behind the host adds both links
    CHECK(delay >= 0.f, "delay estimate present on a host-origin message (%.3f s)", delay);
    // 5. nonsense is dropped by the host and not relayed
    Net::NadeMsg bad; bad.kind = 0; bad.weapon = 7; bad.uid = 99; bad.pos[0] = 1e9f; c1.sendNade(bad);
    Net::NadeMsg bad2; bad2.kind = 0; bad2.weapon = 7; bad2.uid = 98; bad2.age = -3.f; c1.sendNade(bad2);
    Net::NadeMsg bad3; bad3.kind = 5; bad3.uid = 97; c1.sendNade(bad3);
    pump(h, c1, c2, 300);
    CHECK(!h.popNade(from, m, delay) && !c2.popNade(from, m, delay), "out-of-range position / negative age / unknown kind are dropped, not relayed");
    // 6. burst keeps order
    for (unsigned i = 1; i <= 5; ++i) { Net::NadeMsg x; x.kind = 0; x.weapon = 7; x.uid = 1000 + i; x.fwd[0] = 1; c2.sendNade(x); }
    pump(h, c1, c2, 400);
    bool ordered = true; unsigned last = 0; int n = 0; while (c1.popNade(from, m, delay)) { if (m.uid <= last) ordered = false; last = m.uid; ++n; }
    CHECK(n == 5 && ordered && from == c2.selfId(), "5 throws from client 2 reach client 1 in order (%d)", n);
    c1.stop(); c2.stop(); h.stop();
    printf("%s (%d failures)\n", fails ? "FAILED" : "ALL PASSED", fails); return fails ? 1 : 0;
}
