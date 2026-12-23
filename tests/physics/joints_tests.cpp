#include "../check.hpp"
#include "physics/physics.hpp"

#include <string>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

BodyId anchor(World &world, Vec3 position = {}) {
    BodySettings s;
    s.shape = Shape::sphere(0.05f);
    s.type = BodyType::Static;
    s.position = position;
    s.mask = 0;
    return world.createBody(s);
}

BodyId body(World &world, Shape shape, Vec3 position, float angularDamping = 0) {
    BodySettings s;
    s.shape = std::move(shape);
    s.position = position;
    s.angularDamping = angularDamping;
    s.allowSleep = false;
    return world.createBody(s);
}

void run(World &world, float seconds) {
    int steps = int(std::lround(seconds / world.settings().timeStep));
    for (int i = 0; i < steps; ++i) world.step();
}

void pendulum() {
    World world;
    float arm = 1, radius = 0.1f, amplitude = 5 * kPi / 180;
    BodyId pivot = anchor(world);
    BodyId bob = body(world, Shape::sphere(radius), {arm * std::sin(amplitude), -arm * std::cos(amplitude), 0});
    HingeJointSettings hinge;
    hinge.a = pivot;
    hinge.b = bob;
    hinge.axis = {0, 0, 1};
    world.createJoint(hinge);
    float m = world.mass(bob), g = 9.81f;
    float inertia = 0.4f * m * radius * radius + m * arm * arm;
    float expected = 2 * kPi * std::sqrt(inertia / (m * g * arm)) * (1 + amplitude * amplitude / 16);
    std::vector<float> crossings;
    float previousX = world.position(bob).x;
    float t = 0, dt = world.settings().timeStep;
    for (int i = 0; i < 1200; ++i) {
        world.step();
        t += dt;
        float x = world.position(bob).x;
        if ((previousX > 0) != (x > 0)) crossings.push_back(t - dt * x / (x - previousX));
        previousX = x;
    }
    float period = crossings.size() >= 3 ? 2 * (crossings.back() - crossings.front()) / float(crossings.size() - 1) : 0;
    check(std::fabs(period - expected) / expected < 0.01f, "a hinged pendulum swings with the physical-pendulum period: " + std::to_string(period) + " against " + std::to_string(expected));
    float r = length(world.position(bob));
    check(near(r, arm, 2e-3f), "the hinge holds the bob at its length");
    check(std::fabs(world.position(bob).z) < 1e-3f, "the bob stays in the hinge's plane");
}

void chain() {
    World world;
    BodyId previous = anchor(world, {0, 10, 0});
    std::vector<BodyId> links;
    for (int i = 0; i < 6; ++i) {
        BodyId link = body(world, Shape::sphere(0.1f), {0.5f * float(i + 1), 10, 0}, 0.05f);
        BallJointSettings ball;
        ball.a = previous;
        ball.b = link;
        ball.anchor = {0.5f * float(i), 10, 0};
        world.createJoint(ball);
        links.push_back(link);
        previous = link;
    }
    run(world, 4);
    float worst = 0;
    Vec3 last{0, 10, 0};
    for (std::size_t i = 0; i < links.size(); ++i) {
        Vec3 p = world.position(links[i]);
        worst = std::max(worst, std::fabs(length(p - last) - 0.5f));
        last = p;
    }
    check(worst < 0.01f, "a swinging chain of ball joints keeps its links within a centimetre: " + std::to_string(worst));
    check(world.position(links.back()).y < 9, "and it has fallen to hang");
}

