#include "render/anim_fsm.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace mdl {
namespace {
std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::vector<std::string> tokens(const std::string &s) {
    std::vector<std::string> t;
    std::istringstream is(s);
    std::string w;
    while (is >> w) {
        t.push_back(w);
    }
    return t;
}

bool parseNum(const std::string &s, float &out) {
    if (s == "true") {
        out = 1.f;
        return true;
    }
    if (s == "false") {
        out = 0.f;
        return true;
    }
    if (s.empty()) {
        return false;
    }
    char *end = nullptr;
    double v = std::strtod(s.c_str(), &end);
    if (end == s.c_str() || *end) {
        return false;
    }
    out = (float)v;
    return true;
}

std::string lineErr(int line, const std::string &msg) {
    return "line " + std::to_string(line) + ": " + msg;
}

struct RawCond {
    std::string param;
    CondOp op = CondOp::Truthy;
    float value = 0;
};

struct RawTrans {
    int line;
    std::string from, to;
    AnimGraph::Transition t;
    std::vector<RawCond> conds;
};
} // namespace

int AnimGraph::findParam(const std::string &n) const {
    for (size_t i = 0; i < params.size(); ++i) {
        if (params[i].name == n) {
            return (int)i;
        }
    }
    return -1;
}

int AnimGraph::findState(const std::string &n) const {
    for (size_t i = 0; i < states.size(); ++i) {
        if (states[i].name == n) {
            return (int)i;
        }
    }
    return -1;
}

bool AnimGraph::load(const std::string &path,
                     const Model &model,
                     std::string *err,
                     const FileReader &rdr) {
    FileReader reader = rdr ? rdr : defaultFileReader();
    std::vector<uint8_t> data;
    if (!reader(path, data)) {
        if (err) {
            *err = "cannot read " + path;
        }
        return false;
    }
    return parse(std::string(data.begin(), data.end()), model, err);
}

