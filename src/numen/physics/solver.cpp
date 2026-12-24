#include "physics/bodies.hpp"

#include "core/jobs.hpp"

#include <algorithm>

namespace numen::physics {

namespace {

struct Softness {
    float biasRate = 0;
    float massScale = 1;
    float impulseScale = 0;
};

Softness soften(float hertz, float zeta, float h) {
    if (hertz <= 0) return {};
    float omega = 2.0f * kPi * hertz;
    float a1 = 2.0f * zeta + h * omega;
    float a2 = h * omega * a1;
    float a3 = 1.0f / (1.0f + a2);
    return {omega / a1, a2 * a3, a3};
}

struct State {
    Vec3 v, w;
    Vec3 dp;
    Quat dq;
    Vec3 pv, pw;
    float inverseMass = 0;
    Mat3 inverseInertia = Mat3::zero();
};

struct Point {
    Vec3 rA, rB;
    Vec3 normal, t1, t2;
    float adjusted = 0;
    float normalMass = 0, tangentMass1 = 0, tangentMass2 = 0;
    float normalImpulse = 0, tangentImpulse1 = 0, tangentImpulse2 = 0;
    float maxNormalImpulse = 0, relativeVelocity = 0;
    float current = 0, pseudoImpulse = 0;
};

struct Constraint {
    std::uint32_t a = 0, b = 0;
    std::uint32_t pair = 0;
    float friction = 0, restitution = 0;
    bool rigid = false;
    int count = 0;
    std::array<Point, ContactSet::capacity> points;
};

Vec3 relative(const State &a, const State &b, Vec3 rA, Vec3 rB) {
    return b.v + cross(b.w, rB) - a.v - cross(a.w, rA);
}

void push(State &a, State &b, Vec3 rA, Vec3 rB, Vec3 impulse) {
    a.v = a.v - impulse * a.inverseMass;
    a.w = a.w - a.inverseInertia * cross(rA, impulse);
    b.v = b.v + impulse * b.inverseMass;
    b.w = b.w + b.inverseInertia * cross(rB, impulse);
}

float separationOf(const Point &c, const State &a, const State &b) {
    Vec3 d = (b.dp - a.dp) + (b.dq.rotate(c.rB) - a.dq.rotate(c.rA));
    return dot(d, c.normal) + c.adjusted;
}

struct Solver {
    const WorldSettings &settings;
    std::vector<State> states;
    std::vector<Constraint> constraints;
    float h = 0;
    Softness dynamicSoft, staticSoft;
    std::uint32_t passes = 0;

    void contacts(bool useBias) {
        bool biased = useBias && settings.correction == PositionCorrection::Baumgarte;
        bool reverse = (passes++ & 1u) != 0;
        for (Constraint &k : constraints) {
            State &a = states[k.a], &b = states[k.b];
            const Softness &soft = k.rigid ? dynamicSoft : staticSoft;
            for (int m = 0; m < k.count; ++m) {
                Point &c = k.points[std::size_t(reverse ? k.count - 1 - m : m)];
                float s = separationOf(c, a, b);
                float bias = 0, massScale = 1, impulseScale = 0;
                if (s > 0) {
                    bias = s / h;
                } else if (biased) {
                    bias = std::max(soft.biasRate * std::min(s + settings.linearSlop, 0.0f), -settings.maxCorrectionSpeed);
                    massScale = soft.massScale;
                    impulseScale = soft.impulseScale;
                }
                float vn = dot(relative(a, b, c.rA, c.rB), c.normal);
                float lambda = -c.normalMass * massScale * (vn + bias) - impulseScale * c.normalImpulse;
                float total = std::max(c.normalImpulse + lambda, 0.0f);
                lambda = total - c.normalImpulse;
                c.normalImpulse = total;
                c.maxNormalImpulse = std::max(c.maxNormalImpulse, total);
                push(a, b, c.rA, c.rB, c.normal * lambda);
            }
            for (int m = 0; m < k.count; ++m) {
                Point &c = k.points[std::size_t(reverse ? k.count - 1 - m : m)];
                Vec3 dv = relative(a, b, c.rA, c.rB);
                float n1 = c.tangentImpulse1 - c.tangentMass1 * dot(dv, c.t1);
                float n2 = c.tangentImpulse2 - c.tangentMass2 * dot(dv, c.t2);
                float limit = k.friction * c.normalImpulse;
                float magnitude2 = n1 * n1 + n2 * n2;
                if (magnitude2 > limit * limit) {
                    float scale = magnitude2 > 0 ? limit / std::sqrt(magnitude2) : 0.0f;
                    n1 *= scale;
                    n2 *= scale;
                }
                Vec3 impulse = c.t1 * (n1 - c.tangentImpulse1) + c.t2 * (n2 - c.tangentImpulse2);
                c.tangentImpulse1 = n1;
                c.tangentImpulse2 = n2;
                push(a, b, c.rA, c.rB, impulse);
            }
        }
        states[0] = State{};
    }

