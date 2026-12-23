#include "physics/bodies.hpp"

namespace numen::physics {

namespace {

void applyPoint(BodyData &a, BodyData &b, Vec3 rA, Vec3 rB, Vec3 p) {
    a.linearVelocity = a.linearVelocity - p * a.inverseMass;
    a.angularVelocity = a.angularVelocity - a.inverseInertia * cross(rA, p);
    b.linearVelocity = b.linearVelocity + p * b.inverseMass;
    b.angularVelocity = b.angularVelocity + b.inverseInertia * cross(rB, p);
}

void applyAngular(BodyData &a, BodyData &b, Vec3 l) {
    a.angularVelocity = a.angularVelocity - a.inverseInertia * l;
    b.angularVelocity = b.angularVelocity + b.inverseInertia * l;
}

void applyLinearRow(BodyData &a, BodyData &b, Vec3 dir, Vec3 sA, Vec3 sB, float lambda) {
    a.linearVelocity = a.linearVelocity - dir * (a.inverseMass * lambda);
    a.angularVelocity = a.angularVelocity - a.inverseInertia * (sA * lambda);
    b.linearVelocity = b.linearVelocity + dir * (b.inverseMass * lambda);
    b.angularVelocity = b.angularVelocity + b.inverseInertia * (sB * lambda);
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
    case JointType::Fixed:
        j.pointMass = pointMassOf(a, b, j.rA, j.rB);
        j.pointBias = j.d * j.rate;
        j.angularMass = angularSum.inverse();
        j.angularBias = lockError() * j.rate;
        break;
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
    }
    if (!j.motor) j.motorImpulse = 0;
    if (!j.limit) j.lowerImpulse = j.upperImpulse = 0;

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
    }
}

void solveJoint(JointData &j, BodyData &a, BodyData &b, float dt) {
    switch (j.type) {
    case JointType::Ball: solvePoint(j, a, b); break;
    case JointType::Fixed:
        solveLock(j, a, b);
        solvePoint(j, a, b);
        break;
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
    }
}

}