bool AnimGraph::parse(const std::string &text, const Model &model, std::string *err) {
    params.clear();
    states.clear();
    transitions.clear();
    defaultState = 0;
    std::string defaultName;
    int defaultLine = 0;
    std::vector<RawTrans> raws;
    auto bad = [&](int line, const std::string &m) {
        if (err) {
            *err = lineErr(line, m);
        }
        return false;
    };

    std::istringstream in(text);
    std::string raw;
    int line = 0;
    while (std::getline(in, raw)) {
        ++line;
        size_t c = raw.find('#');
        if (c != std::string::npos) {
            raw.resize(c);
        }
        c = raw.find("//");
        if (c != std::string::npos) {
            raw.resize(c);
        }
        raw = trim(raw);
        if (raw.empty()) {
            continue;
        }
        std::vector<std::string> tk = tokens(raw);
        const std::string &kw = tk[0];

        if (kw == "param") {
            if (tk.size() < 3 || tk.size() > 4) {
                return bad(line, "usage: param NAME float|int|bool|trigger [default]");
            }
            Param p;
            p.name = tk[1];
            if (findParam(p.name) >= 0) {
                return bad(line, "duplicate parameter '" + p.name + "'");
            }
            if (tk[2] == "float") {
                p.type = ParamType::Float;
            } else if (tk[2] == "int") {
                p.type = ParamType::Int;
            } else if (tk[2] == "bool") {
                p.type = ParamType::Bool;
            } else if (tk[2] == "trigger") {
                p.type = ParamType::Trigger;
            } else {
                return bad(line, "unknown parameter type '" + tk[2] + "'");
            }
            if (tk.size() == 4 && !parseNum(tk[3], p.def)) {
                return bad(line, "bad default value '" + tk[3] + "'");
            }
            params.push_back(p);
        } else if (kw == "default") {
            if (tk.size() != 2) {
                return bad(line, "usage: default STATE");
            }
            defaultName = tk[1];
            defaultLine = line;
        } else if (kw == "state") {
            if (tk.size() < 3) {
                return bad(line, "usage: state NAME seq=SEQUENCE [options]");
            }
            State s;
            s.name = tk[1];
            if (findState(s.name) >= 0) {
                return bad(line, "duplicate state '" + s.name + "'");
            }
            bool haveSeq = false, loopSet = false;
            std::string blendName;
            for (size_t i = 2; i < tk.size(); ++i) {
                size_t eq = tk[i].find('=');
                std::string k = eq == std::string::npos ? tk[i] : tk[i].substr(0, eq);
                std::string v = eq == std::string::npos ? std::string() : tk[i].substr(eq + 1);
                if (k == "seq") {
                    s.seq = model.findSequence(v);
                    if (s.seq < 0) {
                        return bad(line, "model has no sequence '" + v + "'");
                    }
                    haveSeq = true;
                } else if (k == "loop") {
                    s.loop = true;
                    loopSet = true;
                } else if (k == "once") {
                    s.loop = false;
                    loopSet = true;
                } else if (k == "speed") {
                    if (!parseNum(v, s.speed)) {
                        return bad(line, "bad speed '" + v + "'");
                    }
                } else if (k == "blend") {
                    blendName = v;
                } else if (k == "blendmin") {
                    if (!parseNum(v, s.blendMin)) {
                        return bad(line, "bad blendmin");
                    }
                } else if (k == "blendmax") {
                    if (!parseNum(v, s.blendMax)) {
                        return bad(line, "bad blendmax");
                    }
                } else if (k == "on_enter") {
                    s.onEnter = v;
                } else if (k == "on_exit") {
                    s.onExit = v;
                } else {
                    return bad(line, "unknown state option '" + k + "'");
                }
            }
            if (!haveSeq) {
                return bad(line, "state '" + s.name + "' needs seq=");
            }
            if (!loopSet) {
                s.loop = model.sequences()[s.seq].looping();
            }
            if (!blendName.empty()) {
                s.blendParam = findParam(blendName);
                if (s.blendParam < 0) {
                    return bad(line,
                               "blend= refers to unknown parameter '" + blendName +
                                   "' (declare params first)");
                }
                if (s.blendMax == s.blendMin) {
                    return bad(line, "blendmin and blendmax must differ");
                }
            }
            states.push_back(s);
        } else if (kw == "transition") {
            if (tk.size() < 3) {
                return bad(line,
                           "usage: transition FROM TO [fade=S] [exit|exittime=F] [restart] [if "
                           "COND && COND]");
            }
            RawTrans rt;
            rt.line = line;
            rt.from = tk[1];
            rt.to = tk[2];
            size_t ifAt = tk.size();
            for (size_t i = 3; i < tk.size(); ++i) {
                if (tk[i] == "if") {
                    ifAt = i;
                    break;
                }
            }
            for (size_t i = 3; i < ifAt; ++i) {
                size_t eq = tk[i].find('=');
                std::string k = eq == std::string::npos ? tk[i] : tk[i].substr(0, eq);
                std::string v = eq == std::string::npos ? std::string() : tk[i].substr(eq + 1);
                if (k == "fade") {
                    if (!parseNum(v, rt.t.fade) || rt.t.fade < 0) {
                        return bad(line, "bad fade '" + v + "'");
                    }
                } else if (k == "exit") {
                    rt.t.exitTime = 1.f;
                } else if (k == "exittime") {
                    if (!parseNum(v, rt.t.exitTime) || rt.t.exitTime < 0) {
                        return bad(line, "bad exittime '" + v + "'");
                    }
                } else if (k == "restart") {
                    rt.t.restart = true;
                } else {
                    return bad(line, "unknown transition option '" + k + "'");
                }
            }
            if (ifAt < tk.size()) {
                std::string cond;
                for (size_t i = ifAt + 1; i < tk.size(); ++i) {
                    cond += tk[i] + " ";
                }
                if (trim(cond).empty()) {
                    return bad(line, "'if' needs a condition");
                }
                size_t pos = 0;
                while (pos <= cond.size()) {
                    size_t and_ = cond.find("&&", pos);
                    std::string part = trim(cond.substr(
                        pos, and_ == std::string::npos ? std::string::npos : and_ - pos));
                    if (part.empty()) {
                        return bad(line, "empty condition");
                    }
                    RawCond rc;

                    static const struct {
                        const char *s;
                        CondOp op;
                    } ops[] = {{">=", CondOp::Ge},
                               {"<=", CondOp::Le},
                               {"==", CondOp::Eq},
                               {"!=", CondOp::Ne},
                               {">", CondOp::Gt},
                               {"<", CondOp::Lt}};

                    bool found = false;
                    for (auto &o : ops) {
                        size_t at = part.find(o.s);
                        if (at == std::string::npos) {
                            continue;
                        }
                        rc.param = trim(part.substr(0, at));
                        rc.op = o.op;
                        if (!parseNum(trim(part.substr(at + std::string(o.s).size())), rc.value)) {
                            return bad(line, "bad number in condition '" + part + "'");
                        }
                        found = true;
                        break;
                    }
                    if (!found) {
                        if (part[0] == '!') {
                            rc.op = CondOp::Falsy;
                            rc.param = trim(part.substr(1));
                        } else {
                            rc.op = CondOp::Truthy;
                            rc.param = part;
                        }
                    }
                    if (rc.param.empty() || rc.param.find_first_of(" \t") != std::string::npos) {
                        return bad(line, "bad condition '" + part + "'");
                    }
                    rt.conds.push_back(rc);
                    if (and_ == std::string::npos) {
                        break;
                    }
                    pos = and_ + 2;
                }
            }
            if (rt.conds.empty() && rt.t.exitTime < 0) {
                return bad(line, "transition needs 'if ...' or 'exit' (it would fire every frame)");
            }
            raws.push_back(std::move(rt));
        } else {
            return bad(line, "unknown keyword '" + kw + "'");
        }
    }
    if (states.empty()) {
        return bad(line, "graph has no states");
    }
    if (!defaultName.empty()) {
        defaultState = findState(defaultName);
        if (defaultState < 0) {
            return bad(defaultLine, "default state '" + defaultName + "' does not exist");
        }
    }
    for (RawTrans &rt : raws) {
        if (rt.from == "any") {
            rt.t.from = -1;
        } else if ((rt.t.from = findState(rt.from)) < 0) {
            return bad(rt.line, "unknown state '" + rt.from + "'");
        }
        if ((rt.t.to = findState(rt.to)) < 0) {
            return bad(rt.line, "unknown state '" + rt.to + "'");
        }
        for (const RawCond &rc : rt.conds) {
            Cond c;
            c.param = findParam(rc.param);
            c.op = rc.op;
            c.value = rc.value;
            if (c.param < 0) {
                return bad(rt.line, "unknown parameter '" + rc.param + "'");
            }
            rt.t.conds.push_back(c);
        }
        transitions.push_back(rt.t);
    }
    return true;
}

