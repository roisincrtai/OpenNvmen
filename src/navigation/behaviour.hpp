#pragma once

#include "result.hpp"
#include "value.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace numen::navigation {

enum class BehaviourStatus : std::uint8_t { Success, Failure, Running };

class Blackboard {
public:
    void set(std::string_view key, Value value);
    const Value *find(std::string_view key) const;
    bool has(std::string_view key) const { return find(key) != nullptr; }
    bool erase(std::string_view key);
    void clear();
    double number(std::string_view key, double fallback = 0) const;
    bool flag(std::string_view key, bool fallback = false) const;
    std::string text(std::string_view key, std::string_view fallback = {}) const;
    std::size_t size() const { return values_.size(); }
    std::uint64_t version() const { return version_; }

private:
    std::unordered_map<std::string, Value> values_;
    std::uint64_t version_ = 0;
};

struct BehaviourContext {
    Blackboard &blackboard;
    float seconds = 0;
    float time = 0;
    void *user = nullptr;
};

class BehaviourNode {
public:
    virtual ~BehaviourNode() = default;

    BehaviourStatus tick(BehaviourContext &context);
    void abort(BehaviourContext &context);
    bool running() const { return running_; }
    BehaviourStatus last() const { return last_; }
    virtual std::size_t childCount() const { return 0; }
    virtual BehaviourNode *child(std::size_t) const { return nullptr; }
    BehaviourNode *find(std::string_view name);

    std::string name;

protected:
    virtual void enter(BehaviourContext &) {}
    virtual BehaviourStatus update(BehaviourContext &context) = 0;
    virtual void exit(BehaviourContext &, bool) {}

private:
    bool running_ = false;
    BehaviourStatus last_ = BehaviourStatus::Failure;
};

using BehaviourPtr = std::unique_ptr<BehaviourNode>;
using ActionFunction = std::function<BehaviourStatus(BehaviourContext &)>;
using ConditionFunction = std::function<bool(BehaviourContext &)>;
using ScoreFunction = std::function<float(BehaviourContext &)>;

class Composite : public BehaviourNode {
public:
    Composite &add(BehaviourPtr node);
    std::size_t childCount() const override { return children_.size(); }
    BehaviourNode *child(std::size_t i) const override { return i < children_.size() ? children_[i].get() : nullptr; }

protected:
    void abortFrom(BehaviourContext &context, std::size_t first);
    std::vector<BehaviourPtr> children_;
};

class Sequence : public Composite {
public:
    explicit Sequence(bool memory = true) : memory_(memory) {}

protected:
    void enter(BehaviourContext &) override { index_ = 0; }
    BehaviourStatus update(BehaviourContext &context) override;
    void exit(BehaviourContext &context, bool) override { abortFrom(context, 0); }

private:
    bool memory_;
    std::size_t index_ = 0;
};

class Selector : public Composite {
public:
    explicit Selector(bool memory = true) : memory_(memory) {}

protected:
    void enter(BehaviourContext &) override { index_ = 0; }
    BehaviourStatus update(BehaviourContext &context) override;
    void exit(BehaviourContext &context, bool) override { abortFrom(context, 0); }

private:
    bool memory_;
    std::size_t index_ = 0;
};

class Parallel : public Composite {
public:
    Parallel(std::size_t successes = 0, std::size_t failures = 1) : successes_(successes), failures_(failures) {}

protected:
    void enter(BehaviourContext &) override;
    BehaviourStatus update(BehaviourContext &context) override;
    void exit(BehaviourContext &context, bool) override { abortFrom(context, 0); }

private:
    std::size_t successes_;
    std::size_t failures_;
    std::vector<BehaviourStatus> results_;
};

class UtilitySelector : public Composite {
public:
    explicit UtilitySelector(float inertia = 0) : inertia_(inertia) {}
    UtilitySelector &add(BehaviourPtr node, ScoreFunction score);
    std::size_t chosen() const { return current_; }
    const std::vector<float> &scores() const { return scores_; }

protected:
    void enter(BehaviourContext &) override { current_ = SIZE_MAX; }
    BehaviourStatus update(BehaviourContext &context) override;
    void exit(BehaviourContext &context, bool) override { abortFrom(context, 0); }

private:
    float inertia_;
    std::vector<ScoreFunction> scorers_;
    std::vector<float> scores_;
    std::size_t current_ = SIZE_MAX;
};

