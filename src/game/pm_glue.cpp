#include "game/pm_glue.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <chrono>
#include <algorithm>
#include <map>
#include <string>

extern "C++" {
#include "pm_compat.h"
#include "mathlib.h"
#include "const.h"
#include "usercmd.h"
#include "com_model.h"
#include "pm_defs.h"
#include "pm_shared.h"
#include "pm_movevars.h"
}

namespace {
PmWorld* g_world = nullptr;
playermove_t* g_pm = nullptr;
int g_self = -1;                 // actor id of the player being moved (its own hull is skipped), -1 = none

void hullFor(int h, const float*& mn, const float*& mx) {
    if (h < 0 || h > 3) h = 0;
    mn = g_pm->player_mins[h]; mx = g_pm->player_maxs[h];
}

pmtrace_t doTrace(const float* s, const float* e, int hull) {
    const float *mn, *mx; hullFor(hull, mn, mx);
    SweepResult r = sweepMove(*g_world, s, e, mn, mx, g_self);
    pmtrace_t t; std::memset(&t, 0, sizeof t);
    t.allsolid = r.allsolid; t.startsolid = r.startsolid;
    t.fraction = r.fraction; t.inopen = true; t.inwater = false;
    for (int i = 0; i < 3; ++i) { t.endpos[i] = r.endpos[i]; t.plane.normal[i] = r.normal[i]; }
    t.ent = r.hit ? 0 : -1;                       // physent 0 = world
    if (r.hit) {
        // plane.dist: distance of the impact plane from origin along the normal
        t.plane.dist = t.endpos[0]*t.plane.normal[0] + t.endpos[1]*t.plane.normal[1] + t.endpos[2]*t.plane.normal[2];
    }
    return t;
}

// ---- callbacks pm_shared expects from the engine ----
pmtrace_t cbPlayerTrace(float* s, float* e, int, int) { return doTrace(s, e, g_pm->usehull); }
pmtrace_t cbPlayerTraceEx(float* s, float* e, int, int (*)(physent_t*)) { return doTrace(s, e, g_pm->usehull); }
pmtrace_t g_lineTr;
pmtrace_s* cbTraceLine(float* s, float* e, int, int usehull, int) { g_lineTr = doTrace(s, e, usehull); return &g_lineTr; }
pmtrace_s* cbTraceLineEx(float* s, float* e, int, int usehull, int (*)(physent_t*)) { g_lineTr = doTrace(s, e, usehull); return &g_lineTr; }
int cbTestPos(float* pos, pmtrace_t* tr) {
    pmtrace_t t = doTrace(pos, pos, g_pm->usehull);
    if (tr) *tr = t;
    return t.allsolid ? 0 : -1;                   // index of blocking physent, or -1 if free
}
int cbTestPosEx(float* pos, pmtrace_t* tr, int (*)(physent_t*)) { return cbTestPos(pos, tr); }
bool inVol(const Box& b, const float* p) {
    return p[0] > b.mn[0] && p[0] < b.mx[0] && p[1] > b.mn[1] && p[1] < b.mx[1] && p[2] > b.mn[2] && p[2] < b.mx[2];
}
int contentsAt(const float* p) {
    if (pointSolid(*g_world, p)) return CONTENTS_SOLID;
    for (const Box& b : g_world->waterVols) if (inVol(b, p)) return CONTENTS_WATER;     // maps/<name>.cfg "water" volumes
    return CONTENTS_EMPTY;
}
int cbPointContents(float* p, int* truec) {
    const int c = contentsAt(p);
    if (truec) *truec = c;
    return c;
}
int cbTruePointContents(float* p) { return contentsAt(p); }
// Ladders (maps/<name>.cfg "ladder" volumes) are fed to pm_shared as moveents: model pointer = index + 1, skin = CONTENTS_LADDER.
// Its PM_Ladder() asks for the hull and tests the player's origin against it, so the volume is grown by the player hull (= the hull touches it).
hull_t g_ladderHull;
int cbHullPointContents(struct hull_s* h, int num, float* p) {
    if (h == &g_ladderHull) {
        if (num < 0 || num >= int(g_world->ladderVols.size())) return CONTENTS_EMPTY;
        const Box& b = g_world->ladderVols[size_t(num)];
        const float *mn, *mx; hullFor(g_pm->usehull, mn, mx);
        for (int i = 0; i < 3; ++i) if (!(p[i] > b.mn[i] - mx[i] && p[i] < b.mx[i] - mn[i])) return CONTENTS_EMPTY;
        return CONTENTS_SOLID;
    }
    return contentsAt(p);
}
void cbStuckTouch(int, pmtrace_t*) {}
// physinfo is a "\key\value\key\value" string kept in playermove_t (set through PmGlue::setPhysinfo); pm_shared reads slj (super long jump) from it.
// A key that is not set reads as "0", so everything stays off until it is switched on.
const char* cbInfoValue(const char* s, const char* key) {
    static char buf[32];
    if (s && key) {
        const size_t kl = std::strlen(key);
        for (const char* p = s; *p == '\\'; ) {
            const char* k = p + 1; const char* ke = std::strchr(k, '\\'); if (!ke) break;
            const char* v = ke + 1; const char* ve = std::strchr(v, '\\'); const size_t vl = ve ? size_t(ve - v) : std::strlen(v);
            if (size_t(ke - k) == kl && !std::strncmp(k, key, kl)) { const size_t n = std::min(vl, sizeof buf - 1); std::memcpy(buf, v, n); buf[n] = 0; return buf; }
            if (!ve) break;
            p = ve;
        }
    }
    return "0";
}
void cbParticle(float*, int, float, int, int) {}
void cbNPrintf(int, char*, ...) {}
void cbDPrintf(const char*, ...) {}
void cbPrintf(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); }
double cbTime() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}
int cbRandLong(int lo, int hi) { return hi <= lo ? lo : lo + std::rand() % (hi - lo + 1); }
float cbRandFloat(float lo, float hi) { return lo + (hi - lo) * (std::rand() / float(RAND_MAX)); }
int cbModelType(struct model_s* m) { return m ? mod_brush : mod_studio; }
const Box* ladderOf(struct model_s* m) {
    const size_t i = size_t(reinterpret_cast<uintptr_t>(m));
    return i >= 1 && i <= g_world->ladderVols.size() ? &g_world->ladderVols[i - 1] : nullptr;
}
void cbModelBounds(struct model_s* m, float* a, float* b) {
    const Box* v = ladderOf(m);
    for (int i = 0; i < 3; ++i) { a[i] = v ? v->mn[i] : 0.f; b[i] = v ? v->mx[i] : 0.f; }
}
void* cbHullForBsp(physent_t* pe, float* offset) {
    offset[0] = offset[1] = offset[2] = 0.f;
    g_ladderHull.firstclipnode = pe ? pe->info : 0;
    return &g_ladderHull;
}
// PM_LadderMove only needs the ladder's face normal (pointing out toward the player): the thinner horizontal side of the volume.
float cbTraceModel(physent_t* pe, float* start, float*, trace_t* tr) {
    std::memset(tr, 0, sizeof *tr);
    const Box* v = pe ? ladderOf(pe->model) : nullptr;
    if (!v) { tr->fraction = 1.f; return 1.f; }
    const float cx = (v->mn[0] + v->mx[0]) * 0.5f, cy = (v->mn[1] + v->mx[1]) * 0.5f;
    const bool faceX = (v->mx[0] - v->mn[0]) < (v->mx[1] - v->mn[1]);
    tr->fraction = 0.5f;
    if (faceX) tr->plane.normal[0] = start[0] >= cx ? 1.f : -1.f;
    else       tr->plane.normal[1] = start[1] >= cy ? 1.f : -1.f;
    return tr->fraction;
}
int cbFileSize(char*) { return -1; }
// pm_shared reads sound/materials.txt to learn texture -> surface type. We have no texture names, so the table maps the pseudo names the
// map's per-triangle surface letters become ("SRF_M" = metal, ...) back to their letters. The map cfg decides which material is which.
const char kMaterials[] = "C SRF_C\nM SRF_M\nD SRF_D\nV SRF_V\nG SRF_G\nT SRF_T\nS SRF_S\nN SRF_N\n";
byte* cbLoadFile(const char* name, int, int* size) {
    if (!name || std::strcmp(name, "sound/materials.txt") != 0) return nullptr;
    byte* m = static_cast<byte*>(std::malloc(sizeof kMaterials));
    if (!m) return nullptr;
    std::memcpy(m, kMaterials, sizeof kMaterials);
    if (size) *size = int(sizeof kMaterials - 1);
    return m;
}
void cbFreeFile(void* p) { std::free(p); }
char* cbMemfgets(byte* mem, int size, int* pos, char* buf, int bufSize) {
    if (!mem || !pos || *pos >= size || bufSize < 2) return nullptr;
    int n = 0;
    while (*pos < size && n < bufSize - 1) { const char c = char(mem[(*pos)++]); buf[n++] = c; if (c == '\n') break; }
    buf[n] = 0;
    return buf;
}
std::vector<PmGlue::Sound>* g_sink = nullptr;           // the PmGlue whose step() is running collects the sounds pm_shared plays
void cbPlaySound(int, const char* sample, float volume, float attenuation, int, int pitch) {
    if (!g_sink || !sample || !*sample || volume <= 0.f) return;
    if (g_sink->size() < 8) g_sink->push_back({sample, volume, attenuation, pitch});
}
const char* cbTraceTexture(int, float* start, float* end) {
    if (!g_world) return nullptr;
    static char name[] = "SRF_C";
    const char t = g_world->mesh.surfaceBelow(start[0], start[1], start[2], end[2]);
    if (!t) return nullptr;
    name[4] = t;
    return name;
}
void cbPlaybackEvent(int, int, unsigned short, float, float*, float*, float, float, int, int, int, int) {}

