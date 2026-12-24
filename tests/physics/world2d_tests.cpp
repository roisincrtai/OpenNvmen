#include "../check.hpp"
#include "physics/world2d.hpp"

#include <string>

using namespace numen;
using namespace numen::physics2d;
using numen::testing::check;

namespace {

constexpr float g = 10;
constexpr float dt = 1.0f / 60.0f;

bool near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

BodyId addGround(World &world, float top = 0, float friction = 0.6f) {
    BodySettings s;
    s.type = BodyType::Static;
    s.shapes = {Shape::box({50, 0.5f})};
    s.position = {0, top - 0.5f};
    s.friction = friction;
    return world.createBody(s);
}

BodyId addSlope(World &world, float angle, float friction) {
    BodySettings s;
    s.type = BodyType::Static;
    s.shapes = {Shape::box({50, 0.5f})};
    s.angle = angle;
    s.position = Rotation::of(angle).apply({0, -0.5f});
    s.friction = friction;
    return world.createBody(s);
}

BodyId addBox(World &world, Vec2 at, Vec2 half = {0.5f, 0.5f}, float friction = 0.6f) {
    BodySettings s;
    s.shapes = {Shape::box(half)};
    s.position = at;
    s.friction = friction;
    return world.createBody(s);
}

BodyId addBall(World &world, Vec2 at, float radius, float restitution = 0, float friction = 0.6f) {
    BodySettings s;
    s.shapes = {Shape::circle(radius)};
    s.position = at;
    s.restitution = restitution;
    s.friction = friction;
    return world.createBody(s);
}

void run(World &world, float seconds) {
    for (int i = 0; i < int(seconds / dt + 0.5f); ++i) world.step();
}

void shapes() {
    Shape box = Shape::box({1, 0.5f});
    check(near(box.area(), 2, 1e-5f), "a 2 by 1 box has an area of 2");
    check(near(box.inertia(3), 3 * 2 * (4 + 1) / 12.0f, 1e-4f), "and the inertia of a plate, m (w² + h²) / 12");
    Shape disc = Shape::circle(0.5f, {1, 2});
    check(near(disc.area(), kPi * 0.25f, 1e-5f) && disc.centroid() == Vec2{1, 2}, "a circle's area and centre");
    check(near(disc.inertia(2), 0.5f * 2 * kPi * 0.25f * 0.25f, 1e-5f), "and a disc's inertia m r² / 2");
    Shape capsule = Shape::capsule({-1, 0}, {1, 0}, 0.5f);
    check(near(capsule.area(), 2 + kPi * 0.25f, 1e-4f), "a capsule is a rectangle and a circle");
    Shape hull = Shape::polygon({{0, 0}, {2, 0}, {2, 2}, {0, 2}, {1, 1}, {1, 0}});
    check(hull.count() == 4, "a polygon is the hull of its points, without the inner and collinear ones");
    Shape triangle = Shape::polygon({{0, 0}, {3, 0}, {0, 3}});
    check(near(triangle.centroid().x, 1, 1e-5f) && near(triangle.centroid().y, 1, 1e-5f), "a triangle's centroid is the mean of its corners");
    check(triangle.contains({}, {0.5f, 0.5f}) && !triangle.contains({}, {2, 2}), "a point inside it is contained and one outside is not");
    bool threw = false;
    try {
        Shape::polygon({{0, 0}, {1, 1}, {2, 2}});
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    check(threw, "points in a line make no polygon");
}

void manifolds() {
    Shape box = Shape::box({0.5f, 0.5f});
    Manifold m = collide(box, {}, box, {{0.2f, 0.99f}, {}}, 0.02f);
    check(m.count == 2 && near(m.normal.y, 1, 1e-5f), "a box resting on a box touches at two points, pushing up");
    check(m.count == 2 && near(m.points[0].separation, -0.01f, 1e-5f) && near(m.points[1].separation, -0.01f, 1e-5f), "with the overlap as their separation");
    Manifold c = collide(Shape::circle(0.5f), {{0, 0.95f}, {}}, box, {}, 0.02f);
    check(c.count == 1 && near(c.normal.y, -1, 1e-5f) && near(c.points[0].separation, -0.05f, 1e-5f), "a ball on a box touches at one point, the normal from the ball to the box");
    Manifold far = collide(Shape::circle(0.5f), {{0, 1.1f}, {}}, box, {}, 0.02f);
    check(far.count == 0, "and not at all when the gap is wider than the margin");
    Manifold lying = collide(Shape::capsule({-1, 0}, {1, 0}, 0.25f), {{0, 0.74f}, {}}, box, {}, 0.02f);
    check(lying.count == 2, "a capsule lying on a box touches at two points");
    Manifold corner = collide(Shape::box({0.5f, 0.5f}, {}, 0, 0.1f), {}, Shape::box({0.5f, 0.5f}, {}, 0, 0.1f), {{1.25f, 1.25f}, {}}, 0.2f);
    check(corner.count == 1 && near(corner.normal.x, corner.normal.y, 1e-4f) && near(corner.points[0].separation, std::sqrt(2.0f) * 0.25f - 0.2f, 1e-3f),
          "two rounded boxes corner to corner touch at their rounded corners, along the diagonal: " + std::to_string(corner.count ? corner.points[0].separation : 0.0f));
    Distance d = distance(Shape::circle(1), {}, box, {{3, 0}, {}});
    check(near(d.distance, 1.5f, 1e-4f), "the distance from a circle to a box is between their surfaces");
}

void falling() {
    World world;
    BodyId ball = addBall(world, {0, 100}, 0.5f);
    run(world, 2);
    float expected = 100 - 0.5f * g * 4;
    check(near(world.position(ball).y, expected, 0.06f), "a ball falls ½ g t²: " + std::to_string(world.position(ball).y));
    check(near(world.linearVelocity(ball).y, -g * 2, 1e-3f), "at g t");
}

void bouncing() {
    World world;
    addGround(world);
    BodyId ball = addBall(world, {0, 2.5f}, 0.5f, 0.5f);
    float highest = 0;
    bool bounced = false;
    for (int i = 0; i < 180; ++i) {
        world.step();
        if (world.linearVelocity(ball).y > 0.5f) bounced = true;
        if (bounced) highest = std::max(highest, world.position(ball).y - 0.5f);
    }
    check(bounced && near(highest, 0.25f * 2, 0.06f), "a ball with restitution ½ bounces to a quarter of its drop: " + std::to_string(highest));
}

void stacking() {
    World world;
    addGround(world);
    std::vector<BodyId> boxes;
    const int rows = 12;
    for (int row = 0; row < rows; ++row)
        for (int k = 0; k < rows - row; ++k) boxes.push_back(addBox(world, {float(k) - 0.5f * float(rows - row - 1), 0.5f + float(row)}));
    BodyId top = boxes.back();
    Vec2 start = world.position(top);
    run(world, 8);
    check(length(world.position(top) - start) < 0.05f, "a pyramid of 78 boxes stands: its top moved " + std::to_string(length(world.position(top) - start)));
    float worst = 0;
    for (BodyId b : boxes) worst = std::max(worst, std::fabs(world.angle(b)));
    check(worst < 0.02f, "with no box tipped");
    check(world.statistics().awake == 0, "and it falls asleep: " + std::to_string(world.statistics().awake));
    BodyId ball = addBall(world, {-5.5f, 3}, 0.5f);
    world.setLinearVelocity(ball, {8, 0});
    run(world, 0.5f);
    check(world.statistics().awake > 1, "a ball hitting it wakes it");
}

void slopes() {
    {
        World world;
        float angle = 20 * kPi / 180;
        addSlope(world, angle, 0.6f);
        BodyId box = addBox(world, Rotation::of(angle).apply({0, 0.5f}), {0.5f, 0.5f}, 0.6f);
        world.setTransform(box, Rotation::of(angle).apply({0, 0.5f}), angle);
        Vec2 start = world.position(box);
        run(world, 2);
        check(length(world.position(box) - start) < 0.01f, "a box on a 20° slope with friction 0.6 stays put");
    }
    {
        World world;
        float angle = 40 * kPi / 180;
        addSlope(world, angle, 0.3f);
        BodyId box = addBox(world, {}, {0.5f, 0.5f}, 0.3f);
        world.setTransform(box, Rotation::of(angle).apply({0, 0.5f}), angle);
        Vec2 start = world.position(box);
        run(world, 1);
        float expected = 0.5f * g * (std::sin(angle) - 0.3f * std::cos(angle));
        float moved = length(world.position(box) - start);
        check(near(moved, expected, 0.05f * expected), "on a 40° slope with friction 0.3 it slides at g (sin θ − μ cos θ): " + std::to_string(moved / expected));
    }
    {
        World world;
        float angle = 20 * kPi / 180;
        addSlope(world, angle, 0.8f);
        BodyId disc = addBall(world, Rotation::of(angle).apply({0, 0.5f}), 0.5f, 0, 0.8f);
        Vec2 start = world.position(disc);
        run(world, 1);
        float expected = 0.5f * (2.0f / 3.0f) * g * std::sin(angle);
        float moved = length(world.position(disc) - start);
        check(near(moved, expected, 0.03f * expected), "a disc rolls down a slope at two thirds of g sin θ: " + std::to_string(moved / expected));
        Vec2 v = world.linearVelocity(disc);
        check(near(std::fabs(world.angularVelocity(disc)) * 0.5f, length(v), 0.03f * length(v)), "without slipping");
    }
}

void momentum() {
    WorldSettings s;
    s.gravity = {};
    World world(s);
    BodyId a = addBox(world, {-3, 0.3f});
    BodyId b = addBox(world, {0, 0}, {0.5f, 1});
    world.setLinearVelocity(a, {5, 0});
    world.setAngularVelocity(a, 1);
    Vec2 p0 = world.linearMomentum();
    float l0 = world.angularMomentum();
    float e0 = world.kineticEnergy();
    run(world, 2);
    check(length(world.linearMomentum() - p0) < 1e-4f * length(p0), "two boxes knocking together keep their momentum");
    check(std::fabs(world.angularMomentum() - l0) < 1e-2f * std::fabs(l0) + 1e-2f, "and their angular momentum");
    check(world.kineticEnergy() <= e0 * 1.001f, "and gain no energy");
    check(world.linearVelocity(b).x > 1, "the struck box moves off");
}

void pendulum() {
    World world;
    BodySettings pivot;
    pivot.type = BodyType::Static;
    pivot.shapes = {Shape::circle(0.05f)};
    pivot.position = {0, 2};
    pivot.mask = 0;
    BodyId anchor = world.createBody(pivot);
    BodyId bob = addBall(world, {1, 2}, 0.1f);
    RevoluteJointSettings r;
    r.a = anchor;
    r.b = bob;
    r.anchor = {0, 2};
    world.createJoint(r);
    auto energy = [&] { return world.kineticEnergy() + world.mass(bob) * g * world.position(bob).y; };
    float e0 = energy(), worstGain = 0, worstLoss = 0, worstGap = 0;
    for (int i = 0; i < 300; ++i) {
        world.step();
        float e = energy();
        worstGain = std::max(worstGain, (e - e0) / e0);
        worstLoss = std::max(worstLoss, (e0 - e) / e0);
        worstGap = std::max(worstGap, std::fabs(length(world.position(bob) - Vec2{0, 2}) - 1));
    }
    check(worstGain < 0.01f && worstLoss < 0.03f, "a pendulum on a revolute joint keeps its energy: gain " + std::to_string(worstGain) + ", loss " + std::to_string(worstLoss));
    check(worstGap < 0.005f, "and its length: " + std::to_string(worstGap));

    World small;
    BodyId anchor2 = small.createBody(pivot);
    BodyId bob2 = addBall(small, Rotation::of(0.1f).apply({0, -1}) + Vec2{0, 2}, 0.1f);
    r.a = anchor2;
    r.b = bob2;
    small.createJoint(r);
    auto swing = [&] { return std::atan2(small.position(bob2).x, 2 - small.position(bob2).y); };
    float last = swing();
    std::vector<float> crossings;
    for (int i = 0; i < 600 && crossings.size() < 5; ++i) {
        small.step();
        float now = swing();
        if ((last < 0) != (now < 0)) crossings.push_back((float(i) + last / (last - now)) * dt);
        last = now;
    }
    float period = crossings.size() >= 5 ? (crossings[4] - crossings[0]) / 2 : 0;
    float expected = 2 * kPi * std::sqrt((0.5f * 0.01f + 1) / g);
    check(near(period, expected, 0.01f * expected), "a small swing has the period 2π √(I / m g L): " + std::to_string(period / expected));
}

void joints() {
    {
        World world;
        addGround(world, -10);
        BodySettings wall;
        wall.type = BodyType::Static;
        wall.shapes = {Shape::box({0.1f, 1})};
        BodyId base = world.createBody(wall);
        BodyId slider = addBox(world, {0, 0}, {0.2f, 0.2f});
        PrismaticJointSettings p;
        p.a = base;
        p.b = slider;
        p.anchor = {0, 0};
        p.axis = {0, 1};
        p.limit = true;
        p.lower = -0.5f;
        p.upper = 0.5f;
        JointId j = world.createJoint(p);
        run(world, 1);
        check(near(world.jointTranslation(j), -0.5f, 0.01f) && std::fabs(world.position(slider).x) < 0.005f, "a prismatic joint slides along its axis to its lower limit");
        world.setMotor(j, true, 1, 100);
        run(world, 0.5f);
        check(near(world.linearVelocity(slider).y, 1, 0.02f), "and its motor drives it at the speed asked for");
        run(world, 1);
        check(near(world.jointTranslation(j), 0.5f, 0.01f), "up to its upper limit");
    }
    {
        World world;
        BodySettings wall;
        wall.type = BodyType::Static;
        wall.shapes = {Shape::box({0.1f, 1})};
        BodyId base = world.createBody(wall);
        BodyId beam = addBox(world, {1.1f, 0}, {1, 0.1f});
        WeldJointSettings w;
        w.a = base;
        w.b = beam;
        w.anchor = {0.1f, 0};
        JointId weld = world.createJoint(w);
        run(world, 2);
        check(std::fabs(world.position(beam).y) < 0.01f && std::fabs(world.angle(beam)) < 0.01f, "a weld holds a cantilever level");
        float m = world.mass(beam);
        check(near(world.jointForce(weld).y, m * g, 0.03f * m * g), "carrying its weight: " + std::to_string(world.jointForce(weld).y / (m * g)));
        check(near(std::fabs(world.jointTorque(weld)), m * g * 1, 0.03f * m * g), "and its moment: " + std::to_string(world.jointTorque(weld) / (m * g)));
        world.setBreakLimits(weld, 0, 0.5f * m * g);
        world.step();
        check(!world.valid(weld) && world.brokenJoints().size() == 1, "a weld weaker than the moment breaks: " + std::to_string(world.brokenJoints().size()) + " broken");
    }
    {
        World world;
        BodySettings pivot;
        pivot.type = BodyType::Static;
        pivot.shapes = {Shape::circle(0.05f)};
        pivot.position = {0, 3};
        BodyId anchor = world.createBody(pivot);
        BodyId weight = addBox(world, {0, 2}, {0.1f, 0.1f});
        DistanceJointSettings d;
        d.a = anchor;
        d.b = weight;
        d.anchorA = {0, 3};
        d.anchorB = {0, 2};
        d.spring = true;
        d.frequency = 1;
        d.dampingRatio = 0;
        JointId spring = world.createJoint(d);
        world.setTransform(weight, {0, 1.8f}, 0);
        float last = world.position(weight).y, lastV = 0;
        std::vector<float> tops;
        for (int i = 0; i < 400 && tops.size() < 3; ++i) {
            world.step();
            float v = world.linearVelocity(weight).y;
            if (lastV > 0 && v <= 0) tops.push_back(float(i) * dt);
            lastV = v;
            last = world.position(weight).y;
        }
        (void)last;
        float period = tops.size() >= 3 ? (tops[2] - tops[0]) / 2 : 0;
        check(near(period, 1, 0.03f), "a 1 Hz distance spring bounces once a second: " + std::to_string(period));
        check(world.valid(spring), "and stays whole");
    }
    {
        World world;
        addGround(world);
        BodyId box = addBox(world, {0, 0.5f});
        MouseJointSettings m;
        m.body = box;
        m.target = {0, 1};
        m.frequency = 5;
        m.dampingRatio = 0.7f;
        JointId mouse = world.createJoint(m);
        world.setMouseTarget(mouse, {3, 2});
        run(world, 2);
        Vec2 held = world.transform(box).apply({0, 0.5f});
        check(length(held - Vec2{3, 2}) < 0.05f, "a mouse joint drags a box by the point it was picked up to where the pointer is: " + std::to_string(held.x) + ", " + std::to_string(held.y));
    }
}

void continuous() {
    World world;
    world.settings().gravity = {};
    BodySettings wall;
    wall.type = BodyType::Static;
    wall.shapes = {Shape::box({0.02f, 2})};
    wall.position = {5, 0};
    world.createBody(wall);
    BodySettings bullet;
    bullet.shapes = {Shape::circle(0.05f)};
    bullet.bullet = true;
    bullet.linearVelocity = {300, 0};
    BodyId shot = world.createBody(bullet);
    bullet.bullet = false;
    bullet.position = {0, 1};
    BodyId ball = world.createBody(bullet);
    run(world, 0.2f);
    check(world.position(shot).x < 5, "a bullet at 300 m/s does not pass through a 4 cm wall: " + std::to_string(world.position(shot).x));
    check(world.position(ball).x < 5, "nor does a fast ball that is not a bullet");
}

void sensors() {
    World world;
    BodySettings zone;
    zone.type = BodyType::Static;
    zone.sensor = true;
    zone.shapes = {Shape::box({1, 0.5f})};
    BodyId sensor = world.createBody(zone);
    BodyId ball = addBall(world, {0, 2}, 0.2f);
    int begins = 0, ends = 0;
    for (int i = 0; i < 120; ++i) {
        world.step();
        for (const SensorEvent &e : world.sensorEvents()) {
            if (e.sensor == sensor && e.visitor == ball) (e.begin ? begins : ends)++;
        }
    }
    check(begins == 1 && ends == 1, "a ball falling through a sensor enters and leaves it once each: " + std::to_string(begins) + " " + std::to_string(ends));
    check(world.position(ball).y < -1, "without being stopped");
}

void queries() {
    World world;
    world.settings().gravity = {};
    BodyId ball = addBall(world, {5, 0}, 1);
    BodyId box = addBox(world, {0, 5});
    auto ray = world.rayCast({0, 0}, {10, 0});
    check(ray && ray->body == ball && near(ray->fraction, 0.4f, 1e-3f) && near(ray->point.x, 4, 2e-3f) && near(ray->normal.x, -1, 1e-3f), "a ray finds the near side of a circle");
    auto up = world.rayCast({0, 0}, {0, 10});
    check(up && up->body == box && near(up->point.y, 4.5f, 2e-3f) && near(up->normal.y, -1, 1e-3f), "and the bottom face of a box");
    check(!world.rayCast({0, 0}, {-10, 0}), "and nothing where there is nothing");
    auto sweep = world.shapeCast(Shape::circle(0.5f), {0, 0}, 0, {10, 0});
    check(sweep && sweep->body == ball && near(sweep->fraction * 10, 3.5f, 2e-3f), "a swept circle stops where it touches");
    check(world.overlapPoint({5.5f, 0.2f}).size() == 1 && world.overlapPoint({2, 2}).empty(), "a point is inside the ball and outside everything");
    check(world.overlapShape(Shape::box({0.5f, 0.5f}), {0.3f, 4.2f}, 0.3f).size() == 1, "a box overlapping the box is found");
}

struct Walker {
    World world;
    std::optional<Character> who;
    void make(Vec2 at) { who.emplace(world, at); }
    void walk(float speed, float seconds, bool jump = false) {
        for (int i = 0; i < int(seconds / dt + 0.5f); ++i) {
            world.step();
            Vec2 v = who->velocity();
            v.x = speed;
            if (who->grounded()) v.y = jump ? 5.0f : 0.0f;
            else v.y -= g * dt;
            who->move(v, dt);
        }
    }
};

void character() {
    {
        Walker w;
        addGround(w.world);
        w.make({0, 0.2f});
        w.walk(0, 1);
        check(w.who->grounded() && w.who->position().y >= 0 && w.who->position().y < 0.02f, "a character falls onto the ground and stands on it");
        w.walk(4, 1);
        check(near(w.who->position().x, 4, 0.1f), "it walks at the speed asked for: " + std::to_string(w.who->position().x));
        w.walk(0, 0.1f, true);
        check(!w.who->grounded(), "it jumps");
        w.walk(0, 1.5f);
        check(w.who->grounded() && w.who->position().y < 0.02f, "and lands");
    }
    {
        Walker w;
        float angle = 30 * kPi / 180;
        addSlope(w.world, angle, 0.6f);
        w.make({0, 0.3f});
        w.walk(0, 1);
        Vec2 rest = w.who->position();
        w.walk(0, 1);
        check(w.who->grounded() && length(w.who->position() - rest) < 0.005f, "it stands on a 30° slope without sliding");
        w.walk(-2, 1);
        check(w.who->position().y < rest.y - 0.8f, "and walks down it: " + std::to_string(w.who->position().y - rest.y));
        w.walk(2, 2);
        check(w.who->position().y > rest.y + 0.8f, "and up it");
    }
    {
        Walker w;
        addGround(w.world);
        BodySettings ramp;
        ramp.type = BodyType::Static;
        ramp.shapes = {Shape::polygon({{2, 0}, {6, 0}, {6, 4 * std::tan(60 * kPi / 180)}})};
        w.world.createBody(ramp);
        w.make({0, 0.01f});
        w.walk(3, 3);
        check(w.who->position().y < 0.6f, "it cannot walk up a 60° slope: " + std::to_string(w.who->position().y));
    }
    {
        Walker w;
        addGround(w.world);
        BodySettings step;
        step.type = BodyType::Static;
        step.shapes = {Shape::box({3, 0.1f})};
        step.position = {4, 0.1f};
        w.world.createBody(step);
        BodySettings wall = step;
        wall.shapes = {Shape::box({0.2f, 1})};
        wall.position = {9, 1};
        w.world.createBody(wall);
        w.make({0, 0.01f});
        w.walk(3, 2);
        check(w.who->position().x > 3.5f && near(w.who->position().y, 0.2f, 0.03f), "it steps up onto a 20 cm step: " + std::to_string(w.who->position().y));
        w.walk(3, 2);
        check(w.who->position().x < 9 - 0.2f - 0.29f && w.who->position().x > 8, "and is stopped by a wall: " + std::to_string(w.who->position().x));
    }
    {
        Walker w;
        BodySettings platform;
        platform.type = BodyType::Kinematic;
        platform.shapes = {Shape::box({2, 0.1f})};
        platform.position = {0, -0.1f};
        platform.linearVelocity = {2, 0};
        BodyId carrier = w.world.createBody(platform);
        w.make({0, 0.01f});
        w.walk(0, 1);
        check(near(w.who->position().x - w.world.position(carrier).x, 0, 0.1f) && w.who->grounded(), "it rides a moving platform");
    }
    {
        Walker w;
        addGround(w.world);
        BodyId crate = addBox(w.world, {2, 0.5f});
        w.make({0, 0.01f});
        w.walk(2, 1.5f);
        check(w.world.position(crate).x > 2.3f, "it pushes a crate");
    }
}

void determinism() {
    auto once = [] {
        World world;
        addGround(world);
        for (int i = 0; i < 20; ++i) addBox(world, {float(i % 5) * 0.3f, 1 + float(i)}, {0.3f, 0.2f});
        for (int i = 0; i < 10; ++i) addBall(world, {float(i) * 0.2f - 1, 30 + float(i)}, 0.25f, 0.3f);
        run(world, 4);
        std::vector<float> out;
        std::vector<DebugLine> lines;
        world.debugLines(lines);
        for (const DebugLine &l : lines) {
            out.push_back(l.a.x);
            out.push_back(l.a.y);
        }
        return out;
    };
    std::vector<float> first = once();
    check(!first.empty() && first == once(), "two identical runs are bit for bit the same, as their debug lines show");
}

}

int main() {
    shapes();
    manifolds();
    falling();
    bouncing();
    stacking();
    slopes();
    momentum();
    pendulum();
    joints();
    continuous();
    sensors();
    queries();
    character();
    determinism();
    return numen::testing::finish("physics world2d");
}
