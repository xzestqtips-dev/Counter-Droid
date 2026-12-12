#pragma once
// Data-driven animation state machine for MDL models. The logic lives in a text file (.anim), not in code:
// game code only sets parameters (speed, grounded, fire...) and the graph decides which sequence plays,
// when to crossfade, and when to emit events (sounds, muzzle flash...).
//
// File format (# or // start a comment):
//   param speed float 0              # types: float | int | bool | trigger   (optional default)
//   param fire trigger               # trigger = true for one update(), consumed by it
//   default idle                     # start state (first state if omitted)
//   state idle   seq=idle1 loop      # seq= sequence name in the MDL; loop|once overrides the sequence flag
//   state run    seq=run speed=1.2 blend=speed blendmin=0 blendmax=250   # blend= maps a param onto multi-blend sequences
//   state shoot  seq=shoot1 once on_enter=sfx_shoot on_exit=shoot_done   # on_enter/on_exit emit named events
//   transition idle run   fade=0.15 if speed > 10 && grounded    # conditions joined with &&
//   transition any  shoot fade=0.03 restart if fire              # 'any' = from every state; restart allows self-transition
//   transition shoot idle exit fade=0.1                          # exit = wait for the state to finish; exittime=0.7 = at 70%
//   Conditions: name | !name | name OP number   with OP in > < >= <= == !=   (true/false accepted as numbers)
// Transitions are checked in file order, at most one fires per update().
// MDL sequence events are forwarded as AnimEvent{name="mdl", mdlEvent=id, options}.
#include <functional>
#include <string>
#include <vector>
#include "render/mdl.h"

namespace mdl {

enum class ParamType { Float, Int, Bool, Trigger };
enum class CondOp { Truthy, Falsy, Gt, Lt, Ge, Le, Eq, Ne };

struct AnimEvent {
    std::string name;            // on_enter/on_exit name, or "mdl" for events baked into the MDL sequence
    int mdlEvent = -1;           // MDL event id (name == "mdl")
    std::string options;         // MDL event options string
    std::string state;           // state that produced it
};

class AnimGraph {
public:
    struct Param { std::string name; ParamType type = ParamType::Float; float def = 0; };
    struct Cond { int param = -1; CondOp op = CondOp::Truthy; float value = 0; };
    struct State {
        std::string name; int seq = -1; bool loop = false; float speed = 1.f;
        int blendParam = -1; float blendMin = 0.f, blendMax = 1.f;
        std::string onEnter, onExit;
    };
    struct Transition {
        int from = -1;           // -1 = any
        int to = -1;
        float fade = 0.f;
        float exitTime = -1.f;   // <0: no time requirement
        bool restart = false;
        std::vector<Cond> conds;
    };

    bool parse(const std::string& text, const Model& model, std::string* err);
    bool load(const std::string& path, const Model& model, std::string* err, const FileReader& rd = FileReader());
    int findParam(const std::string& n) const;
    int findState(const std::string& n) const;

    std::vector<Param> params;
    std::vector<State> states;
    std::vector<Transition> transitions;
    int defaultState = 0;
};

class AnimController {
public:
    void init(const Model* model, const AnimGraph* graph);     // both must outlive the controller
    void reset();                                              // back to the default state, params to defaults

    // Parameters. Return false if the graph has no such parameter (so one game can drive many graphs).
    bool setFloat(const std::string& n, float v);
    bool setInt(const std::string& n, int v) { return setFloat(n, (float)v); }
    bool setBool(const std::string& n, bool v) { return setFloat(n, v ? 1.f : 0.f); }
    bool trigger(const std::string& n) { return setFloat(n, 1.f); }
    bool set(int paramIndex, float v);                         // fast path with a cached index
    float get(const std::string& n) const;

    void setEventCallback(std::function<void(const AnimEvent&)> cb) { cb_ = std::move(cb); }
    void update(float dt);                                     // advance time, run transitions
    void evaluate(std::vector<Mat34>& bones) const;            // model-space pose (crossfaded while transitioning)
    bool forceState(const std::string& name, float fade = 0.f);

    const std::string& stateName() const;
    int stateIndex() const { return cur_; }
    int sequenceIndex() const;
    float frame() const { return frame_; }
    float normalizedTime() const;
    bool inTransition() const { return prev_ >= 0; }

private:
    void enter(int state, float fade);
    void fireEvents(const AnimGraph::State& st, float lo, float hi, bool inclusiveLo);
    float blendOf(const AnimGraph::State& st) const;
    bool condsPass(const AnimGraph::Transition& t) const;

    const Model* model_ = nullptr;
    const AnimGraph* g_ = nullptr;
    std::vector<float> values_;
    int cur_ = -1, prev_ = -1;
    float frame_ = 0, prevFrame_ = 0, fadeT_ = 0, fadeDur_ = 0, lastEventFrame_ = -1;
    std::function<void(const AnimEvent&)> cb_;
};

} // namespace mdl