void AnimController::init(const Model *model, const AnimGraph *graph) {
    model_ = model;
    g_ = graph;
    reset();
}

void AnimController::reset() {
    values_.assign(g_ ? g_->params.size() : 0, 0.f);
    if (g_) {
        for (size_t i = 0; i < g_->params.size(); ++i) {
            values_[i] = g_->params[i].def;
        }
    }
    prev_ = -1;
    fadeT_ = fadeDur_ = 0;
    frame_ = 0;
    lastEventFrame_ = -1;
    cur_ =
        (g_ && !g_->states.empty()) ? std::min(g_->defaultState, (int)g_->states.size() - 1) : -1;
}

bool AnimController::set(int i, float v) {
    if (!g_ || i < 0 || i >= (int)values_.size()) {
        return false;
    }
    values_[i] = g_->params[i].type == ParamType::Int ? std::round(v) : v;
    return true;
}

bool AnimController::setFloat(const std::string &n, float v) {
    return g_ && set(g_->findParam(n), v);
}

float AnimController::get(const std::string &n) const {
    int i = g_ ? g_->findParam(n) : -1;
    return i >= 0 ? values_[i] : 0.f;
}

const std::string &AnimController::stateName() const {
    static const std::string none;
    return (g_ && cur_ >= 0) ? g_->states[cur_].name : none;
}

int AnimController::sequenceIndex() const {
    return (g_ && cur_ >= 0) ? g_->states[cur_].seq : -1;
}

float AnimController::normalizedTime() const {
    if (!g_ || cur_ < 0) {
        return 0.f;
    }
    int nf = model_->sequences()[g_->states[cur_].seq].numFrames;
    return nf <= 1 ? 1.f : std::min(frame_ / (float)(nf - 1), 1.f);
}

float AnimController::blendOf(const AnimGraph::State &st) const {
    if (st.blendParam < 0) {
        return 0.f;
    }
    float t = (values_[st.blendParam] - st.blendMin) / (st.blendMax - st.blendMin);
    return std::min(std::max(t, 0.f), 1.f);
}

void AnimController::fireEvents(const AnimGraph::State &st, float lo, float hi, bool inclusiveLo) {
    if (!cb_) {
        return;
    }
    for (const SeqEvent &e : model_->sequences()[st.seq].events) {
        float f = (float)e.frame;
        if ((inclusiveLo ? f >= lo : f > lo) && f <= hi) {
            cb_({"mdl", e.event, e.options, st.name});
        }
    }
}