class Decorator : public BehaviourNode {
public:
    explicit Decorator(BehaviourPtr child) : child_(std::move(child)) {}
    std::size_t childCount() const override { return child_ ? 1 : 0; }
    BehaviourNode *child(std::size_t i) const override { return i == 0 ? child_.get() : nullptr; }

protected:
    void exit(BehaviourContext &context, bool) override {
        if (child_) child_->abort(context);
    }
    BehaviourPtr child_;
};

class Inverter : public Decorator {
public:
    using Decorator::Decorator;

protected:
    BehaviourStatus update(BehaviourContext &context) override;
};

class ForceResult : public Decorator {
public:
    ForceResult(BehaviourPtr child, BehaviourStatus result) : Decorator(std::move(child)), result_(result) {}

protected:
    BehaviourStatus update(BehaviourContext &context) override;

private:
    BehaviourStatus result_;
};

class Repeat : public Decorator {
public:
    Repeat(BehaviourPtr child, int count = -1, bool stopOnFailure = true) : Decorator(std::move(child)), count_(count), stop_(stopOnFailure) {}

protected:
    void enter(BehaviourContext &) override { done_ = 0; }
    BehaviourStatus update(BehaviourContext &context) override;

private:
    int count_;
    bool stop_;
    int done_ = 0;
};

class Retry : public Decorator {
public:
    Retry(BehaviourPtr child, int attempts) : Decorator(std::move(child)), attempts_(attempts) {}

protected:
    void enter(BehaviourContext &) override { tried_ = 0; }
    BehaviourStatus update(BehaviourContext &context) override;

private:
    int attempts_;
    int tried_ = 0;
};

class Timeout : public Decorator {
public:
    Timeout(BehaviourPtr child, float seconds) : Decorator(std::move(child)), limit_(seconds) {}

protected:
    void enter(BehaviourContext &) override { elapsed_ = 0; }
    BehaviourStatus update(BehaviourContext &context) override;

private:
    float limit_;
    float elapsed_ = 0;
};

class Cooldown : public Decorator {
public:
    Cooldown(BehaviourPtr child, float seconds) : Decorator(std::move(child)), seconds_(seconds) {}

protected:
    BehaviourStatus update(BehaviourContext &context) override;

private:
    float seconds_;
    float ready_ = -INFINITY;
};

class Guard : public Decorator {
public:
    Guard(BehaviourPtr condition, BehaviourPtr child) : Decorator(std::move(child)), condition_(std::move(condition)) {}

protected:
    BehaviourStatus update(BehaviourContext &context) override;

private:
    BehaviourPtr condition_;
};

class Action : public BehaviourNode {
public:
    explicit Action(ActionFunction run) : run_(std::move(run)) {}

protected:
    BehaviourStatus update(BehaviourContext &context) override { return run_ ? run_(context) : BehaviourStatus::Failure; }

private:
    ActionFunction run_;
};

class Condition : public BehaviourNode {
public:
    explicit Condition(ConditionFunction test) : test_(std::move(test)) {}

protected:
    BehaviourStatus update(BehaviourContext &context) override {
        return test_ && test_(context) ? BehaviourStatus::Success : BehaviourStatus::Failure;
    }

private:
    ConditionFunction test_;
};

class Wait : public BehaviourNode {
public:
    explicit Wait(float seconds) : seconds_(seconds) {}

protected:
    void enter(BehaviourContext &) override { elapsed_ = 0; }
    BehaviourStatus update(BehaviourContext &context) override;

private:
    float seconds_;
    float elapsed_ = 0;
};

class SetValue : public BehaviourNode {
public:
    SetValue(std::string key, Value value) : key_(std::move(key)), value_(std::move(value)) {}

protected:
    BehaviourStatus update(BehaviourContext &context) override;

private:
    std::string key_;
    Value value_;
};

enum class Comparison : std::uint8_t { Equal, NotEqual, Less, LessOrEqual, Greater, GreaterOrEqual, Exists };

class Compare : public BehaviourNode {
public:
    Compare(std::string key, Comparison op, Value value) : key_(std::move(key)), op_(op), value_(std::move(value)) {}

protected:
    BehaviourStatus update(BehaviourContext &context) override;

private:
    std::string key_;
    Comparison op_;
    Value value_;
};

