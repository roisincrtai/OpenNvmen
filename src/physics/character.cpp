#include "physics/character.hpp"

namespace numen::physics {

CharacterController::CharacterController(const World &world, CharacterSettings settings, Vec3 position)
    : world_(world), settings_(settings), shape_(Shape::capsule(settings.halfHeight, settings.radius)), position_(position) {
    settings_.up = direction(settings_.up, Vec3{0, 1, 0});
    Vec3 y{0, 1, 0};
    float d = dot(y, settings_.up);
    if (d < -0.9999f) {
        orientation_ = Quat::axisAngle({1, 0, 0}, kPi);
    } else {
        Vec3 c = cross(y, settings_.up);
        orientation_ = Quat{c.x, c.y, c.z, 1 + d}.normalized();
    }
    groundNormal_ = settings_.up;
}

bool CharacterController::walkable(Vec3 normal) const { return dot(normal, settings_.up) >= std::cos(settings_.maxSlope) - 1e-4f; }

CharacterController::Sweep CharacterController::sweep(Vec3 start, Vec3 motion) const {
    Sweep s;
    float len = length(motion);
    if (len < 1e-7f) return s;
    float reach = len + settings_.skin;
    auto hit = world_.shapeCast(shape_, poseAt(start), motion * (reach / len), settings_.filter);
    if (!hit) {
        s.travel = len;
        return s;
    }
    s.hit = true;
    s.travel = std::clamp(hit->fraction * reach - settings_.skin, 0.0f, len);
    s.normal = hit->normal;
    s.point = hit->point;
    s.body = hit->body;
    return s;
}

bool CharacterController::supports(const Sweep &s) const {
    if (!s.hit) return false;
    if (walkable(s.normal)) return true;
    Vec3 up = settings_.up;
    Vec3 inward = direction(project(-s.normal, up), Vec3{});
    Vec3 origin = s.point + up * 0.05f + inward * 0.02f;
    auto below = world_.rayCast(origin, -up, 0.1f, settings_.filter);
    return below && walkable(below->normal);
}

Vec3 CharacterController::slide(Vec3 start, Vec3 motion, bool &blocked) const {
    Vec3 up = settings_.up;
    Vec3 position = start;
    Vec3 remaining = motion;
    Vec3 previous;
    bool havePrevious = false;
    blocked = false;
    for (int i = 0; i < settings_.iterations; ++i) {
        float len = length(remaining);
        if (len < 1e-6f) break;
        Sweep s = sweep(position, remaining);
        if (!s.hit) {
            position += remaining;
            break;
        }
        Vec3 dir = remaining / len;
        position += dir * s.travel;
        blocked = true;
        Vec3 n = s.normal;
        if (!walkable(n) && dot(remaining, up) >= -1e-6f) {
            Vec3 flat = project(n, up);
            if (squared(flat) > 1e-8f) n = normalize(flat);
        }
        Vec3 left = remaining - dir * s.travel;
        Vec3 next = left - n * dot(left, n);
        if (havePrevious && dot(next, previous) < 0) {
            Vec3 crease = cross(previous, n);
            next = squared(crease) > 1e-8f ? normalize(crease) * dot(left, normalize(crease)) : Vec3{};
        }
        previous = n;
        havePrevious = true;
        remaining = next;
    }
    return position;
}

void CharacterController::depenetrate() {
    for (int iteration = 0; iteration < 4; ++iteration) {
        Pose pose = poseAt(position_);
        std::vector<BodyId> bodies = world_.overlap(shape_, pose, settings_.filter);
        if (bodies.empty()) return;
        Vec3 push;
        bool any = false;
        for (BodyId id : bodies) {
            ContactSet set = world_.contact(shape_, pose, id, 0);
            float deepest = 0;
            Vec3 normal;
            for (int k = 0; k < set.count; ++k)
                if (set.points[std::size_t(k)].separation < deepest) {
                    deepest = set.points[std::size_t(k)].separation;
                    normal = set.points[std::size_t(k)].normal;
                }
            if (deepest < 0) {
                push += normal * deepest;
                any = true;
            }
        }
        if (!any) return;
        position_ += push + direction(push, settings_.up) * (settings_.skin * 0.5f);
    }
}

void CharacterController::probeGround(bool snap) {
    Vec3 up = settings_.up;
    float distance = settings_.skin * 2.0f + (snap ? settings_.snapDistance : 0.0f);
    Sweep s = sweep(position_, -up * distance);
    if (supports(s)) {
        grounded_ = true;
        jumping_ = false;
        groundNormal_ = s.normal;
        ground_ = s.body;
        position_ = position_ - up * s.travel;
        return;
    }
    grounded_ = false;
    groundNormal_ = up;
    ground_ = {};
}

void CharacterController::move(Vec3 displacement) {
    depenetrate();
    Vec3 up = settings_.up;
    float vertical = dot(displacement, up);
    Vec3 horizontal = displacement - up * vertical;
    bool wasGrounded = grounded_;
    if (squared(horizontal) > 1e-14f) {
        bool blocked = false;
        Vec3 plain = slide(position_, horizontal, blocked);
        Vec3 chosen = plain;
        if (wasGrounded && blocked && settings_.stepHeight > 0) {
            Sweep lift = sweep(position_, up * settings_.stepHeight);
            float h = lift.hit ? lift.travel : settings_.stepHeight;
            Vec3 raised = position_ + up * h;
            bool across = false;
            Vec3 moved = slide(raised, horizontal, across);
            Sweep drop = sweep(moved, -up * (h + settings_.skin * 2.0f));
            float rise = dot(drop.point - footPosition(), up);
            if (supports(drop) && rise <= settings_.stepHeight + settings_.skin) {
                Vec3 landed = moved - up * drop.travel;
                float plainProgress = length(project(plain - position_, up));
                float steppedProgress = length(project(landed - position_, up));
                if (steppedProgress > plainProgress + 1e-4f) chosen = landed;
            }
        }
        position_ = chosen;
    }
    if (std::fabs(vertical) > 1e-7f) {
        bool blocked = false;
        position_ = slide(position_, up * vertical, blocked);
        if (blocked && vertical > 0) verticalSpeed_ = std::min(verticalSpeed_, 0.0f);
    }
    probeGround(wasGrounded && !jumping_ && vertical <= 1e-6f);
}

void CharacterController::update(float seconds, Vec3 walkVelocity) {
    Vec3 up = settings_.up;
    float gravity = dot(world_.settings().gravity, up);
    if (grounded_ && !jumping_)
        verticalSpeed_ = 0;
    else
        verticalSpeed_ += gravity * seconds;
    Vec3 walk = walkVelocity - up * dot(walkVelocity, up);
    move(walk * seconds + up * (verticalSpeed_ * seconds));
    if (grounded_ && verticalSpeed_ < 0) verticalSpeed_ = 0;
}

void CharacterController::jump(float speed) {
    if (!grounded_) return;
    verticalSpeed_ = speed;
    jumping_ = true;
    grounded_ = false;
}

}
