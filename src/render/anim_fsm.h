#pragma once

#include <functional>
#include <string>
#include <vector>
#include "render/mdl.h"

namespace mdl {

enum class ParamType { Float, Int, Bool, Trigger };
enum class CondOp { Truthy, Falsy, Gt, Lt, Ge, Le, Eq, Ne };

struct AnimEvent {
    std::string name;
    int mdlEvent = -1;
    std::string options;
    std::string state;
};

class AnimGraph {
public:
    struct Param {
        std::string name;
        ParamType type = ParamType::Float;
        float def = 0;
    };

    struct Cond {
        int param = -1;
        CondOp op = CondOp::Truthy;
        float value = 0;
    };

    struct State {
        std::string name;
        int seq = -1;
        bool loop = false;
        float speed = 1.f;
        int blendParam = -1;
        float blendMin = 0.f, blendMax = 1.f;
        std::string onEnter, onExit;
    };

    struct Transition {
        int from = -1;
        int to = -1;
        float fade = 0.f;
        float exitTime = -1.f;
        bool restart = false;
        std::vector<Cond> conds;
    };

    bool parse(const std::string &text, const Model &model, std::string *err);
    bool load(const std::string &path,
              const Model &model,
              std::string *err,
              const FileReader &rd = FileReader());
    int findParam(const std::string &n) const;
    int findState(const std::string &n) const;

    std::vector<Param> params;
    std::vector<State> states;
    std::vector<Transition> transitions;
    int defaultState = 0;
};

class AnimController {
public:
    void init(const Model *model, const AnimGraph *graph);
    void reset();

    bool setFloat(const std::string &n, float v);

    bool setInt(const std::string &n, int v) {
        return setFloat(n, (float)v);
    }

    bool setBool(const std::string &n, bool v) {
        return setFloat(n, v ? 1.f : 0.f);
    }

    bool trigger(const std::string &n) {
        return setFloat(n, 1.f);
    }

    bool set(int paramIndex, float v);
    float get(const std::string &n) const;

    void setEventCallback(std::function<void(const AnimEvent &)> cb) {
        cb_ = std::move(cb);
    }

    void update(float dt);
    void evaluate(std::vector<Mat34> &bones) const;
    bool forceState(const std::string &name, float fade = 0.f);

    const std::string &stateName() const;

    int stateIndex() const {
        return cur_;
    }

    int sequenceIndex() const;

    float frame() const {
        return frame_;
    }

    float normalizedTime() const;

    bool inTransition() const {
        return prev_ >= 0;
    }

private:
    void enter(int state, float fade);
    void fireEvents(const AnimGraph::State &st, float lo, float hi, bool inclusiveLo);
    float blendOf(const AnimGraph::State &st) const;
    bool condsPass(const AnimGraph::Transition &t) const;

    const Model *model_ = nullptr;
    const AnimGraph *g_ = nullptr;
    std::vector<float> values_;
    int cur_ = -1, prev_ = -1;
    float frame_ = 0, prevFrame_ = 0, fadeT_ = 0, fadeDur_ = 0, lastEventFrame_ = -1;
    std::function<void(const AnimEvent &)> cb_;
};

} // namespace mdl