    void pseudo() {
        for (State &s : states) {
            s.pv = {};
            s.pw = {};
        }
        for (Constraint &k : constraints)
            for (int m = 0; m < k.count; ++m) {
                Point &c = k.points[std::size_t(m)];
                c.current = separationOf(c, states[k.a], states[k.b]);
                c.pseudoImpulse = 0;
            }
        for (int iteration = 0; iteration < settings.positionIterations; ++iteration)
            for (Constraint &k : constraints) {
                State &a = states[k.a], &b = states[k.b];
                for (int m = 0; m < k.count; ++m) {
                    Point &c = k.points[std::size_t(m)];
                    float target = std::min(settings.baumgarte * std::max(-c.current - settings.linearSlop, 0.0f) / h, settings.maxCorrectionSpeed);
                    if (target <= 0 && c.pseudoImpulse <= 0) continue;
                    Vec3 dv = b.pv + cross(b.pw, c.rB) - a.pv - cross(a.pw, c.rA);
                    float lambda = -c.normalMass * (dot(dv, c.normal) - target);
                    float total = std::max(c.pseudoImpulse + lambda, 0.0f);
                    lambda = total - c.pseudoImpulse;
                    c.pseudoImpulse = total;
                    Vec3 pn = c.normal * lambda;
                    a.pv = a.pv - pn * a.inverseMass;
                    a.pw = a.pw - a.inverseInertia * cross(c.rA, pn);
                    b.pv = b.pv + pn * b.inverseMass;
                    b.pw = b.pw + b.inverseInertia * cross(c.rB, pn);
                }
            }
        states[0] = State{};
    }
};

void integratePosition(State &s, float h) {
    const float maxRotation = 0.25f * kPi;
    float w2 = squared(s.w) * h * h;
    if (w2 > maxRotation * maxRotation) s.w = s.w * (maxRotation / std::sqrt(w2));
    s.dp += (s.v + s.pv) * h;
    s.dq = integrateRotation(s.dq, s.w + s.pw, h);
}

}

void World::solveIsland(float dt, const std::vector<std::uint32_t> &island, const std::vector<std::uint32_t> &islandPairs, const std::vector<std::uint32_t> &islandJoints,
                        std::vector<std::uint32_t> &slot, std::vector<std::uint32_t> &breaking) {
    const WorldSettings &s = settings_;
    int substeps = std::max(1, s.substeps);
    float h = dt / float(substeps);
    bool split = s.correction == PositionCorrection::SplitImpulse;

    Solver solver{s, {}, {}, h, {}, {}, 0};
    float hertz = std::min(s.contactHertz, 0.25f / h);
    solver.dynamicSoft = soften(hertz, s.contactDampingRatio, h);
    solver.staticSoft = soften(2.0f * hertz, s.contactDampingRatio, h);

    std::vector<std::uint32_t> owners;
    solver.states.emplace_back();
    for (std::uint32_t i : island) {
        BodyData &b = bodies_[i];
        State st;
        if (b.dynamic()) {
            st.v = b.linearVelocity;
            st.w = b.angularVelocity;
            st.inverseMass = b.inverseMass;
            st.inverseInertia = b.inverseInertia;
        } else {
            st.v = b.linearVelocity + cross(b.angularVelocity, b.centre - b.pose.position);
            st.w = b.angularVelocity;
        }
        slot[i] = std::uint32_t(solver.states.size());
        solver.states.push_back(st);
        owners.push_back(i);
    }
    std::vector<State> &states = solver.states;

    for (std::uint32_t index : islandPairs) {
        const Pair &p = pairs_[index];
        const BodyData &a = bodies_[p.a], &b = bodies_[p.b];
        Constraint k;
        k.a = slot[p.a];
        k.b = slot[p.b];
        k.pair = index;
        k.friction = p.friction;
        k.restitution = p.restitution;
        k.rigid = a.dynamic() && b.dynamic();
        k.count = p.count;
        const State &sa = states[k.a], &sb = states[k.b];
        for (int m = 0; m < p.count; ++m) {
            const Pair::Point &source = p.points[std::size_t(m)];
            Point &c = k.points[std::size_t(m)];
            Vec3 pa = a.pose.apply(source.localA), pb = b.pose.apply(source.localB);
            Vec3 point = (pa + pb) * 0.5f;
            c.rA = point - a.centre;
            c.rB = point - b.centre;
            c.normal = source.normal;
            c.adjusted = dot(pb - pa, c.normal) - dot(c.rB - c.rA, c.normal);
            tangents(c.normal, c.t1, c.t2);
            auto effective = [&](Vec3 dir) {
                Vec3 ra = cross(c.rA, dir), rb = cross(c.rB, dir);
                float k2 = sa.inverseMass + sb.inverseMass + dot(ra, sa.inverseInertia * ra) + dot(rb, sb.inverseInertia * rb);
                return k2 > 0 ? 1.0f / k2 : 0.0f;
            };
            c.normalMass = effective(c.normal);
            c.tangentMass1 = effective(c.t1);
            c.tangentMass2 = effective(c.t2);
            c.relativeVelocity = dot(relative(sa, sb, c.rA, c.rB), c.normal);
            if (s.warmStarting) {
                c.normalImpulse = source.normalImpulse;
                c.tangentImpulse1 = source.tangentImpulse1;
                c.tangentImpulse2 = source.tangentImpulse2;
            }
        }
        solver.constraints.push_back(k);
    }

    std::vector<std::uint32_t> joints;
    std::vector<std::uint32_t> jointed;
    for (std::uint32_t i : islandJoints) {
        const JointData &j = joints_[i];
        joints.push_back(i);
        if (slot[j.a]) jointed.push_back(j.a);
        if (slot[j.b]) jointed.push_back(j.b);
    }
    std::sort(jointed.begin(), jointed.end());
    jointed.erase(std::unique(jointed.begin(), jointed.end()), jointed.end());

    auto poseOf = [&](std::uint32_t i) {
        BodyData &b = bodies_[i];
        const State &st = states[slot[i]];
        Vec3 centre = b.previous.apply(b.localCentre) + st.dp;
        b.pose.rotation = (st.dq * b.previous.rotation).normalized();
        b.centre = centre;
        b.pose.position = centre - b.pose.rotation.rotate(b.localCentre);
    };
    auto toBodies = [&] {
        for (std::uint32_t i : jointed) {
            BodyData &b = bodies_[i];
            if (!b.dynamic()) continue;
            b.linearVelocity = states[slot[i]].v;
            b.angularVelocity = states[slot[i]].w;
        }
    };
    auto fromBodies = [&] {
        for (std::uint32_t i : jointed) {
            const BodyData &b = bodies_[i];
            if (!b.dynamic()) continue;
            states[slot[i]].v = b.linearVelocity;
            states[slot[i]].w = b.angularVelocity;
        }
    };

    for (int substep = 0; substep < substeps; ++substep) {
        for (std::size_t n = 0; n < owners.size(); ++n) {
            const BodyData &b = bodies_[owners[n]];
            if (!b.dynamic()) continue;
            State &st = states[n + 1];
            st.v += (s.gravity * b.gravityScale + b.force * b.inverseMass) * h;
            st.w += (b.inverseInertia * b.torque) * h;
            st.v = st.v * (1.0f / (1.0f + h * b.linearDamping));
            st.w = st.w * (1.0f / (1.0f + h * b.angularDamping));
        }

        for (Constraint &k : solver.constraints) {
            State &a = states[k.a], &b = states[k.b];
            for (int m = 0; m < k.count; ++m) {
                const Point &c = k.points[std::size_t(m)];
                push(a, b, c.rA, c.rB, c.normal * c.normalImpulse + c.t1 * c.tangentImpulse1 + c.t2 * c.tangentImpulse2);
            }
        }
        states[0] = State{};

        if (!joints.empty()) {
            for (std::uint32_t i : jointed) poseOf(i);
            toBodies();
            for (std::uint32_t j : joints) prepareJoint(joints_[j], bodies_[joints_[j].a], bodies_[joints_[j].b], h, s);
            fromBodies();
        }

        for (int iteration = 0; iteration < s.velocityIterations; ++iteration) {
            if (!joints.empty()) {
                toBodies();
                for (std::uint32_t j : joints) solveJoint(joints_[j], bodies_[joints_[j].a], bodies_[joints_[j].b], h);
                fromBodies();
            }
            solver.contacts(true);
        }

        if (split) solver.pseudo();

        for (std::size_t n = 1; n < states.size(); ++n) integratePosition(states[n], h);

        if (!split)
            for (int iteration = 0; iteration < s.relaxIterations; ++iteration) solver.contacts(false);
    }

    for (Constraint &k : solver.constraints) {
        if (k.restitution <= 0) continue;
        State &a = states[k.a], &b = states[k.b];
        for (int m = 0; m < k.count; ++m) {
            Point &c = k.points[std::size_t(m)];
            if (c.relativeVelocity > -s.restitutionThreshold || c.maxNormalImpulse <= 0) continue;
            float vn = dot(relative(a, b, c.rA, c.rB), c.normal);
            float lambda = -c.normalMass * (vn + k.restitution * c.relativeVelocity);
            float total = std::max(c.normalImpulse + lambda, 0.0f);
            lambda = total - c.normalImpulse;
            c.normalImpulse = total;
            push(a, b, c.rA, c.rB, c.normal * lambda);
        }
        states[0] = State{};
    }

    for (const Constraint &k : solver.constraints) {
        Pair &p = pairs_[k.pair];
        for (int m = 0; m < k.count; ++m) {
            Pair::Point &target = p.points[std::size_t(m)];
            const Point &c = k.points[std::size_t(m)];
            target.normalImpulse = c.normalImpulse;
            target.tangentImpulse1 = c.tangentImpulse1;
            target.tangentImpulse2 = c.tangentImpulse2;
        }
    }

    for (std::uint32_t index : joints) {
        const JointData &j = joints_[index];
        if (j.breakForce == INFINITY && j.breakTorque == INFINITY) continue;
        Vec3 linear, angular;
        jointReaction(j, linear, angular);
        if (length(linear) > j.breakForce * h || length(angular) > j.breakTorque * h) breaking.push_back(index);
    }

    for (std::size_t n = 0; n < owners.size(); ++n) {
        BodyData &b = bodies_[owners[n]];
        const State &st = states[n + 1];
        if (b.dynamic()) {
            b.linearVelocity = st.v;
            b.angularVelocity = st.w;
        }
        poseOf(owners[n]);
        synchronise(b);
    }
}

void World::solve(float dt) {
    std::vector<std::uint32_t> parent(bodies_.size());
    for (std::uint32_t i = 0; i < parent.size(); ++i) parent[i] = i;
    auto find = [&](std::uint32_t x) {
        while (parent[x] != x) x = parent[x] = parent[parent[x]];
        return x;
    };
    auto unite = [&](std::uint32_t x, std::uint32_t y) {
        x = find(x);
        y = find(y);
        if (x != y) parent[std::max(x, y)] = std::min(x, y);
    };
    for (BodyData &b : bodies_)
        if (b.alive) b.previous = b.pose;
    std::vector<std::uint32_t> pairList, jointList;
    for (std::uint32_t index = 0; index < pairs_.size(); ++index) {
        const Pair &p = pairs_[index];
        if (!p.touching || p.trigger) continue;
        const BodyData &a = bodies_[p.a], &b = bodies_[p.b];
        if (!((a.dynamic() && a.awake) || (b.dynamic() && b.awake))) continue;
        pairList.push_back(index);
        if (a.active() && b.active()) unite(p.a, p.b);
    }
    for (std::uint32_t i = 0; i < joints_.size(); ++i) {
        const JointData &j = joints_[i];
        if (!j.alive) continue;
        const BodyData &a = bodies_[j.a], &b = bodies_[j.b];
        if (!((a.dynamic() && a.awake) || (b.dynamic() && b.awake))) continue;
        jointList.push_back(i);
        if (a.active() && b.active()) unite(j.a, j.b);
    }
    struct Island {
        std::vector<std::uint32_t> bodies, pairs, joints;
        std::vector<std::uint32_t> breaking;
    };
    std::vector<std::uint32_t> islandOf(bodies_.size(), 0xffffffffu);
    std::vector<Island> islands;
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const BodyData &b = bodies_[i];
        if (!b.alive || !b.active()) continue;
        std::uint32_t root = find(i);
        if (islandOf[root] == 0xffffffffu) {
            islandOf[root] = std::uint32_t(islands.size());
            islands.emplace_back();
        }
        islands[islandOf[root]].bodies.push_back(i);
    }
    auto owner = [&](std::uint32_t a, std::uint32_t b) {
        std::uint32_t body = bodies_[a].active() ? a : b;
        return islandOf[find(body)];
    };
    for (std::uint32_t index : pairList) {
        std::uint32_t k = owner(pairs_[index].a, pairs_[index].b);
        if (k != 0xffffffffu) islands[k].pairs.push_back(index);
    }
    for (std::uint32_t index : jointList) {
        std::uint32_t k = owner(joints_[index].a, joints_[index].b);
        if (k != 0xffffffffu) islands[k].joints.push_back(index);
    }
    std::vector<std::uint32_t> slot(bodies_.size(), 0);
    auto work = [&](std::size_t k) { solveIsland(dt, islands[k].bodies, islands[k].pairs, islands[k].joints, slot, islands[k].breaking); };
    if (settings_.jobs && islands.size() > 1)
        settings_.jobs->parallelForEach(0, islands.size(), work);
    else
        for (std::size_t k = 0; k < islands.size(); ++k) work(k);
    substep_ = dt / float(std::max(1, settings_.substeps));
    for (const Island &island : islands) breaking_.insert(breaking_.end(), island.breaking.begin(), island.breaking.end());
    std::sort(breaking_.begin(), breaking_.end());
    for (BodyData &b : bodies_) {
        b.force = {};
        b.torque = {};
    }
}

}
