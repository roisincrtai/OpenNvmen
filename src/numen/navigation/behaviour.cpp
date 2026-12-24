#include "behaviour.hpp"

#include "json.hpp"

#include <algorithm>

namespace numen::navigation {

void Blackboard::set(std::string_view key, Value value) {
    values_[std::string(key)] = std::move(value);
    ++version_;
}

const Value *Blackboard::find(std::string_view key) const {
    auto it = values_.find(std::string(key));
    return it == values_.end() ? nullptr : &it->second;
}

bool Blackboard::erase(std::string_view key) {
    bool gone = values_.erase(std::string(key)) > 0;
    if (gone) ++version_;
    return gone;
}

void Blackboard::clear() {
    values_.clear();
    ++version_;
}

double Blackboard::number(std::string_view key, double fallback) const {
    const Value *v = find(key);
    if (!v) return fallback;
    if (v->isBool()) return v->asBool() ? 1 : 0;
    return v->asDouble(fallback);
}

bool Blackboard::flag(std::string_view key, bool fallback) const {
    const Value *v = find(key);
    if (!v) return fallback;
    if (v->isBool()) return v->asBool();
    if (v->isNumber()) return v->asDouble() != 0;
    if (v->isNull()) return false;
    return fallback;
}

std::string Blackboard::text(std::string_view key, std::string_view fallback) const {
    const Value *v = find(key);
    if (!v || !v->isString()) return std::string(fallback);
    return v->string();
}

BehaviourStatus BehaviourNode::tick(BehaviourContext &context) {
    if (!running_) {
        running_ = true;
        enter(context);
    }
    BehaviourStatus status = update(context);
    if (status != BehaviourStatus::Running) {
        running_ = false;
        exit(context, false);
    }
    last_ = status;
    return status;
}

void BehaviourNode::abort(BehaviourContext &context) {
    if (!running_) return;
    running_ = false;
    exit(context, true);
    last_ = BehaviourStatus::Failure;
}

BehaviourNode *BehaviourNode::find(std::string_view wanted) {
    if (name == wanted) return this;
    for (std::size_t i = 0; i < childCount(); ++i)
        if (BehaviourNode *c = child(i))
            if (BehaviourNode *found = c->find(wanted)) return found;
    return nullptr;
}

Composite &Composite::add(BehaviourPtr node) {
    if (node) children_.push_back(std::move(node));
    return *this;
}

void Composite::abortFrom(BehaviourContext &context, std::size_t first) {
    for (std::size_t i = first; i < children_.size(); ++i) children_[i]->abort(context);
}

BehaviourStatus Sequence::update(BehaviourContext &context) {
    for (std::size_t i = memory_ ? index_ : 0; i < children_.size(); ++i) {
        BehaviourStatus s = children_[i]->tick(context);
        if (s == BehaviourStatus::Success) continue;
        if (!memory_) abortFrom(context, i + 1);
        index_ = i;
        return s;
    }
    return BehaviourStatus::Success;
}

BehaviourStatus Selector::update(BehaviourContext &context) {
    for (std::size_t i = memory_ ? index_ : 0; i < children_.size(); ++i) {
        BehaviourStatus s = children_[i]->tick(context);
        if (s == BehaviourStatus::Failure) continue;
        if (!memory_) abortFrom(context, i + 1);
        index_ = i;
        return s;
    }
    return BehaviourStatus::Failure;
}

void Parallel::enter(BehaviourContext &) { results_.assign(children_.size(), BehaviourStatus::Running); }

BehaviourStatus Parallel::update(BehaviourContext &context) {
    std::size_t succeeded = 0, failed = 0, running = 0;
    for (std::size_t i = 0; i < children_.size(); ++i) {
        if (results_[i] == BehaviourStatus::Running) results_[i] = children_[i]->tick(context);
        if (results_[i] == BehaviourStatus::Success) ++succeeded;
        else if (results_[i] == BehaviourStatus::Failure) ++failed;
        else ++running;
    }
    std::size_t needSuccess = successes_ == 0 ? children_.size() : std::min(successes_, children_.size());
    std::size_t needFailure = failures_ == 0 ? children_.size() : std::min(failures_, children_.size());
    if (children_.empty()) return BehaviourStatus::Success;
    if (failed >= needFailure) return BehaviourStatus::Failure;
    if (succeeded >= needSuccess) return BehaviourStatus::Success;
    if (running == 0) return BehaviourStatus::Failure;
    return BehaviourStatus::Running;
}

UtilitySelector &UtilitySelector::add(BehaviourPtr node, ScoreFunction score) {
    if (!node) return *this;
    children_.push_back(std::move(node));
    scorers_.push_back(std::move(score));
    return *this;
}

BehaviourStatus UtilitySelector::update(BehaviourContext &context) {
    scores_.assign(children_.size(), 0);
    std::size_t best = SIZE_MAX;
    for (std::size_t i = 0; i < children_.size(); ++i) {
        scores_[i] = scorers_[i] ? scorers_[i](context) : 0;
        if (scores_[i] > 0 && (best == SIZE_MAX || scores_[i] > scores_[best])) best = i;
    }
    if (current_ != SIZE_MAX && best != SIZE_MAX && best != current_ && scores_[current_] > 0 && scores_[best] <= scores_[current_] + inertia_)
        best = current_;
    if (best == SIZE_MAX) {
        abortFrom(context, 0);
        current_ = SIZE_MAX;
        return BehaviourStatus::Failure;
    }
    if (current_ != SIZE_MAX && current_ != best) children_[current_]->abort(context);
    current_ = best;
    return children_[best]->tick(context);
}

BehaviourStatus Inverter::update(BehaviourContext &context) {
    if (!child_) return BehaviourStatus::Failure;
    BehaviourStatus s = child_->tick(context);
    if (s == BehaviourStatus::Running) return s;
    return s == BehaviourStatus::Success ? BehaviourStatus::Failure : BehaviourStatus::Success;
}

BehaviourStatus ForceResult::update(BehaviourContext &context) {
    if (!child_) return result_;
    BehaviourStatus s = child_->tick(context);
    return s == BehaviourStatus::Running ? s : result_;
}

BehaviourStatus Repeat::update(BehaviourContext &context) {
    if (!child_) return BehaviourStatus::Failure;
    BehaviourStatus s = child_->tick(context);
    if (s == BehaviourStatus::Running) return s;
    if (s == BehaviourStatus::Failure && stop_) return BehaviourStatus::Failure;
    ++done_;
    if (count_ > 0 && done_ >= count_) return BehaviourStatus::Success;
    return BehaviourStatus::Running;
}

BehaviourStatus Retry::update(BehaviourContext &context) {
    if (!child_) return BehaviourStatus::Failure;
    BehaviourStatus s = child_->tick(context);
    if (s != BehaviourStatus::Failure) return s;
    ++tried_;
    return tried_ >= attempts_ ? BehaviourStatus::Failure : BehaviourStatus::Running;
}

BehaviourStatus Timeout::update(BehaviourContext &context) {
    if (!child_) return BehaviourStatus::Failure;
    elapsed_ += context.seconds;
    if (elapsed_ > limit_) {
        child_->abort(context);
        return BehaviourStatus::Failure;
    }
    return child_->tick(context);
}

BehaviourStatus Cooldown::update(BehaviourContext &context) {
    if (!child_ || context.time < ready_) return BehaviourStatus::Failure;
    BehaviourStatus s = child_->tick(context);
    if (s != BehaviourStatus::Running) ready_ = context.time + seconds_;
    return s;
}

BehaviourStatus Guard::update(BehaviourContext &context) {
    BehaviourStatus c = condition_ ? condition_->tick(context) : BehaviourStatus::Success;
    if (c == BehaviourStatus::Running) condition_->abort(context);
    if (c != BehaviourStatus::Success) {
        if (child_) child_->abort(context);
        return BehaviourStatus::Failure;
    }
    return child_ ? child_->tick(context) : BehaviourStatus::Success;
}

BehaviourStatus Wait::update(BehaviourContext &context) {
    elapsed_ += context.seconds;
    return elapsed_ >= seconds_ ? BehaviourStatus::Success : BehaviourStatus::Running;
}

BehaviourStatus SetValue::update(BehaviourContext &context) {
    context.blackboard.set(key_, value_);
    return BehaviourStatus::Success;
}

BehaviourStatus Compare::update(BehaviourContext &context) {
    const Value *v = context.blackboard.find(key_);
    if (op_ == Comparison::Exists) return v ? BehaviourStatus::Success : BehaviourStatus::Failure;
    if (!v) return op_ == Comparison::NotEqual ? BehaviourStatus::Success : BehaviourStatus::Failure;
    int order = 0;
    bool ordered = false;
    bool equal;
    if ((v->isNumber() || v->isBool()) && (value_.isNumber() || value_.isBool())) {
        double a = v->isBool() ? (v->asBool() ? 1 : 0) : v->asDouble();
        double b = value_.isBool() ? (value_.asBool() ? 1 : 0) : value_.asDouble();
        order = a < b ? -1 : (a > b ? 1 : 0);
        ordered = true;
        equal = a == b;
    } else if (v->isString() && value_.isString()) {
        int c = v->string().compare(value_.string());
        order = c < 0 ? -1 : (c > 0 ? 1 : 0);
        ordered = true;
        equal = c == 0;
    } else {
        equal = *v == value_;
    }
    bool pass = false;
    switch (op_) {
    case Comparison::Equal: pass = equal; break;
    case Comparison::NotEqual: pass = !equal; break;
    case Comparison::Less: pass = ordered && order < 0; break;
    case Comparison::LessOrEqual: pass = ordered && order <= 0; break;
    case Comparison::Greater: pass = ordered && order > 0; break;
    case Comparison::GreaterOrEqual: pass = ordered && order >= 0; break;
    case Comparison::Exists: pass = true; break;
    }
    return pass ? BehaviourStatus::Success : BehaviourStatus::Failure;
}

float Curve::evaluate(float x) const {
    x = std::clamp(x, 0.0f, 1.0f);
    if (invert) x = 1 - x;
    float y = 0;
    switch (shape) {
    case Shape::Linear: y = slope * x + offset; break;
    case Shape::Power: y = slope * std::pow(x, exponent) + offset; break;
    case Shape::Logistic: y = 1 / (1 + std::exp(-slope * (x - midpoint))) + offset; break;
    case Shape::Step: y = (x >= midpoint ? 1.0f : 0.0f) + offset; break;
    }
    return std::isfinite(y) ? std::clamp(y, 0.0f, 1.0f) : 0;
}

float Consideration::score(BehaviourContext &context) const {
    float raw = input ? input(context) : static_cast<float>(context.blackboard.number(key));
    float span = high - low;
    float x = span != 0 ? (raw - low) / span : (raw >= high ? 1.0f : 0.0f);
    return curve.evaluate(x);
}

ScoreFunction utilityScore(std::vector<Consideration> considerations, float weight) {
    return [considerations = std::move(considerations), weight](BehaviourContext &context) {
        if (considerations.empty()) return weight;
        float total = 1;
        float makeUp = 1 - 1 / static_cast<float>(considerations.size());
        for (const auto &c : considerations) {
            float s = c.score(context);
            total *= s + (1 - s) * makeUp * s;
            if (total <= 0) return 0.0f;
        }
        return total * weight;
    };
}

BehaviourStatus BehaviourTree::tick(Blackboard &blackboard, float seconds, void *user) {
    time_ += seconds;
    BehaviourContext context{blackboard, seconds, time_, user};
    return root_ ? root_->tick(context) : BehaviourStatus::Failure;
}

void BehaviourTree::abort(Blackboard &blackboard) {
    BehaviourContext context{blackboard, 0, time_, nullptr};
    if (root_) root_->abort(context);
}

int StateMachine::addState(std::string name, BehaviourPtr behaviour, bool final) {
    State s;
    s.name = std::move(name);
    s.behaviour = std::move(behaviour);
    s.final = final;
    states_.push_back(std::move(s));
    return static_cast<int>(states_.size()) - 1;
}

void StateMachine::onEnter(int state, std::function<void(BehaviourContext &)> run) {
    if (state >= 0 && static_cast<std::size_t>(state) < states_.size()) states_[static_cast<std::size_t>(state)].enter = std::move(run);
}

void StateMachine::onExit(int state, std::function<void(BehaviourContext &)> run) {
    if (state >= 0 && static_cast<std::size_t>(state) < states_.size()) states_[static_cast<std::size_t>(state)].exit = std::move(run);
}

void StateMachine::addTransition(int from, int to, BehaviourPtr condition, When when, float after, int priority) {
    if (to < 0 || static_cast<std::size_t>(to) >= states_.size()) return;
    transitions_.push_back({from, to, std::move(condition), when, after, priority, transitions_.size()});
    std::stable_sort(transitions_.begin(), transitions_.end(), [](const Transition &a, const Transition &b) {
        return a.priority != b.priority ? a.priority > b.priority : a.order < b.order;
    });
}

int StateMachine::find(std::string_view name) const {
    for (std::size_t i = 0; i < states_.size(); ++i)
        if (states_[i].name == name) return static_cast<int>(i);
    return -1;
}

std::string_view StateMachine::currentName() const {
    return current_ >= 0 ? std::string_view(states_[static_cast<std::size_t>(current_)].name) : std::string_view();
}

bool StateMachine::finished() const { return current_ >= 0 && states_[static_cast<std::size_t>(current_)].final && status_ != BehaviourStatus::Running; }

void StateMachine::change(BehaviourContext &context, int to) {
    if (current_ >= 0) {
        State &old = states_[static_cast<std::size_t>(current_)];
        if (old.behaviour) old.behaviour->abort(context);
        if (old.exit) old.exit(context);
        ++changes_;
    }
    current_ = to;
    elapsed_ = 0;
    State &now = states_[static_cast<std::size_t>(to)];
    status_ = now.behaviour ? BehaviourStatus::Running : (now.final ? BehaviourStatus::Success : BehaviourStatus::Running);
    if (now.enter) now.enter(context);
}

void StateMachine::start(BehaviourContext &context, int state) {
    stop(context);
    if (states_.empty()) return;
    if (state < 0 || static_cast<std::size_t>(state) >= states_.size()) state = std::clamp(initial_, 0, static_cast<int>(states_.size()) - 1);
    current_ = -1;
    change(context, state);
}

void StateMachine::stop(BehaviourContext &context) {
    if (current_ < 0) return;
    State &old = states_[static_cast<std::size_t>(current_)];
    if (old.behaviour) old.behaviour->abort(context);
    if (old.exit) old.exit(context);
    current_ = -1;
}

BehaviourStatus StateMachine::update(BehaviourContext &context) {
    if (current_ < 0) start(context);
    if (current_ < 0) return BehaviourStatus::Failure;
    elapsed_ += context.seconds;
    State &state = states_[static_cast<std::size_t>(current_)];
    if (state.behaviour && status_ == BehaviourStatus::Running) status_ = state.behaviour->tick(context);
    for (auto &t : transitions_) {
        if (t.from != current_ && t.from != -1) continue;
        if (t.from == -1 && t.to == current_) continue;
        if (elapsed_ < t.after) continue;
        if (t.when == When::OnSuccess && status_ != BehaviourStatus::Success) continue;
        if (t.when == When::OnFailure && status_ != BehaviourStatus::Failure) continue;
        if (t.when == When::OnDone && status_ == BehaviourStatus::Running) continue;
        if (t.condition) {
            BehaviourStatus c = t.condition->tick(context);
            if (c == BehaviourStatus::Running) t.condition->abort(context);
            if (c != BehaviourStatus::Success) continue;
        }
        change(context, t.to);
        return finished() ? status_ : BehaviourStatus::Running;
    }
    if (state.final) return status_;
    return BehaviourStatus::Running;
}

BehaviourStatus MachineNode::update(BehaviourContext &context) { return machine_.update(context); }

void BehaviourRegistry::action(std::string name, RegisteredAction run) { actions_[std::move(name)] = std::move(run); }

void BehaviourRegistry::condition(std::string name, RegisteredCondition test) { conditions_[std::move(name)] = std::move(test); }

void BehaviourRegistry::scorer(std::string name, RegisteredScore score) { scorers_[std::move(name)] = std::move(score); }

void BehaviourRegistry::tree(std::string name, Value description) { trees_[std::move(name)] = std::move(description); }

namespace {

constexpr int kMaxDepth = 64;

const Value &member(const Value &v, std::string_view key) {
    static const Value none;
    if (!v.isObject()) return none;
    const Value *f = v.find(key);
    return f ? *f : none;
}

std::string label(const Value &v) {
    const Value &n = member(v, "name");
    return n.isString() ? " \"" + n.string() + "\"" : std::string();
}

Result<Comparison> comparison(std::string_view op) {
    if (op == "==" || op == "=" || op == "equal") return Comparison::Equal;
    if (op == "!=" || op == "notEqual") return Comparison::NotEqual;
    if (op == "<" || op == "less") return Comparison::Less;
    if (op == "<=" || op == "lessOrEqual") return Comparison::LessOrEqual;
    if (op == ">" || op == "greater") return Comparison::Greater;
    if (op == ">=" || op == "greaterOrEqual") return Comparison::GreaterOrEqual;
    if (op == "exists") return Comparison::Exists;
    return fail(Errc::Invalid, "unknown comparison \"" + std::string(op) + "\"");
}

Result<Curve> curve(const Value &v) {
    Curve c;
    std::string_view shape = member(v, "curve").asString("linear");
    if (shape == "linear") c.shape = Curve::Shape::Linear;
    else if (shape == "power") c.shape = Curve::Shape::Power;
    else if (shape == "logistic") {
        c.shape = Curve::Shape::Logistic;
        c.slope = 10;
    } else if (shape == "step") c.shape = Curve::Shape::Step;
    else return fail(Errc::Invalid, "unknown curve \"" + std::string(shape) + "\"");
    c.slope = static_cast<float>(member(v, "slope").asDouble(c.slope));
    c.exponent = static_cast<float>(member(v, "exponent").asDouble(c.exponent));
    c.midpoint = static_cast<float>(member(v, "midpoint").asDouble(c.midpoint));
    c.offset = static_cast<float>(member(v, "offset").asDouble(c.offset));
    c.invert = member(v, "invert").asBool(false);
    return c;
}

}

Result<ScoreFunction> BehaviourRegistry::score(const Value &d) const {
    if (d.isNumber()) {
        float k = static_cast<float>(d.asDouble());
        return ScoreFunction([k](BehaviourContext &) { return k; });
    }
    if (d.isString()) {
        auto it = scorers_.find(d.string());
        if (it == scorers_.end()) return fail(Errc::NotFound, "no scorer \"" + d.string() + "\"");
        RegisteredScore run = it->second;
        return ScoreFunction([run](BehaviourContext &c) { return run(c, Value()); });
    }
    if (!d.isObject()) return fail(Errc::Invalid, "a score must be a number, a scorer name or an object");
    std::vector<Consideration> list;
    const Value &items = member(d, "considerations");
    if (!items.isNull() && !items.isArray()) return fail(Errc::Invalid, "considerations must be an array");
    for (std::size_t i = 0; items.isArray() && i < items.size(); ++i) {
        const Value &item = items[i];
        Consideration c;
        const Value &key = member(item, "key");
        const Value &scorerName = member(item, "scorer");
        if (key.isString()) c.key = key.string();
        else if (scorerName.isString()) {
            auto it = scorers_.find(scorerName.string());
            if (it == scorers_.end()) return fail(Errc::NotFound, "no scorer \"" + scorerName.string() + "\"");
            RegisteredScore run = it->second;
            Value args = member(item, "args");
            c.input = [run, args](BehaviourContext &context) { return run(context, args); };
        } else return fail(Errc::Invalid, "a consideration needs a key or a scorer");
        c.low = static_cast<float>(member(item, "low").asDouble(0));
        c.high = static_cast<float>(member(item, "high").asDouble(1));
        auto shape = curve(item);
        if (!shape) return shape.error();
        c.curve = *shape;
        list.push_back(std::move(c));
    }
    return utilityScore(std::move(list), static_cast<float>(member(d, "weight").asDouble(1)));
}

Result<BehaviourPtr> BehaviourRegistry::build(const Value &description) const { return build(description, 0); }

Result<BehaviourPtr> BehaviourRegistry::build(const Value &d, int depth) const {
    if (depth > kMaxDepth) return fail(Errc::OutOfRange, "behaviour tree nested too deeply");
    if (d.isString()) {
        Value wrapped = Value::object();
        wrapped.set("type", d);
        return build(wrapped, depth + 1);
    }
    if (!d.isObject()) return fail(Errc::Invalid, "a behaviour node must be an object");
    const Value &typeValue = member(d, "type");
    if (!typeValue.isString()) return fail(Errc::Invalid, "a behaviour node" + label(d) + " needs a type");
    std::string type = typeValue.string();
    BehaviourPtr node;

    auto children = [&](Composite &into) -> Result<void> {
        const Value &list = member(d, "children");
        if (!list.isArray()) return fail(Errc::Invalid, type + label(d) + " needs a children array");
        for (std::size_t i = 0; i < list.size(); ++i) {
            auto c = build(list[i], depth + 1);
            if (!c) return c.error();
            into.add(std::move(*c));
        }
        return {};
    };
    auto single = [&](std::string_view key) -> Result<BehaviourPtr> {
        const Value &c = member(d, key);
        if (c.isNull()) return fail(Errc::Invalid, type + label(d) + " needs a " + std::string(key));
        return build(c, depth + 1);
    };

    if (type == "sequence" || type == "selector" || type == "reactiveSequence" || type == "reactiveSelector") {
        bool memory = type == "sequence" || type == "selector";
        memory = member(d, "memory").asBool(memory);
        std::unique_ptr<Composite> c;
        if (type == "sequence" || type == "reactiveSequence") c = std::make_unique<Sequence>(memory);
        else c = std::make_unique<Selector>(memory);
        auto r = children(*c);
        if (!r) return r.error();
        node = std::move(c);
    } else if (type == "parallel") {
        auto c = std::make_unique<Parallel>(static_cast<std::size_t>(member(d, "success").asUInt(0)), static_cast<std::size_t>(member(d, "failure").asUInt(1)));
        auto r = children(*c);
        if (!r) return r.error();
        node = std::move(c);
    } else if (type == "utility") {
        auto c = std::make_unique<UtilitySelector>(static_cast<float>(member(d, "inertia").asDouble(0)));
        const Value &list = member(d, "options");
        if (!list.isArray()) return fail(Errc::Invalid, "utility" + label(d) + " needs an options array");
        for (std::size_t i = 0; i < list.size(); ++i) {
            auto s = score(member(list[i], "score"));
            if (!s) return s.error();
            auto n = build(member(list[i], "node"), depth + 1);
            if (!n) return n.error();
            c->add(std::move(*n), std::move(*s));
        }
        node = std::move(c);
    } else if (type == "inverter" || type == "succeed" || type == "fail" || type == "repeat" || type == "retry" || type == "timeout" || type == "cooldown") {
        auto c = single("child");
        if (!c) return c.error();
        if (type == "inverter") node = std::make_unique<Inverter>(std::move(*c));
        else if (type == "succeed") node = std::make_unique<ForceResult>(std::move(*c), BehaviourStatus::Success);
        else if (type == "fail") node = std::make_unique<ForceResult>(std::move(*c), BehaviourStatus::Failure);
        else if (type == "repeat") node = std::make_unique<Repeat>(std::move(*c), static_cast<int>(member(d, "count").asInt(-1)), member(d, "stopOnFailure").asBool(true));
        else if (type == "retry") node = std::make_unique<Retry>(std::move(*c), static_cast<int>(member(d, "attempts").asInt(3)));
        else if (type == "timeout") node = std::make_unique<Timeout>(std::move(*c), static_cast<float>(member(d, "seconds").asDouble(1)));
        else node = std::make_unique<Cooldown>(std::move(*c), static_cast<float>(member(d, "seconds").asDouble(1)));
    } else if (type == "guard") {
        auto condition = single("condition");
        if (!condition) return condition.error();
        auto c = single("child");
        if (!c) return c.error();
        node = std::make_unique<Guard>(std::move(*condition), std::move(*c));
    } else if (type == "wait") {
        node = std::make_unique<Wait>(static_cast<float>(member(d, "seconds").asDouble(1)));
    } else if (type == "set") {
        const Value &key = member(d, "key");
        if (!key.isString()) return fail(Errc::Invalid, "set" + label(d) + " needs a key");
        node = std::make_unique<SetValue>(key.string(), member(d, "value"));
    } else if (type == "compare") {
        const Value &key = member(d, "key");
        if (!key.isString()) return fail(Errc::Invalid, "compare" + label(d) + " needs a key");
        auto op = comparison(member(d, "op").asString("=="));
        if (!op) return op.error();
        node = std::make_unique<Compare>(key.string(), *op, member(d, "value"));
    } else if (type == "subtree") {
        const Value &name = member(d, "tree");
        if (!name.isString()) return fail(Errc::Invalid, "subtree needs a tree name");
        auto it = trees_.find(name.string());
        if (it == trees_.end()) return fail(Errc::NotFound, "no tree \"" + name.string() + "\"");
        auto c = build(it->second, depth + 1);
        if (!c) return c.error();
        node = std::move(*c);
    } else if (type == "machine") {
        auto m = machine(d, depth + 1);
        if (!m) return m.error();
        node = std::make_unique<MachineNode>(std::move(*m));
    } else {
        std::string name = type;
        if (type == "action" || type == "condition") {
            const Value &n = member(d, type);
            if (!n.isString()) return fail(Errc::Invalid, type + label(d) + " needs the name of a registered " + type);
            name = n.string();
        }
        Value args = member(d, "args");
        if (args.isNull()) args = d;
        auto a = actions_.find(name);
        auto c = conditions_.find(name);
        if (type != "condition" && a != actions_.end()) {
            RegisteredAction run = a->second;
            node = std::make_unique<Action>([run, args](BehaviourContext &context) { return run(context, args); });
        } else if (type != "action" && c != conditions_.end()) {
            RegisteredCondition test = c->second;
            node = std::make_unique<Condition>([test, args](BehaviourContext &context) { return test(context, args); });
        } else {
            return fail(Errc::NotFound, "unknown behaviour \"" + name + "\"");
        }
    }
    const Value &n = member(d, "name");
    if (n.isString() && node->name.empty()) node->name = n.string();
    return node;
}

Result<BehaviourTree> BehaviourRegistry::load(std::string_view text) const {
    json::ParseOptions options;
    options.allowComments = true;
    options.allowTrailingCommas = true;
    auto parsed = json::parse(text, options);
    if (!parsed) return parsed.error();
    const Value &root = *parsed;
    const Value &trees = member(root, "trees");
    if (trees.isObject()) {
        BehaviourRegistry scoped = *this;
        for (const auto &m : trees.members()) scoped.tree(m.key, m.value);
        const Value &top = member(root, "root");
        if (top.isNull()) return fail(Errc::Invalid, "a file with trees needs a root");
        auto node = scoped.build(top);
        if (!node) return node.error();
        return BehaviourTree(std::move(*node));
    }
    auto node = build(root);
    if (!node) return node.error();
    return BehaviourTree(std::move(*node));
}

Result<StateMachine> BehaviourRegistry::machine(const Value &description) const { return machine(description, 0); }

Result<StateMachine> BehaviourRegistry::machine(const Value &d, int depth) const {
    if (depth > kMaxDepth) return fail(Errc::OutOfRange, "state machine nested too deeply");
    StateMachine m;
    const Value &states = member(d, "states");
    if (!states.isArray() || states.size() == 0) return fail(Errc::Invalid, "a state machine needs a states array");
    for (std::size_t i = 0; i < states.size(); ++i) {
        const Value &s = states[i];
        const Value &name = member(s, "name");
        if (!name.isString()) return fail(Errc::Invalid, "every state needs a name");
        if (m.find(name.string()) >= 0) return fail(Errc::Exists, "two states are called \"" + name.string() + "\"");
        BehaviourPtr behaviour;
        const Value &b = member(s, "behaviour");
        if (!b.isNull()) {
            auto built = build(b, depth + 1);
            if (!built) return built.error();
            behaviour = std::move(*built);
        }
        m.addState(name.string(), std::move(behaviour), member(s, "final").asBool(false));
    }
    const Value &initial = member(d, "initial");
    if (initial.isString()) {
        int i = m.find(initial.string());
        if (i < 0) return fail(Errc::NotFound, "no initial state \"" + initial.string() + "\"");
        m.setInitial(i);
    }
    const Value &transitions = member(d, "transitions");
    if (!transitions.isNull() && !transitions.isArray()) return fail(Errc::Invalid, "transitions must be an array");
    for (std::size_t i = 0; transitions.isArray() && i < transitions.size(); ++i) {
        const Value &t = transitions[i];
        std::string_view fromName = member(t, "from").asString("*");
        std::string_view toName = member(t, "to").asString();
        int from = fromName == "*" ? -1 : m.find(fromName);
        int to = m.find(toName);
        if (fromName != "*" && from < 0) return fail(Errc::NotFound, "no state \"" + std::string(fromName) + "\"");
        if (to < 0) return fail(Errc::NotFound, "no state \"" + std::string(toName) + "\"");
        std::string_view whenName = member(t, "when").asString("always");
        StateMachine::When when;
        if (whenName == "always") when = StateMachine::When::Always;
        else if (whenName == "success") when = StateMachine::When::OnSuccess;
        else if (whenName == "failure") when = StateMachine::When::OnFailure;
        else if (whenName == "done") when = StateMachine::When::OnDone;
        else return fail(Errc::Invalid, "unknown transition time \"" + std::string(whenName) + "\"");
        BehaviourPtr condition;
        const Value &c = member(t, "condition");
        if (!c.isNull()) {
            auto built = build(c, depth + 1);
            if (!built) return built.error();
            condition = std::move(*built);
        }
        m.addTransition(from, to, std::move(condition), when, static_cast<float>(member(t, "after").asDouble(0)), static_cast<int>(member(t, "priority").asInt(0)));
    }
    return std::move(m);
}

Result<StateMachine> BehaviourRegistry::loadMachine(std::string_view text) const {
    json::ParseOptions options;
    options.allowComments = true;
    options.allowTrailingCommas = true;
    auto parsed = json::parse(text, options);
    if (!parsed) return parsed.error();
    return machine(*parsed);
}

}