void hinges() {
    World world;
    world.settings().gravity = {};
    BodyId frame = anchor(world);
    BodyId door = body(world, Shape::box({0.5f, 1, 0.05f}), {0.5f, 0, 0});
    HingeJointSettings hinge;
    hinge.a = frame;
    hinge.b = door;
    hinge.axis = {0, 1, 0};
    hinge.limit = true;
    hinge.lower = -0.5f;
    hinge.upper = 0.5f;
    JointId joint = world.createJoint(hinge);
    float highest = 0;
    for (int i = 0; i < 120; ++i) {
        world.applyTorque(door, {0, 40, 0});
        world.step();
        highest = std::max(highest, world.hingeAngle(joint));
    }
    check(highest < 0.52f && highest > 0.48f, "a hinge limit stops the door at its upper angle: " + std::to_string(highest));
    for (int i = 0; i < 120; ++i) {
        world.applyTorque(door, {0, -40, 0});
        world.step();
    }
    check(near(world.hingeAngle(joint), -0.5f, 0.02f), "and at its lower angle when pushed the other way");

    World motorWorld;
    motorWorld.settings().gravity = {};
    BodyId axle = anchor(motorWorld);
    BodyId wheel = body(motorWorld, Shape::capsule(0.1f, 0.5f), {});
    HingeJointSettings motor;
    motor.a = axle;
    motor.b = wheel;
    motor.axis = {0, 0, 1};
    motor.motor = true;
    motor.motorSpeed = 2;
    motor.maxMotorTorque = 1000;
    JointId driven = motorWorld.createJoint(motor);
    run(motorWorld, 1);
    check(near(motorWorld.angularVelocity(wheel).z, 2, 0.02f), "a hinge motor spins the wheel at its set speed");
    motorWorld.setMotor(driven, true, -1, 1000);
    run(motorWorld, 1);
    check(near(motorWorld.angularVelocity(wheel).z, -1, 0.02f), "the motor speed can be changed");
    motorWorld.setMotor(driven, true, 50, 0.01f);
    run(motorWorld, 0.5f);
    check(motorWorld.angularVelocity(wheel).z < 0, "a weak motor cannot reach its speed at once");
}

void sliders() {
    World world;
    BodyId rail = anchor(world);
    BodyId carriage = body(world, Shape::box({0.3f, 0.3f, 0.3f}), {});
    SliderJointSettings slider;
    slider.a = rail;
    slider.b = carriage;
    slider.axis = {1, 0, 0};
    slider.limit = true;
    slider.lower = -1;
    slider.upper = 2;
    JointId joint = world.createJoint(slider);
    float farthest = 0;
    for (int i = 0; i < 180; ++i) {
        world.applyForce(carriage, {world.mass(carriage) * 3, 0, 0});
        world.step();
        farthest = std::max(farthest, world.sliderPosition(joint));
    }
    Vec3 p = world.position(carriage);
    check(std::fabs(p.y) < 0.01f && std::fabs(p.z) < 0.01f, "a slider holds its body on the axis against gravity");
    check(farthest < 2.03f && near(world.sliderPosition(joint), 2, 0.03f), "a slider limit stops the body: " + std::to_string(farthest));
    check(std::fabs(world.rotation(carriage).w) > 0.9999f, "a slider keeps the body from turning");
    world.setLimit(joint, false, 0, 0);
    world.setMotor(joint, true, -1.5f, 1e5f);
    run(world, 1);
    check(near(world.linearVelocity(carriage).x, -1.5f, 0.02f), "a slider motor drives the body at its set speed");
}

