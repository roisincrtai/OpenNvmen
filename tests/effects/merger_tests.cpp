#include "../check.hpp"
#include "merger.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace numen;
using namespace numen::effects;
using numen::testing::check;

namespace {

MergerSetup small(int stars) {
    MergerSetup s = meeting();
    s.stars = stars;
    return s;
}

void potentials() {
    MergerSetup s = meeting();
    const GalaxyModel &g = s.first;
    float inner = circularSpeed(g, g.starScale, s.gravity);
    float outer = circularSpeed(g, 3 * g.starScale, s.gravity);
    check(inner > 0.5f && outer > 0.5f, "a disc star needs a real orbital speed: " + std::to_string(inner) + ", " + std::to_string(outer));
    check(std::fabs(outer / inner - 1) < 0.25f, "halo, disc and bulge together give a flat rotation curve: " + std::to_string(outer / inner));
    Vec3 n = normalize(g.spin);
    Vec3 up = galaxyField(g, n * 2.0f, s.gravity), down = galaxyField(g, n * -2.0f, s.gravity);
    check(dot(up, n) < 0 && dot(down, n) > 0 && std::fabs(length(up) - length(down)) < 1e-4f, "the disc pulls stars back towards its plane from both sides");
    check(galaxyPotential(g, 1, s.gravity) < galaxyPotential(g, 10, s.gravity), "the potential deepens towards the centre");
    float centre = bulgeDispersion(g, g.bulgeRadius, s.gravity), edge = bulgeDispersion(g, g.bulgeRadius * 8, s.gravity);
    check(centre > 0 && edge > 0, "the bulge has a velocity dispersion everywhere: " + std::to_string(centre) + ", " + std::to_string(edge));
    check(centre < 3 * inner, "the bulge dispersion is of the order of the orbital speed: " + std::to_string(centre));
}

void layout() {
    MergerSetup s = small(100000);
    Populations a = populations(s, 0), b = populations(s, 1);
    check(a.first == 0 && a.dust == b.first && b.dust == s.stars, "the two galaxies share the star ids without a gap");
    check(a.first < a.bulge && a.bulge < a.disk && a.disk < a.gas && a.gas == a.dust, "each galaxy has a bulge, an old disc and young stars with gas; dust is drawn, not followed");
    check(std::abs((a.dust - a.first) - 60000) <= 1, "the larger galaxy holds its share of the stars: " + std::to_string(a.dust - a.first));
    check(galaxyOf(s, a.dust - 1) == 0 && galaxyOf(s, b.first) == 1, "an id names its galaxy");
    check(populationOf(s, a.first) == 0 && populationOf(s, a.bulge) == 1 && populationOf(s, a.disk) == 2 && populationOf(s, a.gas - 1) == 2,
          "an id names its population");
}

void seeds() {
    MergerSetup s = small(60000);
    CoreState first{s.first.position, s.first.velocity}, second{s.second.position, s.second.velocity};
    Populations p = populations(s, 0);
    Vec3 n = normalize(s.first.spin);
    int flat = 0, turning = 0, disc = 0, bulgeIn = 0, bulge = 0;
    for (int id = p.first; id < p.dust; id += 7) {
        MergerStar star = seedStar(s, id, first, second);
        Vec3 d = star.position - first.position, v = star.velocity - first.velocity;
        if (star.population == 0) {
            ++bulge;
            if (length(d) <= s.first.bulgeRadius * 8.01f) ++bulgeIn;
            continue;
        }
        ++disc;
        if (std::fabs(dot(d, n)) < 4 * s.first.thickness) ++flat;
        if (dot(cross(d, v), n) > 0) ++turning;
    }
    check(bulge > 0 && bulgeIn == bulge, "every bulge star starts inside the bulge");
    check(flat > disc * 0.97, "disc stars start close to the disc plane: " + std::to_string(flat) + " of " + std::to_string(disc));
    check(turning > disc * 0.97, "disc stars all turn the same way round the spin axis: " + std::to_string(turning) + " of " + std::to_string(disc));
    MergerStar again = seedStar(s, p.disk + 5, first, second);
    MergerStar same = seedStar(s, p.disk + 5, first, second);
    check(again.position == same.position && again.velocity == same.velocity, "a star's start depends only on its id");
}

void orbit() {
    MergerSetup s = small(4000);
    Merger m(s, 3000);
    float start = m.separation();
    check(m.time() == 0 && m.steps() == 0 && m.epoch() == 1, "a merger starts at time zero in its first epoch");
    check(m.loose(1.2f) == 0, "at the start every star lies in its own galaxy");
    float calm = m.arms(0);
    float closest = start, when = 0, farthest = 0;
    for (int k = 1; k <= 120; ++k) {
        m.advanceTo(static_cast<float>(k) * 0.5f);
        float d = m.separation();
        if (d < closest) closest = d, when = m.time();
    }
    check(closest > 6 && closest < 22 && when > 15 && when < 45,
          "the galaxies pass close on a near-parabolic orbit: " + std::to_string(closest) + " at " + std::to_string(when));
    float tails = static_cast<float>(m.loose(1.6f)) / static_cast<float>(m.stars());
    float arms = m.arms(0);
    check(calm < 0.08f && arms > 0.15f && arms > 3 * calm,
          "the passage raises two tidal arms in the self-gravitating disc: " + std::to_string(calm) + " then " + std::to_string(arms));
    for (int k = 121; k <= 344; ++k) {
        m.advanceTo(static_cast<float>(k) * 0.5f);
        if (m.time() > when && m.time() < when + 50) farthest = std::max(farthest, m.separation());
    }
    check(farthest > 25, "after the first passage they swing out again: " + std::to_string(farthest));
    check(tails > 0.03f, "the first passage throws tidal tails out of the discs: " + std::to_string(tails));
    check(m.separation() < start * 0.1f, "dynamical friction merges the cores by the end: " + std::to_string(m.separation()));
    check(m.bound(0, 3) > 0.5f, "most stars stay in the merged remnant: " + std::to_string(m.bound(0, 3)));
}

void chunks() {
    MergerSetup s = small(4000);
    Merger a(s, 300), b(s, 300);
    for (int k = 1; k <= 240; ++k) a.advanceTo(static_cast<float>(k) / 120);
    b.advanceTo(2);
    float worst = length(a.core(0) - b.core(0));
    for (std::size_t i = 0; i < a.sampled(); ++i) worst = std::max(worst, length(a.sample(i).position - b.sample(i).position));
    check(a.steps() == b.steps() && worst == 0, "small and large time steps reach the same state: " + std::to_string(worst));
    a.advanceTo(1);
    check(a.steps() == b.steps(), "time never runs backwards");
}

void blocks() {
    MergerSetup s = small(4000);
    Merger m(s, 100);
    std::vector<float> rows(static_cast<std::size_t>(kMergerRows) * 4);
    int seed = m.nextBlock(rows.data());
    check(seed == 0 && rows[0] == s.gravity && rows[3] == 1, "the first block seeds the stars without a step, in epoch 1");
    m.advanceTo(10);
    int total = 0, largest = 0, count = 0;
    while (m.pending() > 0) {
        int n = m.nextBlock(rows.data());
        total += n;
        largest = std::max(largest, n);
        ++count;
    }
    check(total == m.steps() && largest <= kMergerBlockSteps && count >= 2, "steps are handed to the GPU in blocks: " + std::to_string(total));
    float x = rows[static_cast<std::size_t>(kMergerSampleRow + 3 * (total - (count - 1) * kMergerBlockSteps)) * 4];
    check(std::fabs(x - m.core(0).x) < 1e-4f, "the last instant of the last block is the current core position");
    check(rows[4 * 4] == m.core(1).x && rows[2 * 4] == m.core(0).x, "a block carries the cores at its end");
    std::vector<float> draw(static_cast<std::size_t>(kMergerDrawRows) * 4);
    m.drawRows(draw.data());
    check(draw[6 * 4] == m.time() && draw[(kMergerHeaderRows + 7) * 4] == 0, "draw rows carry the time and the first galaxy's id range");
    m.reset();
    check(m.epoch() == 2 && m.time() == 0 && m.pending() == 0, "a reset starts a new epoch at time zero");
}

void grab() {
    MergerSetup s = small(4000);
    Merger m(s, 2000);
    m.advanceTo(2);
    Vec3 from = m.core(0);
    Vec3 to = from + Vec3{0, 0, 20};
    m.grab(0, to);
    check(m.grabbed() == 0, "a galaxy can be held");
    for (int k = 1; k <= 120; ++k) m.advanceTo(2 + static_cast<float>(k) / 40);
    check(length(m.core(0) - to) < 2, "a held galaxy is pulled to the pointer: " + std::to_string(length(m.core(0) - to)));
    check(m.bound(0, 1.2f) > 0.75f, "its stars follow it through the dynamics: " + std::to_string(m.bound(0, 1.2f)));
    m.release();
    check(m.grabbed() == -1 && length(m.coreVelocity(0)) <= 6.0001f, "a released galaxy keeps a bounded speed");
}

void dust() {
    MergerSetup s = small(20000);
    Merger m(s, 4000);
    DiscState d = m.disc(0);
    Vec3 n = normalize(s.first.spin);
    check(d.coherence > 0.95f && dot(d.normal, n) > 0.99f, "at the start the disc turns in its own plane: " + std::to_string(d.coherence));
    Vec3 c = m.core(0);
    Vec3 u = normalize(cross(std::fabs(n.y) < 0.95f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, n));
    Vec3 eye = c + n * 60.0f;
    Vec3 front = c + u * (2 * s.first.starScale) + n * 1.0f, back = c + u * (2 * s.first.starScale) - n * 1.0f;
    float near = m.opticalDepth(front, eye), far = m.opticalDepth(back, eye);
    check(near < 0.01f && far > 0.15f, "dust dims only the stars behind it: " + std::to_string(near) + " in front, " + std::to_string(far) + " behind");
    Vec3 side = c + cross(n, u) * 60.0f + n * 4.0f;
    float slanted = m.opticalDepth(back, side);
    check(slanted > far, "a disc seen nearly edge on hides more: " + std::to_string(slanted) + " against " + std::to_string(far));
    for (int k = 1; k <= 344; ++k) m.advanceTo(static_cast<float>(k) * 0.5f);
    check(m.disc(0).coherence < d.coherence, "the merger stirs the disc out of its plane: " + std::to_string(m.disc(0).coherence));
}

void stress() {
    MergerSetup s = small(4000);
    Merger m(s, 0);
    float early = m.stress(), most = 0;
    for (int k = 1; k <= 90; ++k) {
        m.advanceTo(static_cast<float>(k) * 0.5f);
        most = std::max(most, m.stress());
    }
    check(early < 0.1f && most > early * 4 && most > 0.2f, "tidal stress swells as the galaxies pass: " + std::to_string(early) + " then " + std::to_string(most));
}

}

int main() {
    potentials();
    layout();
    seeds();
    orbit();
    chunks();
    blocks();
    grab();
    dust();
    stress();
    return numen::testing::finish("effects merger");
}
