#include "../check.hpp"
#include "behaviour.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace numen;
using namespace numen::navigation;
using numen::testing::check;

namespace {

using S = BehaviourStatus;

BehaviourPtr fixed(S status, int *calls = nullptr) {
    return std::make_unique<Action>([status, calls](BehaviourContext &) {
        if (calls) ++*calls;
        return status;
    });
}

BehaviourPtr steps(int needed, int *calls, int *aborts = nullptr) {
    struct Steps : BehaviourNode {
        int needed;
        int *calls;
        int *aborts;
        int done = 0;
        Steps(int n, int *c, int *a) : needed(n), calls(c), aborts(a) {}
        void enter(BehaviourContext &) override { done = 0; }
        S update(BehaviourContext &) override {
            ++*calls;
            return ++done >= needed ? S::Success : S::Running;
        }
        void exit(BehaviourContext &, bool aborted) override {
            if (aborted && aborts) ++*aborts;
        }
    };
    return std::make_unique<Steps>(needed, calls, aborts);
}

void composites() {
    Blackboard bb;
    int a = 0, b = 0, c = 0;
    auto seq = std::make_unique<Sequence>();
    seq->add(fixed(S::Success, &a)).add(steps(3, &b)).add(fixed(S::Success, &c));
    BehaviourTree tree(std::move(seq));
    check(tree.tick(bb, 0.1f) == S::Running && tree.tick(bb, 0.1f) == S::Running, "a sequence runs while a child runs");
    check(tree.tick(bb, 0.1f) == S::Success && a == 1 && b == 3 && c == 1, "a sequence with memory resumes at the running child");

    a = b = 0;
    auto sel = std::make_unique<Selector>();
    sel->add(fixed(S::Failure, &a)).add(fixed(S::Success, &b)).add(fixed(S::Success, &c));
    c = 0;
    BehaviourTree pick(std::move(sel));
    check(pick.tick(bb, 0.1f) == S::Success && a == 1 && b == 1 && c == 0, "a selector stops at the first success");

    bool alarm = false;
    int patrol = 0, aborts = 0, flee = 0;
    auto reactive = std::make_unique<Selector>(false);
    auto danger = std::make_unique<Sequence>();
    danger->add(std::make_unique<Condition>([&](BehaviourContext &) { return alarm; })).add(fixed(S::Running, &flee));
    reactive->add(std::move(danger)).add(steps(100, &patrol, &aborts));
    BehaviourTree guard(std::move(reactive));
    guard.tick(bb, 0.1f);
    guard.tick(bb, 0.1f);
    alarm = true;
    check(guard.tick(bb, 0.1f) == S::Running && flee == 1 && aborts == 1 && patrol == 2, "a reactive selector re-checks higher branches and aborts the running lower one");

    int x = 0, y = 0;
    auto par = std::make_unique<Parallel>(1, 1);
    par->add(steps(2, &x)).add(steps(5, &y));
    BehaviourTree both(std::move(par));
    check(both.tick(bb, 0.1f) == S::Running && both.tick(bb, 0.1f) == S::Success && x == 2 && y == 2, "a parallel node succeeds when enough children succeed");
    auto all = std::make_unique<Parallel>(0, 1);
    all->add(fixed(S::Success)).add(fixed(S::Failure));
    check(BehaviourTree(std::move(all)).tick(bb, 0.1f) == S::Failure, "a parallel node fails on its failure count");
}

void decorators() {
    Blackboard bb;
    check(BehaviourTree(std::make_unique<Inverter>(fixed(S::Success))).tick(bb, 0) == S::Failure, "an inverter swaps success for failure");
    check(BehaviourTree(std::make_unique<ForceResult>(fixed(S::Failure), S::Success)).tick(bb, 0) == S::Success, "a forced result hides the child's");
    int calls = 0;
    BehaviourTree three(std::make_unique<Repeat>(fixed(S::Success, &calls), 3));
    S last = S::Running;
    int ticks = 0;
    while (last == S::Running && ticks < 10) {
        last = three.tick(bb, 0.1f);
        ++ticks;
    }
    check(last == S::Success && calls == 3 && ticks == 3, "repeat runs its child the given number of times, once per tick");

    int tries = 0;
    BehaviourTree retry(std::make_unique<Retry>(std::make_unique<Action>([&](BehaviourContext &) { return ++tries >= 3 ? S::Success : S::Failure; }), 5));
    last = S::Running;
    for (int i = 0; i < 10 && last == S::Running; ++i) last = retry.tick(bb, 0.1f);
    check(last == S::Success && tries == 3, "retry tries again after failures");

    int spins = 0, aborts = 0;
    BehaviourTree limited(std::make_unique<Timeout>(steps(1000, &spins, &aborts), 0.35f));
    last = S::Running;
    int n = 0;
    for (; n < 20 && last == S::Running; ++n) last = limited.tick(bb, 0.1f);
    check(last == S::Failure && n == 4 && aborts == 1, "a timeout fails and aborts its child when time runs out");

    int shots = 0;
    BehaviourTree gun(std::make_unique<Cooldown>(fixed(S::Success, &shots), 1.0f));
    int fired = 0;
    for (int i = 0; i < 30; ++i)
        if (gun.tick(bb, 0.1f) == S::Success) ++fired;
    check(fired == 3 && shots == 3, "a cooldown lets its child run once a second");

    bool open = true;
    int walked = 0, stopped = 0;
    BehaviourTree door(std::make_unique<Guard>(std::make_unique<Condition>([&](BehaviourContext &) { return open; }), steps(10, &walked, &stopped)));
    door.tick(bb, 0.1f);
    open = false;
    check(door.tick(bb, 0.1f) == S::Failure && stopped == 1 && walked == 1, "a guard aborts its child when the condition fails");

    BehaviourTree wait(std::make_unique<Wait>(0.45f));
    int w = 0;
    for (last = S::Running; last == S::Running && w < 20; ++w) last = wait.tick(bb, 0.1f);
    check(w == 5, "wait succeeds after its time");
}

void blackboard() {
    Blackboard bb;
    bb.set("health", 40);
    bb.set("name", "wolf");
    bb.set("hungry", true);
    check(bb.number("health") == 40 && bb.text("name") == "wolf" && bb.flag("hungry") && !bb.flag("missing"), "the blackboard keeps numbers, text and flags");
    auto v = bb.version();
    BehaviourTree set(std::make_unique<SetValue>("target", Value("deer")));
    check(set.tick(bb, 0) == S::Success && bb.text("target") == "deer" && bb.version() > v, "setting a value changes the blackboard and its version");
    check(BehaviourTree(std::make_unique<Compare>("health", Comparison::Less, Value(50))).tick(bb, 0) == S::Success, "a comparison checks numbers");
    check(BehaviourTree(std::make_unique<Compare>("health", Comparison::GreaterOrEqual, Value(50.5))).tick(bb, 0) == S::Failure, "a false comparison fails");
    check(BehaviourTree(std::make_unique<Compare>("name", Comparison::Equal, Value("wolf"))).tick(bb, 0) == S::Success, "a comparison checks text");
    check(BehaviourTree(std::make_unique<Compare>("ghost", Comparison::Exists, Value())).tick(bb, 0) == S::Failure, "exists fails for a missing key");
    check(bb.erase("name") && !bb.has("name"), "values can be erased");
}

void utility() {
    Curve linear;
    check(std::fabs(linear.evaluate(0.25f) - 0.25f) < 1e-6f && linear.evaluate(2) == 1, "a linear curve maps and clamps");
    Curve power;
    power.shape = Curve::Shape::Power;
    check(std::fabs(power.evaluate(0.5f) - 0.25f) < 1e-6f, "a power curve squares by default");
    Curve logistic;
    logistic.shape = Curve::Shape::Logistic;
    logistic.slope = 10;
    check(logistic.evaluate(0.1f) < 0.05f && logistic.evaluate(0.9f) > 0.95f && std::fabs(logistic.evaluate(0.5f) - 0.5f) < 1e-6f, "a logistic curve is an S round its midpoint");
    Curve inverted;
    inverted.invert = true;
    check(std::fabs(inverted.evaluate(0.2f) - 0.8f) < 1e-6f, "an inverted curve falls");

    Blackboard bb;
    std::string doing;
    auto act = [&](std::string what) {
        return std::make_unique<Action>([&doing, what](BehaviourContext &) {
            doing = what;
            return S::Running;
        });
    };
    Consideration hunger{"hunger", nullptr, 0, 100, {}};
    Consideration danger{"danger", nullptr, 0, 1, {}};
    Consideration safe = danger;
    safe.curve.invert = true;
    auto chooser = std::make_unique<UtilitySelector>(0.05f);
    UtilitySelector *u = chooser.get();
    chooser->add(act("eat"), utilityScore({hunger, safe}));
    chooser->add(act("flee"), utilityScore({danger}, 1.2f));
    chooser->add(act("rest"), utilityScore({}, 0.2f));
    BehaviourTree brain(std::move(chooser));
    bb.set("hunger", 90);
    bb.set("danger", 0.0);
    brain.tick(bb, 0.1f);
    check(doing == "eat", "a hungry, safe animal eats");
    bb.set("danger", 0.9);
    brain.tick(bb, 0.1f);
    check(doing == "flee" && u->chosen() == 1, "danger outweighs hunger");
    bb.set("danger", 0.0);
    bb.set("hunger", 5);
    brain.tick(bb, 0.1f);
    check(doing == "rest", "a fed, safe animal rests");
    bb.set("hunger", 16);
    brain.tick(bb, 0.1f);
    check(doing == "rest", "inertia keeps the current choice until another is clearly better");
    bb.set("hunger", 40);
    brain.tick(bb, 0.1f);
    check(doing == "eat", "a clearly better choice takes over");
}

void machine() {
    Blackboard bb;
    StateMachine m;
    int idle = m.addState("idle");
    int chase = m.addState("chase", std::make_unique<Action>([](BehaviourContext &c) {
        c.blackboard.set("distance", c.blackboard.number("distance") - 1);
        return c.blackboard.number("distance") <= 1 ? S::Success : S::Running;
    }));
    int attack = m.addState("attack", std::make_unique<Wait>(0.25f));
    int dead = m.addState("dead", nullptr, true);
    std::vector<std::string> log;
    m.onEnter(chase, [&](BehaviourContext &) { log.push_back("enter chase"); });
    m.onExit(chase, [&](BehaviourContext &) { log.push_back("exit chase"); });
    m.addTransition(idle, chase, std::make_unique<Compare>("seen", Comparison::Equal, Value(true)));
    m.addTransition(chase, attack, nullptr, StateMachine::When::OnSuccess);
    m.addTransition(attack, idle, nullptr, StateMachine::When::OnDone);
    m.addTransition(-1, dead, std::make_unique<Compare>("health", Comparison::LessOrEqual, Value(0)), StateMachine::When::Always, 0, 10);
    BehaviourContext context{bb, 0.1f, 0, nullptr};
    bb.set("health", 10);
    bb.set("distance", 4);
    m.update(context);
    check(m.current() == idle && m.currentName() == "idle", "the machine starts in its first state");
    bb.set("seen", true);
    m.update(context);
    check(m.current() == chase && log.size() == 1, "a condition moves it on and runs the enter action");
    m.update(context);
    m.update(context);
    check(m.current() == chase, "it stays while the state's behaviour runs");
    m.update(context);
    check(m.current() == attack && log.size() == 2 && log[1] == "exit chase", "success of the behaviour moves it on and runs the exit action");
    bb.set("seen", false);
    for (int i = 0; i < 3; ++i) m.update(context);
    check(m.current() == idle, "a finished behaviour moves it back");
    bb.set("health", 0);
    check(m.update(context) == S::Success && m.finished() && m.current() == dead, "a transition from any state with higher priority reaches the final state");
    check(m.changes() == 4, "every change is counted");

    StateMachine timer;
    int a = timer.addState("a"), b = timer.addState("b");
    timer.addTransition(a, b, nullptr, StateMachine::When::Always, 0.45f);
    BehaviourContext tick{bb, 0.1f, 0, nullptr};
    int n = 0;
    while (timer.current() != b && n < 20) {
        timer.update(tick);
        ++n;
    }
    check(n == 5, "a transition can wait for time in its state");
}

void data() {
    BehaviourRegistry registry;
    std::vector<std::string> said;
    registry.action("say", [&](BehaviourContext &, const Value &args) {
        said.emplace_back(args["text"].asString());
        return S::Success;
    });
    registry.condition("near", [](BehaviourContext &c, const Value &args) { return c.blackboard.number("distance") < args["within"].asDouble(); });
    registry.scorer("fear", [](BehaviourContext &c, const Value &) { return static_cast<float>(c.blackboard.number("fear")); });
    const char *text = R"({
        // a guard that greets, warns or keeps watch
        "trees": {
            "greet": {"type": "say", "args": {"text": "hello"}}
        },
        "root": {"type": "selector", "memory": false, "children": [
            {"type": "sequence", "name": "close", "children": [
                {"type": "condition", "condition": "near", "args": {"within": 3}},
                {"type": "compare", "key": "friendly", "op": "==", "value": false},
                {"type": "say", "args": {"text": "halt"}},
                {"type": "set", "key": "warned", "value": true}
            ]},
            {"type": "sequence", "children": [
                {"type": "condition", "condition": "near", "args": {"within": 3}},
                {"type": "subtree", "tree": "greet"}
            ]},
            {"type": "utility", "name": "idle", "inertia": 0.1, "options": [
                {"score": 0.3, "node": {"type": "wait", "seconds": 1}},
                {"score": {"considerations": [{"scorer": "fear", "curve": "power", "exponent": 2}]},
                 "node": {"type": "succeed", "child": {"type": "say", "args": {"text": "who is there"}}}},
            ]}
        ]}
    })";
    auto tree = registry.load(text);
    check(tree.ok(), "a tree loads from JSON with comments and trailing commas: " + (tree.ok() ? std::string() : tree.error().message));
    if (!tree.ok()) return;
    Blackboard bb;
    bb.set("distance", 2);
    bb.set("friendly", false);
    check(tree->tick(bb, 0.1f) == S::Success && said.size() == 1 && said[0] == "halt" && bb.flag("warned"), "a stranger close by is warned");
    bb.set("friendly", true);
    tree->tick(bb, 0.1f);
    check(said.size() == 2 && said[1] == "hello", "a friend is greeted through a subtree");
    bb.set("distance", 20);
    bb.set("fear", 0.9);
    tree->tick(bb, 0.1f);
    check(said.size() == 3 && said[2] == "who is there", "a frightened guard calls out, chosen by utility");
    check(tree->find("close") != nullptr && tree->find("idle") != nullptr, "named nodes can be found");

    check(!registry.load(R"({"type": "dance"})").ok(), "an unknown node type is an error");
    check(!registry.load(R"({"type": "sequence"})").ok(), "a composite without children is an error");
    check(!registry.load(R"({"type": "compare", "key": "a", "op": "~"})").ok(), "an unknown comparison is an error");
    check(!registry.load(R"({"type": "subtree", "tree": "missing"})").ok(), "a missing subtree is an error");
    {
        Value loop = Value::object();
        loop.set("type", "subtree");
        loop.set("tree", "loop");
        registry.tree("loop", loop);
    }
    check(!registry.load(R"({"type": "subtree", "tree": "loop"})").ok(), "a subtree that includes itself is an error, not a hang");

    auto machine = registry.loadMachine(R"({
        "initial": "sleep",
        "states": [
            {"name": "sleep"},
            {"name": "alert", "behaviour": {"type": "say", "args": {"text": "awake"}}},
            {"name": "gone", "final": true}
        ],
        "transitions": [
            {"from": "sleep", "to": "alert", "condition": {"type": "compare", "key": "noise", "op": ">", "value": 0.5}},
            {"from": "alert", "to": "sleep", "when": "success", "after": 0.25},
            {"from": "*", "to": "gone", "condition": {"type": "compare", "key": "leave", "op": "exists"}, "priority": 5}
        ]
    })");
    check(machine.ok(), "a state machine loads from JSON: " + (machine.ok() ? std::string() : machine.error().message));
    if (!machine.ok()) return;
    Blackboard world;
    BehaviourContext c{world, 0.1f, 0, nullptr};
    machine->update(c);
    check(machine->currentName() == "sleep", "the loaded machine starts in its initial state");
    world.set("noise", 0.8);
    machine->update(c);
    machine->update(c);
    check(machine->currentName() == "alert" && said.back() == "awake", "noise wakes it");
    world.set("noise", 0.0);
    for (int i = 0; i < 3; ++i) machine->update(c);
    check(machine->currentName() == "sleep", "it goes back to sleep after a while");
    world.set("leave", true);
    machine->update(c);
    check(machine->finished() && machine->currentName() == "gone", "it can leave from any state");
    check(!registry.loadMachine(R"({"states": [{"name": "a"}], "transitions": [{"from": "a", "to": "b"}]})").ok(), "a transition to a missing state is an error");

    auto nested = registry.load(R"({"type": "machine", "states": [
        {"name": "one", "behaviour": {"type": "say", "args": {"text": "one"}}},
        {"name": "two", "final": true}],
        "transitions": [{"from": "one", "to": "two", "when": "success"}]})");
    check(nested.ok(), "a state machine can be a node of a tree");
    if (nested.ok()) {
        Blackboard nb;
        check(nested->tick(nb, 0.1f) == S::Success, "the machine node succeeds when the machine reaches a final state");
    }
}

}

int main() {
    composites();
    decorators();
    blackboard();
    utility();
    machine();
    data();
    return numen::testing::finish("numen.navigation.behaviour");
}