void fixedAndDistance() {
    World world;
    BodySettings ground;
    ground.shape = Shape::box({20, 0.5f, 20});
    ground.type = BodyType::Static;
    ground.position = {0, -0.5f, 0};
    world.createBody(ground);
    BodyId left = body(world, Shape::box({0.5f, 0.5f, 0.5f}), {0, 3, 0}, 0.05f);
    BodyId right = body(world, Shape::box({0.5f, 0.25f, 0.25f}), {1.05f, 3.2f, 0}, 0.05f);
    world.setAngularVelocity(left, {1, 2, 3});
    FixedJointSettings weld;
    weld.a = left;
    weld.b = right;
    weld.anchor = {0.5f, 3, 0};
    world.createJoint(weld);
    Pose relativeBefore = relativePose(world.pose(left), world.pose(right));
    float worst = 0, worstTurn = 0;
    for (int i = 0; i < 240; ++i) {
        world.step();
        Pose relativeNow = relativePose(world.pose(left), world.pose(right));
        worst = std::max(worst, length(relativeNow.position - relativeBefore.position));
        worstTurn = std::max(worstTurn, 1 - std::fabs(quatDot(relativeNow.rotation, relativeBefore.rotation)));
    }
    check(worst < 0.02f && worstTurn < 1e-4f, "a fixed joint keeps two bodies welded through a fall and landing: " + std::to_string(worst));

    World swing;
    BodyId top = anchor(swing, {0, 5, 0});
    BodyId bob = body(swing, Shape::sphere(0.2f), {2, 5, 0});
    DistanceJointSettings rod;
    rod.a = top;
    rod.b = bob;
    rod.anchorA = {0, 5, 0};
    rod.anchorB = {2, 5, 0};
    JointId rigid = swing.createJoint(rod);
    float error = 0;
    for (int i = 0; i < 180; ++i) {
        swing.step();
        error = std::max(error, std::fabs(swing.jointDistance(rigid) - 2));
    }
    check(error < 0.02f, "a rigid distance joint keeps its length: " + std::to_string(error));

    World ropeWorld;
    BodyId hook = anchor(ropeWorld, {0, 5, 0});
    BodyId weight = body(ropeWorld, Shape::sphere(0.2f), {0, 4, 0});
    DistanceJointSettings rope;
    rope.a = hook;
    rope.b = weight;
    rope.anchorA = {0, 5, 0};
    rope.anchorB = {0, 4, 0};
    rope.minDistance = 0;
    rope.maxDistance = 2;
    JointId slack = ropeWorld.createJoint(rope);
    float longest = 0;
    for (int i = 0; i < 120; ++i) {
        ropeWorld.step();
        longest = std::max(longest, ropeWorld.jointDistance(slack));
    }
    check(longest < 2.03f && near(ropeWorld.jointDistance(slack), 2, 0.02f), "a rope lets the weight fall until it is taut");

    World springWorld;
    springWorld.settings().gravity = {};
    BodyId wall = anchor(springWorld);
    BodyId mass = body(springWorld, Shape::sphere(0.2f), {1.5f, 0, 0});
    DistanceJointSettings spring;
    spring.a = wall;
    spring.b = mass;
    spring.anchorA = {};
    spring.anchorB = {1.5f, 0, 0};
    spring.restLength = 1;
    spring.frequency = 1;
    springWorld.createJoint(spring);
    std::vector<float> crossings;
    float previous = 0.5f, t = 0;
    for (int i = 0; i < 300; ++i) {
        springWorld.step();
        t += springWorld.settings().timeStep;
        float x = springWorld.position(mass).x - 1;
        if ((previous > 0) != (x > 0)) crossings.push_back(t);
        previous = x;
    }
    float period = crossings.size() >= 3 ? 2 * (crossings.back() - crossings.front()) / float(crossings.size() - 1) : 0;
    check(std::fabs(period - 1) < 0.05f, "an undamped distance spring oscillates at its frequency: " + std::to_string(period));
}

void lifetimes() {
    World world;
    BodyId pivot = anchor(world);
    BodyId bob = body(world, Shape::sphere(0.1f), {0, -1, 0});
    BallJointSettings ball;
    ball.a = pivot;
    ball.b = bob;
    ball.anchor = {};
    JointId joint = world.createJoint(ball);
    run(world, 0.5f);
    check(near(world.position(bob).y, -1, 0.01f), "a joint holds its body");
    world.destroyJoint(joint);
    check(!world.valid(joint), "a destroyed joint is gone");
    run(world, 0.5f);
    check(world.position(bob).y < -1.5f, "without the joint the body falls");

    World overlap;
    overlap.settings().gravity = {};
    BodyId a = body(overlap, Shape::box({0.5f, 0.5f, 0.5f}), {0, 0, 0});
    BodyId b = body(overlap, Shape::box({0.5f, 0.5f, 0.5f}), {0.6f, 0, 0});
    FixedJointSettings weld;
    weld.a = a;
    weld.b = b;
    weld.anchor = {0.3f, 0, 0};
    overlap.createJoint(weld);
    run(overlap, 1);
    check(near(overlap.position(b).x - overlap.position(a).x, 0.6f, 1e-3f), "jointed bodies do not collide with each other");
    BodyId c = body(overlap, Shape::box({0.5f, 0.5f, 0.5f}), {0, 0.9f, 0});
    run(overlap, 1);
    check(overlap.position(c).y - overlap.position(a).y > 0.99f, "but they still collide with others");
}

}

int main() {
    pendulum();
    chain();
    hinges();
    sliders();
    fixedAndDistance();
    lifetimes();
    return numen::testing::finish("physics joints");
}