struct Curve {
    enum class Shape : std::uint8_t { Linear, Power, Logistic, Step };
    Shape shape = Shape::Linear;
    float slope = 1;
    float exponent = 2;
    float midpoint = 0.5f;
    float offset = 0;
    bool invert = false;

    float evaluate(float x) const;
};

struct Consideration {
    std::string key;
    ScoreFunction input;
    float low = 0;
    float high = 1;
    Curve curve;

    float score(BehaviourContext &context) const;
};

ScoreFunction utilityScore(std::vector<Consideration> considerations, float weight = 1);

class BehaviourTree {
public:
    BehaviourTree() = default;
    explicit BehaviourTree(BehaviourPtr root) : root_(std::move(root)) {}

    BehaviourStatus tick(Blackboard &blackboard, float seconds, void *user = nullptr);
    void abort(Blackboard &blackboard);
    BehaviourNode *root() const { return root_.get(); }
    BehaviourNode *find(std::string_view name) const { return root_ ? root_->find(name) : nullptr; }
    float time() const { return time_; }

private:
    BehaviourPtr root_;
    float time_ = 0;
};

class StateMachine {
public:
    enum class When : std::uint8_t { Always, OnSuccess, OnFailure, OnDone };

    int addState(std::string name, BehaviourPtr behaviour = nullptr, bool final = false);
    void onEnter(int state, std::function<void(BehaviourContext &)> run);
    void onExit(int state, std::function<void(BehaviourContext &)> run);
    void addTransition(int from, int to, BehaviourPtr condition = nullptr, When when = When::Always, float after = 0, int priority = 0);
    void setInitial(int state) { initial_ = state; }
    int find(std::string_view name) const;

    void start(BehaviourContext &context, int state = -1);
    BehaviourStatus update(BehaviourContext &context);
    void stop(BehaviourContext &context);
    int current() const { return current_; }
    std::string_view currentName() const;
    float timeInState() const { return elapsed_; }
    bool finished() const;
    std::size_t changes() const { return changes_; }

private:
    struct State {
        std::string name;
        BehaviourPtr behaviour;
        bool final = false;
        std::function<void(BehaviourContext &)> enter;
        std::function<void(BehaviourContext &)> exit;
    };
    struct Transition {
        int from;
        int to;
        BehaviourPtr condition;
        When when;
        float after;
        int priority;
        std::size_t order;
    };
    void change(BehaviourContext &context, int to);

    std::vector<State> states_;
    std::vector<Transition> transitions_;
    int initial_ = 0;
    int current_ = -1;
    float elapsed_ = 0;
    BehaviourStatus status_ = BehaviourStatus::Running;
    std::size_t changes_ = 0;
};

class MachineNode : public BehaviourNode {
public:
    explicit MachineNode(StateMachine machine) : machine_(std::move(machine)) {}
    StateMachine &machine() { return machine_; }

protected:
    void enter(BehaviourContext &context) override { machine_.start(context); }
    BehaviourStatus update(BehaviourContext &context) override;
    void exit(BehaviourContext &context, bool) override { machine_.stop(context); }

private:
    StateMachine machine_;
};

using RegisteredAction = std::function<BehaviourStatus(BehaviourContext &, const Value &)>;
using RegisteredCondition = std::function<bool(BehaviourContext &, const Value &)>;
using RegisteredScore = std::function<float(BehaviourContext &, const Value &)>;

class BehaviourRegistry {
public:
    void action(std::string name, RegisteredAction run);
    void condition(std::string name, RegisteredCondition test);
    void scorer(std::string name, RegisteredScore score);
    void tree(std::string name, Value description);

    Result<BehaviourPtr> build(const Value &description) const;
    Result<BehaviourTree> load(std::string_view json) const;
    Result<StateMachine> machine(const Value &description) const;
    Result<StateMachine> loadMachine(std::string_view json) const;

private:
    Result<BehaviourPtr> build(const Value &description, int depth) const;
    Result<StateMachine> machine(const Value &description, int depth) const;
    Result<ScoreFunction> score(const Value &description) const;

    std::unordered_map<std::string, RegisteredAction> actions_;
    std::unordered_map<std::string, RegisteredCondition> conditions_;
    std::unordered_map<std::string, RegisteredScore> scorers_;
    std::unordered_map<std::string, Value> trees_;
};

}
