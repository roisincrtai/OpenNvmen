#include "physics/bodies.hpp"

namespace numen::physics {

namespace {

bool moves(const BodyData &b) { return b.dynamic() && b.awake; }

void applyPoint(BodyData &a, BodyData &b, Vec3 rA, Vec3 rB, Vec3 p) {
    if (moves(a)) {
        a.linearVelocity = a.linearVelocity - p * a.inverseMass;
        a.angularVelocity = a.angularVelocity - a.inverseInertia * cross(rA, p);
    }
    if (moves(b)) {
        b.linearVelocity = b.linearVelocity + p * b.inverseMass;
        b.angularVelocity = b.angularVelocity + b.inverseInertia * cross(rB, p);
    }
}

void applyAngular(BodyData &a, BodyData &b, Vec3 l) {
    if (moves(a)) a.angularVelocity = a.angularVelocity - a.inverseInertia * l;
    if (moves(b)) b.angularVelocity = b.angularVelocity + b.inverseInertia * l;
}

void applyLinearRow(BodyData &a, BodyData &b, Vec3 dir, Vec3 sA, Vec3 sB, float lambda) {
    if (moves(a)) {
        a.linearVelocity = a.linearVelocity - dir * (a.inverseMass * lambda);
        a.angularVelocity = a.angularVelocity - a.inverseInertia * (sA * lambda);
    }
    if (moves(b)) {
        b.linearVelocity = b.linearVelocity + dir * (b.inverseMass * lambda);
        b.angularVelocity = b.angularVelocity + b.inverseInertia * (sB * lambda);
    }
}

float linearRowVelocity(const BodyData &a, const BodyData &b, Vec3 dir, Vec3 sA, Vec3 sB) {
    return dot(dir, b.linearVelocity - a.linearVelocity) + dot(sB, b.angularVelocity) - dot(sA, a.angularVelocity);
}

float rowMass(const BodyData &a, const BodyData &b, Vec3 sA, Vec3 sB, bool linear) {
    float k = dot(sA, a.inverseInertia * sA) + dot(sB, b.inverseInertia * sB);
    if (linear) k += a.inverseMass + b.inverseMass;
    return k > 0 ? 1.0f / k : 0.0f;
}

Mat3 pointMassOf(const BodyData &a, const BodyData &b, Vec3 rA, Vec3 rB) {
    Mat3 sa = Mat3::skew(rA), sb = Mat3::skew(rB);
    Mat3 k = Mat3::diagonal(Vec3{1, 1, 1} * (a.inverseMass + b.inverseMass)) - sa * a.inverseInertia * sa - sb * b.inverseInertia * sb;
    return k.inverse();
}

void invert2(float k11, float k12, float k22, float out[3]) {
    float det = k11 * k22 - k12 * k12;
    if (std::fabs(det) < 1e-20f) {
        out[0] = k11 > 0 ? 1.0f / k11 : 0.0f;
        out[1] = 0;
        out[2] = k22 > 0 ? 1.0f / k22 : 0.0f;
        return;
    }
    float inv = 1.0f / det;
    out[0] = k22 * inv;
    out[1] = -k12 * inv;
    out[2] = k11 * inv;
}

float limitBias(float c, float rate, float dt) { return c > 0 ? c / dt : c * rate; }

float clampedAdd(float &accumulated, float lambda, float low, float high) {
    float old = accumulated;
    accumulated = std::clamp(old + lambda, low, high);
    return accumulated - old;
}

void solvePoint(JointData &j, BodyData &a, BodyData &b) {
    Vec3 cdot = b.linearVelocity + cross(b.angularVelocity, j.rB) - a.linearVelocity - cross(a.angularVelocity, j.rA);
    Vec3 lambda = j.pointMass * -(cdot + j.pointBias);
    j.pointImpulse += lambda;
    applyPoint(a, b, j.rA, j.rB, lambda);
}

void solveLock(JointData &j, BodyData &a, BodyData &b) {
    Vec3 cdot = b.angularVelocity - a.angularVelocity;
    Vec3 lambda = j.angularMass * -(cdot + j.angularBias);
    j.angularImpulse += lambda;
    applyAngular(a, b, lambda);
}

struct SwingTwist {
    float swing = 0, twist = 0;
    Vec3 swingAxis;
};

SwingTwist decompose(Quat q) {
    if (q.w < 0) q = {-q.x, -q.y, -q.z, -q.w};
    SwingTwist r;
    float tl = std::sqrt(q.x * q.x + q.w * q.w);
    Quat twist = tl > 1e-9f ? Quat{q.x / tl, 0, 0, q.w / tl} : Quat{};
    r.twist = 2.0f * std::atan2(twist.x, twist.w);
    Quat swing = q * twist.conjugate();
    if (swing.w < 0) swing = {-swing.x, -swing.y, -swing.z, -swing.w};
    float sl = std::sqrt(swing.y * swing.y + swing.z * swing.z);
    r.swing = 2.0f * std::atan2(sl, swing.w);
    if (sl > 1e-9f) r.swingAxis = {0, swing.y / sl, swing.z / sl};
    return r;
}

Vec3 rotationVector(Quat q) {
    if (q.w < 0) q = {-q.x, -q.y, -q.z, -q.w};
    Vec3 v{q.x, q.y, q.z};
    float s = length(v);
    if (s < 1e-9f) return v * 2.0f;
    return v * (2.0f * std::atan2(s, q.w) / s);
}

float spanOf(const JointData &j, Vec3 axis) {
    float s1 = std::max(j.swingSpan1, 1e-3f), s2 = std::max(j.swingSpan2, 1e-3f);
    if (squared(axis) < 1e-12f) return std::min(s1, s2);
    return 1.0f / std::sqrt(axis.y * axis.y / (s1 * s1) + axis.z * axis.z / (s2 * s2));
}

Mat3 anchorResponse(const BodyData &body, Vec3 r) {
    if (body.inverseMass <= 0 || std::fabs(body.inverseInertia.determinant()) < 1e-30f) return body.inverseInertia;
    Mat3 arm = Mat3::diagonal(Vec3{1, 1, 1} * squared(r)) + Mat3::outer(r, r) * -1.0f;
    return (body.inverseInertia.inverse() + arm * (1.0f / body.inverseMass)).inverse();
}

Quat frameOf(const BodyData &body, Quat frame) { return (body.pose.rotation * frame).normalized(); }

bool coneDriving(const JointData &j) { return j.drive && j.driveFrequency > 0 && j.driveMaxTorque > 0; }

bool rowDriving(const AxisRow &r) { return r.settings.drive && r.settings.motion != Motion::Locked; }

bool rowInBlock(const JointData &j, int i) { return i < 3 ? j.linearBlock : j.angularBlock; }

Vec3 clampLength(Vec3 v, float limit) {
    float l = length(v);
    return l > limit && l > 0 ? v * (limit / l) : v;
}

void softRow(AxisRow &r, float c, float dt) {
    float omega = 2.0f * kPi * r.settings.frequency;
    float stiffness = r.mass * omega * omega;
    float damping = 2.0f * r.mass * r.settings.dampingRatio * omega;
    float g = dt * (damping + dt * stiffness);
    r.gamma = g > 0 ? 1.0f / g : 0.0f;
    r.bias = c * dt * stiffness * r.gamma;
    r.softMass = r.mass > 0 ? 1.0f / (1.0f / r.mass + r.gamma) : 0.0f;
}

}

void coneAnglesOf(const JointData &j, const BodyData &a, const BodyData &b, float &swing, float &twist) {
    SwingTwist st = decompose((frameOf(a, j.frameA).conjugate() * frameOf(b, j.frameB)).normalized());
    swing = st.swing;
    twist = st.twist;
}

float sixDofPositionOf(const JointData &j, const BodyData &a, const BodyData &b, int axis) {
    Quat fa = frameOf(a, j.frameA), fb = frameOf(b, j.frameB);
    if (axis < 3) return dot(fa.rotate(unitAxis(axis)), b.pose.apply(j.localAnchorB) - a.pose.apply(j.localAnchorA));
    return component(rotationVector((fa.conjugate() * fb).normalized()), axis - 3);
}

void jointReaction(const JointData &j, Vec3 &linear, Vec3 &angular) {
    linear = {};
    angular = {};
    switch (j.type) {
    case JointType::Ball: linear = j.pointImpulse; break;
    case JointType::Fixed:
        linear = j.pointImpulse;
        angular = j.angularImpulse;
        break;
    case JointType::Hinge:
        linear = j.pointImpulse;
        angular = j.basis1 * j.perpendicularImpulse[0] + j.basis2 * j.perpendicularImpulse[1] + j.axis * (j.motorImpulse + j.lowerImpulse - j.upperImpulse);
        break;
    case JointType::Slider:
        linear = j.basis1 * j.perpendicularImpulse[0] + j.basis2 * j.perpendicularImpulse[1] + j.axis * (j.motorImpulse + j.lowerImpulse - j.upperImpulse);
        angular = j.angularImpulse;
        break;
    case JointType::Distance: linear = j.axis * (j.axialImpulse + j.lowerImpulse - j.upperImpulse); break;
    case JointType::ConeTwist:
        linear = j.pointImpulse;
        angular = j.axis * (j.lowerImpulse - j.upperImpulse) - j.swingAxis * j.swingImpulse + j.frictionImpulse + j.driveImpulse;
        break;
    case JointType::SixDof:
        if (j.linearBlock) linear = j.pointImpulse;
        if (j.angularBlock) angular = j.angularImpulse;
        for (int i = 0; i < 6; ++i) {
            const AxisRow &r = j.rows[std::size_t(i)];
            float total = (rowInBlock(j, i) ? 0.0f : r.impulse) + r.lowerImpulse - r.upperImpulse + r.driveImpulse;
            if (i < 3)
                linear += r.direction * total;
            else
                angular += r.direction * total;
        }
        break;
    }
}

float hingeAngleOf(const JointData &j, const BodyData &a, const BodyData &b) {
    Vec3 axis = a.pose.rotate(j.localAxisA);
    Vec3 refA = a.pose.rotate(j.localReferenceA), refB = b.pose.rotate(j.localReferenceB);
    return std::atan2(dot(cross(refA, refB), axis), dot(refA, refB));
}

float sliderPositionOf(const JointData &j, const BodyData &a, const BodyData &b) {
    Vec3 pA = a.pose.apply(j.localAnchorA), pB = b.pose.apply(j.localAnchorB);
    if (j.type == JointType::Distance) return length(pB - pA);
    return dot(a.pose.rotate(j.localAxisA), pB - pA);
}

void prepareJoint(JointData &j, BodyData &a, BodyData &b, float dt, const WorldSettings &settings) {
    j.rA = a.pose.rotate(j.localAnchorA - a.localCentre);
    j.rB = b.pose.rotate(j.localAnchorB - b.localCentre);
    Vec3 pA = a.centre + j.rA, pB = b.centre + j.rB;
    j.d = pB - pA;
    j.rate = settings.baumgarte / dt;
    Mat3 angularSum = a.inverseInertia + b.inverseInertia;
    auto lockError = [&]() { return rotationError(b.pose.rotation * (a.pose.rotation * j.relative).conjugate()); };

    switch (j.type) {
    case JointType::Ball:
        j.pointMass = pointMassOf(a, b, j.rA, j.rB);
        j.pointBias = j.d * j.rate;
        break;
    case JointType::Fixed: {
        Mat3 sa = Mat3::skew(j.rA), sb = Mat3::skew(j.rB);
        j.pointMass = pointMassOf(a, b, j.rA, j.rB);
        j.pointBias = j.d * j.rate;
        j.couplingLinear = (sa * a.inverseInertia + sb * b.inverseInertia) * -1.0f;
        j.couplingAngular = a.inverseInertia * sa + b.inverseInertia * sb;
        j.angularMass = (angularSum - j.couplingAngular * j.pointMass * j.couplingLinear).inverse();
        j.angularBias = lockError() * j.rate;
        break;
    }
    case JointType::Hinge: {
        j.pointMass = pointMassOf(a, b, j.rA, j.rB);
        j.pointBias = j.d * j.rate;
        j.axis = a.pose.rotate(j.localAxisA);
        Vec3 axisB = b.pose.rotate(j.localAxisB);
        tangents(j.axis, j.basis1, j.basis2);
        Vec3 c = cross(j.axis, axisB);
        j.perpendicularBias[0] = dot(c, j.basis1) * j.rate;
        j.perpendicularBias[1] = dot(c, j.basis2) * j.rate;
        invert2(dot(j.basis1, angularSum * j.basis1), dot(j.basis1, angularSum * j.basis2), dot(j.basis2, angularSum * j.basis2), j.perpendicularMass);
        float k = dot(j.axis, angularSum * j.axis);
        j.axialMass = k > 0 ? 1.0f / k : 0.0f;
        j.position = hingeAngleOf(j, a, b);
        break;
    }
    case JointType::Slider: {
        j.axis = a.pose.rotate(j.localAxisA);
        tangents(j.axis, j.basis1, j.basis2);
        Vec3 arm = j.rA + j.d;
        Vec3 sA1 = cross(arm, j.basis1), sA2 = cross(arm, j.basis2);
        Vec3 sB1 = cross(j.rB, j.basis1), sB2 = cross(j.rB, j.basis2);
        float m = a.inverseMass + b.inverseMass;
        float k11 = m + dot(sA1, a.inverseInertia * sA1) + dot(sB1, b.inverseInertia * sB1);
        float k12 = dot(sA1, a.inverseInertia * sA2) + dot(sB1, b.inverseInertia * sB2);
        float k22 = m + dot(sA2, a.inverseInertia * sA2) + dot(sB2, b.inverseInertia * sB2);
        invert2(k11, k12, k22, j.perpendicularMass);
        j.perpendicularBias[0] = dot(j.basis1, j.d) * j.rate;
        j.perpendicularBias[1] = dot(j.basis2, j.d) * j.rate;
        j.angularMass = angularSum.inverse();
        j.angularBias = lockError() * j.rate;
        j.axialMass = rowMass(a, b, cross(arm, j.axis), cross(j.rB, j.axis), true);
        j.position = dot(j.axis, j.d);
        break;
    }
    case JointType::ConeTwist: {
        j.pointMass = pointMassOf(a, b, j.rA, j.rB);
        j.pointBias = j.d * j.rate;
        j.angularMass = angularSum.inverse();
        Quat fa = frameOf(a, j.frameA), fb = frameOf(b, j.frameB);
        Quat q = (fa.conjugate() * fb).normalized();
        SwingTwist st = decompose(q);
        Vec3 tA = fa.rotate({1, 0, 0}), tB = fb.rotate({1, 0, 0});
        j.axis = direction(tA + tB, tA);
        float k = dot(j.axis, angularSum * j.axis);
        j.axialMass = k > 0 ? 1.0f / k : 0.0f;
        j.position = st.twist;
        if (squared(st.swingAxis) > 0) {
            j.swingAxis = fa.rotate(st.swingAxis);
            float ks = dot(j.swingAxis, angularSum * j.swingAxis);
            j.swingMass = ks > 0 ? 1.0f / ks : 0.0f;
            j.swingError = spanOf(j, st.swingAxis) - st.swing;
        } else {
            j.swingAxis = {};
            j.swingMass = 0;
            j.swingError = INFINITY;
            j.swingImpulse = 0;
        }
        if (coneDriving(j)) {
            Vec3 error = fa.rotate(rotationError((q * j.driveTarget.conjugate()).normalized()));
            Mat3 response = anchorResponse(a, j.rA) + anchorResponse(b, j.rB);
            float omega = 2.0f * kPi * j.driveFrequency;
            float soft = dt * (2.0f * j.driveDamping * omega + dt * omega * omega);
            float scale = soft > 0 ? 1.0f / soft : 0.0f;
            j.driveGamma = response * scale;
            j.driveBias = error * (dt * omega * omega * scale);
            j.driveMass = (angularSum + j.driveGamma).inverse();
            j.frictionImpulse = {};
        }
        break;
    }
    case JointType::SixDof: {
        Quat fa = frameOf(a, j.frameA), fb = frameOf(b, j.frameB);
        Vec3 arm = j.rA + j.d;
        j.linearBlock = j.angularBlock = true;
        for (int i = 0; i < 6; ++i)
            if (j.rows[std::size_t(i)].settings.motion != Motion::Locked) (i < 3 ? j.linearBlock : j.angularBlock) = false;
        Vec3 rv = rotationVector((fa.conjugate() * fb).normalized());
        for (int i = 0; i < 6; ++i) {
            AxisRow &r = j.rows[std::size_t(i)];
            Vec3 dir = fa.rotate(unitAxis(i % 3));
            r.direction = dir;
            if (i < 3) {
                r.sA = cross(arm, dir);
                r.sB = cross(j.rB, dir);
                r.mass = rowMass(a, b, r.sA, r.sB, true);
                r.position = dot(dir, j.d);
            } else {
                r.sA = r.sB = dir;
                r.mass = rowMass(a, b, dir, dir, false);
                r.position = component(rv, i - 3);
            }
            if (rowDriving(r) && r.settings.frequency > 0) softRow(r, r.position - r.settings.target, dt);
        }
        if (j.linearBlock) {
            j.pointMass = pointMassOf(a, b, j.rA, j.rB);
            j.pointBias = j.d * j.rate;
        }
        if (j.angularBlock) {
            j.angularMass = angularSum.inverse();
            j.angularBias = rotationError(fb * fa.conjugate()) * j.rate;
        }
        break;
    }
    case JointType::Distance: {
        float l = length(j.d);
        j.axis = l > 1e-6f ? j.d / l : Vec3{0, 1, 0};
        j.position = l;
        Vec3 sA = cross(j.rA, j.axis), sB = cross(j.rB, j.axis);
        j.axialMass = rowMass(a, b, sA, sB, true);
        if (j.frequency > 0 && j.axialMass > 0) {
            float omega = 2.0f * kPi * j.frequency;
            float stiffness = j.axialMass * omega * omega;
            float damping = 2.0f * j.axialMass * j.dampingRatio * omega;
            float g = dt * (damping + dt * stiffness);
            j.softGamma = g > 0 ? 1.0f / g : 0.0f;
            j.softBias = (l - j.restLength) * dt * stiffness * j.softGamma;
            j.softMass = 1.0f / (1.0f / j.axialMass + j.softGamma);
        }
        break;
    }
    }

    if (!settings.warmStarting) {
        j.pointImpulse = {};
        j.angularImpulse = {};
        j.perpendicularImpulse[0] = j.perpendicularImpulse[1] = 0;
        j.lowerImpulse = j.upperImpulse = j.motorImpulse = j.axialImpulse = 0;
        j.swingImpulse = 0;
        j.frictionImpulse = {};
        j.driveImpulse = {};
        for (AxisRow &r : j.rows) r.impulse = r.lowerImpulse = r.upperImpulse = r.driveImpulse = 0;
    }
    if (!j.motor) j.motorImpulse = 0;
    if (!j.limit) j.lowerImpulse = j.upperImpulse = 0;
    if (j.type == JointType::ConeTwist) {
        if (!coneDriving(j)) j.driveImpulse = {};
        if (j.frictionTorque <= 0) j.frictionImpulse = {};
    }
    if (j.type == JointType::SixDof) {
        if (!j.linearBlock) j.pointImpulse = {};
        if (!j.angularBlock) j.angularImpulse = {};
        for (int i = 0; i < 6; ++i) {
            AxisRow &r = j.rows[std::size_t(i)];
            if (r.settings.motion != Motion::Limited) r.lowerImpulse = r.upperImpulse = 0;
            if (r.settings.motion != Motion::Locked || rowInBlock(j, i)) r.impulse = 0;
            if (!rowDriving(r)) r.driveImpulse = 0;
        }
    }

    switch (j.type) {
    case JointType::Ball: applyPoint(a, b, j.rA, j.rB, j.pointImpulse); break;
    case JointType::Fixed:
        applyPoint(a, b, j.rA, j.rB, j.pointImpulse);
        applyAngular(a, b, j.angularImpulse);
        break;
    case JointType::Hinge:
        applyPoint(a, b, j.rA, j.rB, j.pointImpulse);
        applyAngular(a, b, j.basis1 * j.perpendicularImpulse[0] + j.basis2 * j.perpendicularImpulse[1] +
                               j.axis * (j.motorImpulse + j.lowerImpulse - j.upperImpulse));
        break;
    case JointType::Slider: {
        Vec3 arm = j.rA + j.d;
        applyLinearRow(a, b, j.basis1, cross(arm, j.basis1), cross(j.rB, j.basis1), j.perpendicularImpulse[0]);
        applyLinearRow(a, b, j.basis2, cross(arm, j.basis2), cross(j.rB, j.basis2), j.perpendicularImpulse[1]);
        applyAngular(a, b, j.angularImpulse);
        applyLinearRow(a, b, j.axis, cross(arm, j.axis), cross(j.rB, j.axis), j.motorImpulse + j.lowerImpulse - j.upperImpulse);
        break;
    }
    case JointType::Distance:
        applyLinearRow(a, b, j.axis, cross(j.rA, j.axis), cross(j.rB, j.axis), j.axialImpulse + j.lowerImpulse - j.upperImpulse);
        break;
    case JointType::ConeTwist:
        applyPoint(a, b, j.rA, j.rB, j.pointImpulse);
        applyAngular(a, b, j.axis * (j.lowerImpulse - j.upperImpulse) - j.swingAxis * j.swingImpulse + j.frictionImpulse + j.driveImpulse);
        break;
    case JointType::SixDof:
        if (j.linearBlock) applyPoint(a, b, j.rA, j.rB, j.pointImpulse);
        if (j.angularBlock) applyAngular(a, b, j.angularImpulse);
        for (int i = 0; i < 6; ++i) {
            const AxisRow &r = j.rows[std::size_t(i)];
            float total = r.impulse + r.lowerImpulse - r.upperImpulse + r.driveImpulse;
            if (total == 0) continue;
            if (i < 3)
                applyLinearRow(a, b, r.direction, r.sA, r.sB, total);
            else
                applyAngular(a, b, r.direction * total);
        }
        break;
    }
}

void solveJoint(JointData &j, BodyData &a, BodyData &b, float dt) {
    switch (j.type) {
    case JointType::Ball: solvePoint(j, a, b); break;
    case JointType::Fixed: {
        Vec3 linear = -(b.linearVelocity + cross(b.angularVelocity, j.rB) - a.linearVelocity - cross(a.angularVelocity, j.rA) + j.pointBias);
        Vec3 angular = -(b.angularVelocity - a.angularVelocity + j.angularBias);
        Vec3 l = j.angularMass * (angular - j.couplingAngular * (j.pointMass * linear));
        Vec3 p = j.pointMass * (linear - j.couplingLinear * l);
        j.pointImpulse += p;
        j.angularImpulse += l;
        applyPoint(a, b, j.rA, j.rB, p);
        applyAngular(a, b, l);
        break;
    }
    case JointType::Hinge: {
        if (j.motor) {
            float cdot = dot(b.angularVelocity - a.angularVelocity, j.axis) - j.motorSpeed;
            float lambda = clampedAdd(j.motorImpulse, -j.axialMass * cdot, -j.maxMotor * dt, j.maxMotor * dt);
            applyAngular(a, b, j.axis * lambda);
        }
        if (j.limit) {
            float cdot = dot(b.angularVelocity - a.angularVelocity, j.axis);
            float lambda = clampedAdd(j.lowerImpulse, -j.axialMass * (cdot + limitBias(j.position - j.lower, j.rate, dt)), 0, INFINITY);
            applyAngular(a, b, j.axis * lambda);
            cdot = -dot(b.angularVelocity - a.angularVelocity, j.axis);
            lambda = clampedAdd(j.upperImpulse, -j.axialMass * (cdot + limitBias(j.upper - j.position, j.rate, dt)), 0, INFINITY);
            applyAngular(a, b, j.axis * -lambda);
        }
        Vec3 w = b.angularVelocity - a.angularVelocity;
        float r1 = -(dot(w, j.basis1) + j.perpendicularBias[0]);
        float r2 = -(dot(w, j.basis2) + j.perpendicularBias[1]);
        float l1 = j.perpendicularMass[0] * r1 + j.perpendicularMass[1] * r2;
        float l2 = j.perpendicularMass[1] * r1 + j.perpendicularMass[2] * r2;
        j.perpendicularImpulse[0] += l1;
        j.perpendicularImpulse[1] += l2;
        applyAngular(a, b, j.basis1 * l1 + j.basis2 * l2);
        solvePoint(j, a, b);
        break;
    }
    case JointType::Slider: {
        Vec3 arm = j.rA + j.d;
        Vec3 sA = cross(arm, j.axis), sB = cross(j.rB, j.axis);
        if (j.motor) {
            float cdot = linearRowVelocity(a, b, j.axis, sA, sB) - j.motorSpeed;
            float lambda = clampedAdd(j.motorImpulse, -j.axialMass * cdot, -j.maxMotor * dt, j.maxMotor * dt);
            applyLinearRow(a, b, j.axis, sA, sB, lambda);
        }
        if (j.limit) {
            float cdot = linearRowVelocity(a, b, j.axis, sA, sB);
            float lambda = clampedAdd(j.lowerImpulse, -j.axialMass * (cdot + limitBias(j.position - j.lower, j.rate, dt)), 0, INFINITY);
            applyLinearRow(a, b, j.axis, sA, sB, lambda);
            cdot = -linearRowVelocity(a, b, j.axis, sA, sB);
            lambda = clampedAdd(j.upperImpulse, -j.axialMass * (cdot + limitBias(j.upper - j.position, j.rate, dt)), 0, INFINITY);
            applyLinearRow(a, b, j.axis, sA, sB, -lambda);
        }
        solveLock(j, a, b);
        Vec3 sA1 = cross(arm, j.basis1), sA2 = cross(arm, j.basis2);
        Vec3 sB1 = cross(j.rB, j.basis1), sB2 = cross(j.rB, j.basis2);
        float r1 = -(linearRowVelocity(a, b, j.basis1, sA1, sB1) + j.perpendicularBias[0]);
        float r2 = -(linearRowVelocity(a, b, j.basis2, sA2, sB2) + j.perpendicularBias[1]);
        float l1 = j.perpendicularMass[0] * r1 + j.perpendicularMass[1] * r2;
        float l2 = j.perpendicularMass[1] * r1 + j.perpendicularMass[2] * r2;
        j.perpendicularImpulse[0] += l1;
        j.perpendicularImpulse[1] += l2;
        applyLinearRow(a, b, j.basis1, sA1, sB1, l1);
        applyLinearRow(a, b, j.basis2, sA2, sB2, l2);
        break;
    }
    case JointType::Distance: {
        Vec3 sA = cross(j.rA, j.axis), sB = cross(j.rB, j.axis);
        bool rigid = j.frequency <= 0 && j.minDistance >= j.maxDistance;
        if (rigid) {
            float cdot = linearRowVelocity(a, b, j.axis, sA, sB);
            float lambda = -j.axialMass * (cdot + (j.position - j.restLength) * j.rate);
            j.axialImpulse += lambda;
            applyLinearRow(a, b, j.axis, sA, sB, lambda);
            break;
        }
        if (j.frequency > 0) {
            float cdot = linearRowVelocity(a, b, j.axis, sA, sB);
            float lambda = -j.softMass * (cdot + j.softBias + j.softGamma * j.axialImpulse);
            j.axialImpulse += lambda;
            applyLinearRow(a, b, j.axis, sA, sB, lambda);
        }
        if (j.minDistance > 0) {
            float cdot = linearRowVelocity(a, b, j.axis, sA, sB);
            float lambda = clampedAdd(j.lowerImpulse, -j.axialMass * (cdot + limitBias(j.position - j.minDistance, j.rate, dt)), 0, INFINITY);
            applyLinearRow(a, b, j.axis, sA, sB, lambda);
        }
        if (j.maxDistance > 0) {
            float cdot = -linearRowVelocity(a, b, j.axis, sA, sB);
            float lambda = clampedAdd(j.upperImpulse, -j.axialMass * (cdot + limitBias(j.maxDistance - j.position, j.rate, dt)), 0, INFINITY);
            applyLinearRow(a, b, j.axis, sA, sB, -lambda);
        }
        break;
    }
    case JointType::ConeTwist: {
        if (j.frictionTorque > 0 && !coneDriving(j)) {
            Vec3 old = j.frictionImpulse;
            Vec3 total = clampLength(old + j.angularMass * -(b.angularVelocity - a.angularVelocity), j.frictionTorque * dt);
            j.frictionImpulse = total;
            applyAngular(a, b, total - old);
        }
        if (coneDriving(j)) {
            Vec3 old = j.driveImpulse;
            Vec3 lambda = j.driveMass * -((b.angularVelocity - a.angularVelocity) + j.driveBias + j.driveGamma * old);
            Vec3 total = clampLength(old + lambda, j.driveMaxTorque * dt);
            j.driveImpulse = total;
            applyAngular(a, b, total - old);
        }
        if (j.limit) {
            float cdot = dot(b.angularVelocity - a.angularVelocity, j.axis);
            float lambda = clampedAdd(j.lowerImpulse, -j.axialMass * (cdot + limitBias(j.position - j.lower, j.rate, dt)), 0, INFINITY);
            applyAngular(a, b, j.axis * lambda);
            cdot = -dot(b.angularVelocity - a.angularVelocity, j.axis);
            lambda = clampedAdd(j.upperImpulse, -j.axialMass * (cdot + limitBias(j.upper - j.position, j.rate, dt)), 0, INFINITY);
            applyAngular(a, b, j.axis * -lambda);
        }
        if (j.swingMass > 0) {
            float cdot = -dot(b.angularVelocity - a.angularVelocity, j.swingAxis);
            float lambda = clampedAdd(j.swingImpulse, -j.swingMass * (cdot + limitBias(j.swingError, j.rate, dt)), 0, INFINITY);
            applyAngular(a, b, j.swingAxis * -lambda);
        }
        solvePoint(j, a, b);
        break;
    }
    case JointType::SixDof: {
        for (int i = 0; i < 6; ++i) {
            AxisRow &r = j.rows[std::size_t(i)];
            bool linear = i < 3;
            auto velocity = [&] {
                return linear ? linearRowVelocity(a, b, r.direction, r.sA, r.sB) : dot(b.angularVelocity - a.angularVelocity, r.direction);
            };
            auto apply = [&](float lambda) {
                if (linear)
                    applyLinearRow(a, b, r.direction, r.sA, r.sB, lambda);
                else
                    applyAngular(a, b, r.direction * lambda);
            };
            const AxisSettings &set = r.settings;
            if (rowDriving(r)) {
                float limit = set.maxEffort * dt;
                if (set.frequency > 0) {
                    float lambda = -r.softMass * (velocity() - set.targetVelocity + r.bias + r.gamma * r.driveImpulse);
                    apply(clampedAdd(r.driveImpulse, lambda, -limit, limit));
                } else {
                    apply(clampedAdd(r.driveImpulse, -r.mass * (velocity() - set.targetVelocity), -limit, limit));
                }
            }
            if (set.motion == Motion::Limited) {
                float lambda = clampedAdd(r.lowerImpulse, -r.mass * (velocity() + limitBias(r.position - set.lower, j.rate, dt)), 0, INFINITY);
                apply(lambda);
                lambda = clampedAdd(r.upperImpulse, -r.mass * (-velocity() + limitBias(set.upper - r.position, j.rate, dt)), 0, INFINITY);
                apply(-lambda);
            }
            if (set.motion == Motion::Locked && !rowInBlock(j, i)) {
                float lambda = -r.mass * (velocity() + r.position * j.rate);
                r.impulse += lambda;
                apply(lambda);
            }
        }
        if (j.angularBlock) solveLock(j, a, b);
        if (j.linearBlock) solvePoint(j, a, b);
        break;
    }
    }
}

}