movevars_t g_mv;
}  // namespace

struct PmGlue::Impl {
    playermove_t pm;
    std::map<std::string, std::string> info;      // physinfo keys (slj, ...)
    bool autoBhop = false;                         // holding jump re-jumps on landing (no oldbuttons gate)
    float time_ms = 0;
    int actorId = -1;
    std::vector<PmGlue::Sound> sounds;
};

PmGlue::PmGlue() : p_(new Impl) { std::memset(&p_->pm, 0, sizeof p_->pm); }
PmGlue::~PmGlue() { delete p_; }

void PmGlue::init(PmWorld* world, const float* spawn) {
    g_world = world;
    playermove_t& pm = p_->pm;
    g_pm = &pm;

    // CS 1.6 / HL server defaults (the engine normally supplies these from cvars).
    std::memset(&g_mv, 0, sizeof g_mv);
    g_mv.gravity = 800; g_mv.stopspeed = 75; g_mv.maxspeed = 320; g_mv.spectatormaxspeed = 500;
    g_mv.accelerate = 5; g_mv.airaccelerate = 10; g_mv.wateraccelerate = 10;
    g_mv.friction = 4; g_mv.edgefriction = 2; g_mv.waterfriction = 1;
    g_mv.entgravity = 1; g_mv.bounce = 1; g_mv.stepsize = 18; g_mv.maxvelocity = 2000;
    g_mv.zmax = 4096; g_mv.rollangle = 0; g_mv.rollspeed = 200;
    g_mv.footsteps = 1;
    pm.movevars = &g_mv;

    // Player hulls: 0 standing, 1 ducked, 2 point, 3 large
    const float mins[4][3] = {{-16,-16,-36}, {-16,-16,-18}, {0,0,0}, {-32,-32,-32}};
    const float maxs[4][3] = {{16,16,36},    {16,16,18},    {0,0,0}, {32,32,32}};
    std::memcpy(pm.player_mins, mins, sizeof mins);
    std::memcpy(pm.player_maxs, maxs, sizeof maxs);

    pm.PM_Info_ValueForKey = cbInfoValue; pm.PM_Particle = cbParticle;
    pm.PM_TestPlayerPosition = cbTestPos; pm.PM_TestPlayerPositionEx = cbTestPosEx;
    pm.Con_NPrintf = cbNPrintf; pm.Con_DPrintf = cbDPrintf; pm.Con_Printf = cbPrintf;
    pm.Sys_FloatTime = cbTime; pm.PM_StuckTouch = cbStuckTouch;
    pm.PM_PointContents = cbPointContents; pm.PM_TruePointContents = cbTruePointContents;
    pm.PM_HullPointContents = cbHullPointContents;
    pm.PM_PlayerTrace = cbPlayerTrace; pm.PM_PlayerTraceEx = cbPlayerTraceEx;
    pm.PM_TraceLine = cbTraceLine; pm.PM_TraceLineEx = cbTraceLineEx;
    pm.RandomLong = cbRandLong; pm.RandomFloat = cbRandFloat;
    pm.PM_GetModelType = cbModelType; pm.PM_GetModelBounds = cbModelBounds;
    pm.PM_HullForBsp = cbHullForBsp; pm.PM_TraceModel = cbTraceModel;
    pm.COM_FileSize = cbFileSize; pm.COM_LoadFile = cbLoadFile; pm.COM_FreeFile = cbFreeFile;
    pm.memfgets = cbMemfgets; pm.PM_PlaySound = cbPlaySound; pm.PM_TraceTexture = cbTraceTexture;
    pm.PM_PlaybackEventFull = cbPlaybackEvent;

    pm.server = 0; pm.multiplayer = 1; pm.runfuncs = 1;   // runfuncs: pm_shared only plays footstep / jump / landing sounds when it is set
    pm.movetype = MOVETYPE_WALK; pm.usehull = 0;
    pm.gravity = 1.0f; pm.friction = 1.0f;
    pm.maxspeed = pm.clientmaxspeed = 250.0f;    // unarmed / knife run speed until the first setMaxSpeed(); Game and the bots call it every tick with the held weapon's speed (zoomed: its zoom speed)
    pm.view_ofs[2] = 17; pm.onground = -1; pm.deadflag = DEAD_NO;
    pm.flags = FL_CLIENT;
    for (int i = 0; i < 3; ++i) pm.origin[i] = spawn[i];

    // physent 0 = the world
    pm.numphysent = 1; pm.numvisent = 1;
    std::strcpy(pm.physents[0].name, "world");
    pm.physents[0].solid = SOLID_BSP; pm.physents[0].info = 0;
    pm.visents[0] = pm.physents[0];

    PM_Init(&pm);
}