void AnimController::enter(int state, float fade) {
    if (cb_ && cur_ >= 0 && !g_->states[cur_].onExit.empty()) {
        cb_({g_->states[cur_].onExit, -1, "", g_->states[cur_].name});
    }
    if (fade > 0.f && cur_ >= 0) {
        prev_ = cur_;
        prevFrame_ = frame_;
        fadeT_ = 0.f;
        fadeDur_ = fade;
    } else {
        prev_ = -1;
    }
    cur_ = state;
    frame_ = 0.f;
    lastEventFrame_ = -1.f;
    if (cb_ && !g_->states[cur_].onEnter.empty()) {
        cb_({g_->states[cur_].onEnter, -1, "", g_->states[cur_].name});
    }
}

bool AnimController::forceState(const std::string &name, float fade) {
    int s = g_ ? g_->findState(name) : -1;
    if (s < 0) {
        return false;
    }
    enter(s, fade);
    return true;
}

bool AnimController::condsPass(const AnimGraph::Transition &t) const {
    for (const AnimGraph::Cond &c : t.conds) {
        float v = values_[c.param];
        bool ok = false;
        switch (c.op) {
        case CondOp::Truthy:
            ok = v != 0.f;
            break;
        case CondOp::Falsy:
            ok = v == 0.f;
            break;
        case CondOp::Gt:
            ok = v > c.value;
            break;
        case CondOp::Lt:
            ok = v < c.value;
            break;
        case CondOp::Ge:
            ok = v >= c.value;
            break;
        case CondOp::Le:
            ok = v <= c.value;
            break;
        case CondOp::Eq:
            ok = std::fabs(v - c.value) < 1e-4f;
            break;
        case CondOp::Ne:
            ok = std::fabs(v - c.value) >= 1e-4f;
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return true;
}

void AnimController::update(float dt) {
    if (!g_ || !model_ || cur_ < 0) {
        return;
    }
    dt = std::max(dt, 0.f);
    const AnimGraph::State &st = g_->states[cur_];
    const Sequence &sq = model_->sequences()[st.seq];
    const float last = (float)std::max(sq.numFrames - 1, 0);

    frame_ += dt * sq.fps * st.speed;
    bool wrapped = false;
    if (frame_ > last) {
        if (st.loop && last > 0) {
            frame_ = std::fmod(frame_, last + 1.f);
            wrapped = true;
        } else {
            frame_ = last;
        }
    }
    if (wrapped) {
        fireEvents(st, lastEventFrame_, last, false);
        fireEvents(st, 0.f, frame_, true);
    } else {
        fireEvents(st, lastEventFrame_, frame_, false);
    }
    lastEventFrame_ = frame_;

    if (prev_ >= 0) {
        const AnimGraph::State &ps = g_->states[prev_];
        const Sequence &psq = model_->sequences()[ps.seq];
        float pl = (float)std::max(psq.numFrames - 1, 0);
        prevFrame_ += dt * psq.fps * ps.speed;
        if (prevFrame_ > pl) {
            prevFrame_ = (ps.loop && pl > 0) ? std::fmod(prevFrame_, pl + 1.f) : pl;
        }
        fadeT_ += dt;
        if (fadeT_ >= fadeDur_) {
            prev_ = -1;
        }
    }

    const float norm = normalizedTime();
    for (const AnimGraph::Transition &t : g_->transitions) {
        if (t.from >= 0 && t.from != cur_) {
            continue;
        }
        if (t.to == cur_ && !t.restart) {
            continue;
        }
        if (t.exitTime >= 0.f) {
            bool timeOk = (wrapped && t.exitTime <= 1.f) || norm >= t.exitTime - 1e-4f;
            if (!timeOk) {
                continue;
            }
        }
        if (!condsPass(t)) {
            continue;
        }
        enter(t.to, t.fade);
        break;
    }
    for (size_t i = 0; i < values_.size(); ++i) {
        if (g_->params[i].type == ParamType::Trigger) {
            values_[i] = 0.f;
        }
    }
}

void AnimController::evaluate(std::vector<Mat34> &bones) const {
    if (!g_ || !model_ || cur_ < 0) {
        if (model_) {
            model_->pose(-1, 0.f, bones);
        }
        return;
    }
    const AnimGraph::State &st = g_->states[cur_];
    if (prev_ >= 0 && fadeDur_ > 0.f) {
        float t = std::min(fadeT_ / fadeDur_, 1.f);
        t = t * t * (3.f - 2.f * t);
        const AnimGraph::State &ps = g_->states[prev_];
        model_->poseMix(ps.seq, prevFrame_, blendOf(ps), st.seq, frame_, blendOf(st), t, bones);
    } else {
        model_->pose(st.seq, frame_, bones, blendOf(st));
    }
}

} // namespace mdl
