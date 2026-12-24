#include "animation/state_machine.hpp"

#include <algorithm>

namespace numen::animation {

Motion Motion::single(std::size_t clip) {
    Motion m;
    m.kind = Kind::Clip;
    m.clip = clip;
    return m;
}

Motion Motion::blend1D(BlendSpace1D space, std::string parameter) {
    Motion m;
    m.kind = Kind::Blend1D;
    m.space1D = std::move(space);
    m.parameterX = std::move(parameter);
    return m;
}

Motion Motion::blend2D(BlendSpace2D space, std::string parameterX, std::string parameterY) {
    Motion m;
    m.kind = Kind::Blend2D;
    m.space2D = std::move(space);
    m.parameterX = std::move(parameterX);
    m.parameterY = std::move(parameterY);
    return m;
}

std::size_t StateMachine::addClip(Clip clip) {
    clips.push_back(std::move(clip));
    return clips.size() - 1;
}

int StateMachine::addState(State state) {
    states.push_back(std::move(state));
    return static_cast<int>(states.size() - 1);
}

void StateMachine::addTransition(Transition transition) { transitions.push_back(std::move(transition)); }

int StateMachine::findState(const std::string &name) const {
    for (std::size_t i = 0; i < states.size(); ++i)
        if (states[i].name == name) return static_cast<int>(i);
    return -1;
}

float StateMachine::parameter(const std::string &name) const {
    auto it = parameters.find(name);
    return it == parameters.end() ? 0 : it->second;
}

float StateMachine::fade() const {
    if (nextState < 0) return 0;
    if (fadeDuration <= 0) return 1;
    return std::min(1.0f, fadeElapsed / fadeDuration);
}

void StateMachine::motionWeights(const Motion &motion, std::vector<MotionWeight> &out) const {
    out.clear();
    switch (motion.kind) {
    case Motion::Kind::Clip: out.push_back({motion.clip, 1}); break;
    case Motion::Kind::Blend1D: motion.space1D.weights(parameter(motion.parameterX), out); break;
    case Motion::Kind::Blend2D:
        motion.space2D.weights({parameter(motion.parameterX), parameter(motion.parameterY)}, out);
        break;
    }
    out.erase(std::remove_if(out.begin(), out.end(), [&](const MotionWeight &w) { return w.motion >= clips.size(); }),
              out.end());
}

float StateMachine::duration(int state) const {
    if (state < 0 || static_cast<std::size_t>(state) >= states.size()) return 0;
    std::vector<MotionWeight> w;
    motionWeights(states[static_cast<std::size_t>(state)].motion, w);
    float d = 0;
    for (const MotionWeight &m : w) d += clips[m.motion].duration * m.weight;
    return d;
}

void StateMachine::start(int state) {
    if (state < 0 || static_cast<std::size_t>(state) >= states.size()) return;
    currentState = state;
    currentPhase = 0;
    nextState = -1;
    fadeElapsed = fadeDuration = 0;
    events.push_back({MachineEvent::Kind::Entered, state, states[static_cast<std::size_t>(state)].name});
}

void StateMachine::advance(int state, float &phase, float dt, float stateWeight) {
    const State &s = states[static_cast<std::size_t>(state)];
    float d = duration(state);
    if (d <= 0) return;
    float p0 = phase;
    float p1 = std::max(0.0f, p0 + dt * s.speed / d);
    if (!s.loop) p1 = std::min(p1, 1.0f);
    phase = p1;
    std::vector<MotionWeight> w;
    motionWeights(s.motion, w);
    if (w.empty()) return;
    auto dominant = std::max_element(w.begin(), w.end(),
                                     [](const MotionWeight &a, const MotionWeight &b) { return a.weight < b.weight; });
    const Clip &c = clips[dominant->motion];
    std::vector<const ClipEvent *> found;
    clipEvents(c, p0 * c.duration, p1 * c.duration, s.loop, found);
    for (const ClipEvent *e : found) events.push_back({MachineEvent::Kind::Clip, state, e->name});
    if (rootJoint < 0) return;
    for (const MotionWeight &m : w) {
        const Clip &mc = clips[m.motion];
        RootMotion r = rootMotion(mc, rootJoint, p0 * mc.duration, p1 * mc.duration, s.loop);
        float k = m.weight * stateWeight;
        accumulated.translation += r.translation * k;
        accumulated.rotation = (quatScale(r.rotation, k) * accumulated.rotation).normalized();
    }
}

bool StateMachine::holds(const Transition &t) const {
    if (t.exitTime >= 0 && currentPhase < t.exitTime) return false;
    for (const Condition &c : t.conditions) {
        float v = parameter(c.parameter);
        switch (c.test) {
        case Condition::Test::Greater:
            if (!(v > c.value)) return false;
            break;
        case Condition::Test::Less:
            if (!(v < c.value)) return false;
            break;
        case Condition::Test::True:
            if (v == 0) return false;
            break;
        case Condition::Test::False:
            if (v != 0) return false;
            break;
        case Condition::Test::Trigger: {
            auto it = triggers.find(c.parameter);
            if (it == triggers.end() || !it->second) return false;
            break;
        }
        }
    }
    return true;
}

void StateMachine::begin(const Transition &t) {
    for (const Condition &c : t.conditions)
        if (c.test == Condition::Test::Trigger) triggers[c.parameter] = false;
    events.push_back({MachineEvent::Kind::Entered, t.to, states[static_cast<std::size_t>(t.to)].name});
    if (t.duration <= 0) {
        events.push_back({MachineEvent::Kind::Exited, currentState, states[static_cast<std::size_t>(currentState)].name});
        currentState = t.to;
        currentPhase = 0;
        return;
    }
    nextState = t.to;
    nextPhase = 0;
    fadeElapsed = 0;
    fadeDuration = t.duration;
}

void StateMachine::update(float dt) {
    if (currentState < 0) return;
    if (nextState >= 0) {
        float alpha = fade();
        advance(currentState, currentPhase, dt, 1 - alpha);
        advance(nextState, nextPhase, dt, alpha);
        fadeElapsed += dt;
        if (fadeElapsed >= fadeDuration) {
            events.push_back({MachineEvent::Kind::Exited, currentState, states[static_cast<std::size_t>(currentState)].name});
            currentState = nextState;
            currentPhase = nextPhase;
            nextState = -1;
            fadeElapsed = fadeDuration = 0;
        }
        return;
    }
    advance(currentState, currentPhase, dt, 1);
    for (const Transition &t : transitions) {
        if (t.to < 0 || static_cast<std::size_t>(t.to) >= states.size()) continue;
        bool from = t.from == currentState || (t.from == Transition::kAnyState && t.to != currentState);
        if (from && holds(t)) {
            begin(t);
            break;
        }
    }
}

void StateMachine::evaluateState(int state, float phase, const Skeleton &skeleton, Pose &pose,
                                 std::vector<float> *weights) const {
    const State &s = states[static_cast<std::size_t>(state)];
    std::vector<MotionWeight> w;
    motionWeights(s.motion, w);
    pose = skeleton.restPose();
    if (weights) weights->clear();
    if (w.empty()) return;
    std::vector<Pose> sampled(w.size(), pose);
    std::vector<const Pose *> pointers;
    std::vector<float> amounts;
    std::vector<float> clipWeights;
    for (std::size_t k = 0; k < w.size(); ++k) {
        const Clip &c = clips[w[k].motion];
        float time = phase * c.duration;
        sampleClip(c, time, s.loop, sampled[k]);
        if (rootJoint >= 0) stripRootMotion(c, rootJoint, sampled[k]);
        pointers.push_back(&sampled[k]);
        amounts.push_back(w[k].weight);
        if (weights) {
            sampleWeights(c, time, s.loop, clipWeights);
            if (weights->size() < clipWeights.size()) weights->resize(clipWeights.size(), 0);
            for (std::size_t i = 0; i < clipWeights.size(); ++i) (*weights)[i] += clipWeights[i] * w[k].weight;
        }
    }
    if (pointers.size() == 1) pose = std::move(sampled[0]);
    else blendPoses(pointers, amounts, pose);
}

void StateMachine::evaluate(const Skeleton &skeleton, Pose &pose, std::vector<float> *weights) const {
    if (currentState < 0) {
        pose = skeleton.restPose();
        if (weights) weights->clear();
        return;
    }
    evaluateState(currentState, currentPhase, skeleton, pose, weights);
    if (nextState < 0) return;
    Pose target;
    std::vector<float> targetWeights;
    evaluateState(nextState, nextPhase, skeleton, target, weights ? &targetWeights : nullptr);
    float alpha = fade();
    blendPoses(pose, target, alpha, pose);
    if (weights) {
        std::size_t n = std::max(weights->size(), targetWeights.size());
        weights->resize(n, 0);
        targetWeights.resize(n, 0);
        for (std::size_t i = 0; i < n; ++i) (*weights)[i] = (*weights)[i] * (1 - alpha) + targetWeights[i] * alpha;
    }
}

RootMotion StateMachine::takeRootMotion() {
    RootMotion r = accumulated;
    accumulated = {};
    return r;
}

std::vector<MachineEvent> StateMachine::takeEvents() {
    std::vector<MachineEvent> taken;
    taken.swap(events);
    return taken;
}

}