void PmGlue::step(const UserCmd& c, float dt) {
    playermove_t& pm = p_->pm;
    g_pm = &pm; g_self = p_->actorId; g_sink = &p_->sounds;
    p_->time_ms += dt * 1000.f;
    {   // ladders of this map as moveents
        const int n = int(std::min<size_t>(g_world->ladderVols.size(), MAX_MOVEENTS));
        pm.nummoveent = n;
        for (int i = 0; i < n; ++i) {
            physent_t& e = pm.moveents[i];
            std::memset(&e, 0, sizeof e);
            std::strcpy(e.name, "ladder");
            e.model = reinterpret_cast<struct model_s*>(uintptr_t(i + 1)); e.skin = CONTENTS_LADDER; e.info = i; e.solid = SOLID_NOT;
        }
    }

    usercmd_t& u = pm.cmd;
    std::memset(&u, 0, sizeof u);
    u.msec = (byte)std::lround(dt * 1000.f);
    u.viewangles[PITCH] = c.pitch; u.viewangles[YAW] = c.yaw; u.viewangles[ROLL] = 0;
    const float kSpeed = 400.f;                  // cl_forwardspeed/cl_sidespeed
    if (c.walk) {
        // +speed: the client scales the move by cl_movespeedkey (0.52 in CS 1.6). Walk speed = 0.52 x weapon max speed
        // (knife 130, Scout 135); the command magnitude is capped so diagonals are not faster than straight.
        const float k = 0.52f * pm.maxspeed;
        float f = c.forwardmove, s = c.sidemove, m = std::sqrt(f * f + s * s);
        if (m > 1.f) { f /= m; s /= m; }
        u.forwardmove = f * k; u.sidemove = s * k;
    } else {
        u.forwardmove = c.forwardmove * kSpeed;
        u.sidemove = c.sidemove * kSpeed;
    }
    if (c.jump) u.buttons |= IN_JUMP;
    if (c.duck) u.buttons |= IN_DUCK;
    if (c.use)  u.buttons |= IN_USE;
    if (c.fire) u.buttons |= IN_ATTACK;
    if (c.attack2) u.buttons |= IN_ATTACK2;
    if (c.reload) u.buttons |= IN_RELOAD;
    if (c.forwardmove > 0) u.buttons |= IN_FORWARD;
    if (c.forwardmove < 0) u.buttons |= IN_BACK;
    if (c.sidemove > 0) u.buttons |= IN_MOVERIGHT;
    if (c.sidemove < 0) u.buttons |= IN_MOVELEFT;

    if ((p_->autoBhop || c.autoJump) && c.jump && pm.onground != -1) pm.oldbuttons &= ~IN_JUMP;   // autohop: a held jump key jumps again the moment you land (the speed cap still applies)
    pm.time = p_->time_ms;
    pm.frametime = dt;
    for (int i = 0; i < 3; ++i) pm.angles[i] = u.viewangles[i];

    PM_Move(&pm, 0);
    pm.oldbuttons = u.buttons;
}

