#pragma once

#include "animation/blend.hpp"
#include "animation/clip.hpp"
#include "animation/skeleton.hpp"

#include <map>
#include <string>
#include <vector>

namespace numen::animation {

struct Motion {
    enum class Kind { Clip, Blend1D, Blend2D };

    Kind kind = Kind::Clip;
    std::size_t clip = 0;
    BlendSpace1D space1D;
    BlendSpace2D space2D;
    std::string parameterX;
    std::string parameterY;

    static Motion single(std::size_t clip);
    static Motion blend1D(BlendSpace1D space, std::string parameter);
    static Motion blend2D(BlendSpace2D space, std::string parameterX, std::string parameterY);
};

struct State {
    std::string name;
    Motion motion;
    float speed = 1;
    bool loop = true;
};

struct Condition {
    enum class Test { Greater, Less, True, False, Trigger };

    std::string parameter;
    Test test = Test::True;
    float value = 0;
};

struct Transition {
    static constexpr int kAnyState = -1;

    int from = kAnyState;
    int to = 0;
    std::vector<Condition> conditions;
    float exitTime = -1;
    float duration = 0.2f;
};

struct MachineEvent {
    enum class Kind { Entered, Exited, Clip };

    Kind kind = Kind::Entered;
    int state = -1;
    std::string name;
    bool operator==(const MachineEvent &) const = default;
};

class StateMachine {
public:
    std::size_t addClip(Clip clip);
    int addState(State state);
    void addTransition(Transition transition);
    const Clip &clip(std::size_t index) const { return clips[index]; }
    const State &state(int index) const { return states[static_cast<std::size_t>(index)]; }
    int findState(const std::string &name) const;

    void setFloat(const std::string &name, float value) { parameters[name] = value; }
    void setBool(const std::string &name, bool value) { parameters[name] = value ? 1.0f : 0.0f; }
    void setTrigger(const std::string &name) { triggers[name] = true; }
    float parameter(const std::string &name) const;

    void start(int state);
    void update(float dt);
    void evaluate(const Skeleton &skeleton, Pose &pose, std::vector<float> *weights = nullptr) const;

    int current() const { return currentState; }
    int next() const { return nextState; }
    float fade() const;
    float normalizedTime() const { return currentPhase; }
    float duration(int state) const;

    void setRootMotion(int joint) { rootJoint = joint; }
    RootMotion takeRootMotion();
    std::vector<MachineEvent> takeEvents();

private:
    void motionWeights(const Motion &motion, std::vector<MotionWeight> &out) const;
    void advance(int state, float &phase, float dt, float stateWeight);
    bool holds(const Transition &t) const;
    void begin(const Transition &t);
    void evaluateState(int state, float phase, const Skeleton &skeleton, Pose &pose, std::vector<float> *weights) const;

    std::vector<Clip> clips;
    std::vector<State> states;
    std::vector<Transition> transitions;
    std::map<std::string, float> parameters;
    std::map<std::string, bool> triggers;
    std::vector<MachineEvent> events;
    int currentState = -1;
    int nextState = -1;
    float currentPhase = 0;
    float nextPhase = 0;
    float fadeElapsed = 0;
    float fadeDuration = 0;
    int rootJoint = -1;
    RootMotion accumulated;
};

}