std::vector<PmGlue::Sound> PmGlue::takeSounds() { std::vector<Sound> v; v.swap(p_->sounds); return v; }

void PmGlue::setOrigin(float x, float y, float z) {
    playermove_t& pm = p_->pm;
    pm.origin[0] = x; pm.origin[1] = y; pm.origin[2] = z;
    pm.velocity[0] = pm.velocity[1] = pm.velocity[2] = 0; pm.onground = -1;
}
void PmGlue::addVelocity(const float dv[3]) {
    playermove_t& pm = p_->pm;
    for (int i = 0; i < 3; ++i) pm.velocity[i] += dv[i];
    if (dv[2] > 0.f && pm.velocity[2] > 0.f) pm.onground = -1;   // PM_CatagorizePosition does the same above 180 up; this also frees small pushes from the floor snap
}
void PmGlue::setPhysinfo(const char* key, const char* value) {
    if (!key || !*key) return;
    p_->info[key] = value ? value : "0";
    std::string str;
    for (const auto& kv : p_->info) str += "\\" + kv.first + "\\" + kv.second;
    std::snprintf(p_->pm.physinfo, sizeof p_->pm.physinfo, "%s", str.c_str());
}
void PmGlue::setAutoBhop(bool on) { p_->autoBhop = on; }
bool PmGlue::autoBhop() const { return p_->autoBhop; }
void PmGlue::setActorId(int id) { p_->actorId = id; }
void PmGlue::setMaxSpeed(float v) { p_->pm.maxspeed = p_->pm.clientmaxspeed = v; }
const float* PmGlue::origin() const { return p_->pm.origin; }
const float* PmGlue::velocity() const { return p_->pm.velocity; }
int PmGlue::waterLevel() const { return p_->pm.waterlevel; }
bool PmGlue::onGround() const { return p_->pm.onground != -1; }
bool PmGlue::ducking() const { return (p_->pm.flags & FL_DUCKING) != 0; }
float PmGlue::viewHeight() const { return p_->pm.view_ofs[2]; }
