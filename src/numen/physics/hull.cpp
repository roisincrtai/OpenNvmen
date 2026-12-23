#include "physics/shapes.hpp"

#include <map>
#include <numeric>
#include <stdexcept>
#include <unordered_map>

namespace numen::physics {

namespace {

struct BuildFace {
    int v[3];
    Vec3 normal;
    float offset = 0;
    bool alive = true;
    bool visited = false;
    std::vector<int> outside;
};

std::uint64_t edgeKey(int a, int b) { return (std::uint64_t(std::uint32_t(a)) << 32) | std::uint32_t(b); }

class QuickHull {
public:
    QuickHull(std::span<const Vec3> points, float tolerance) : points_(points) {
        Bounds3 b;
        for (Vec3 p : points) b.include(p);
        float size = largest(b.extent());
        epsilon_ = std::max(tolerance * size, 1e-7f);
    }

    std::vector<BuildFace> run() {
        initial();
        for (;;) {
            int chosen = -1;
            for (int i = 0; i < int(faces_.size()); ++i)
                if (faces_[std::size_t(i)].alive && !faces_[std::size_t(i)].outside.empty()) {
                    chosen = i;
                    break;
                }
            if (chosen < 0) break;
            expand(chosen);
        }
        std::vector<BuildFace> result;
        for (BuildFace &f : faces_)
            if (f.alive) result.push_back(std::move(f));
        return result;
    }

    float epsilon() const { return epsilon_; }

private:
    float distance(const BuildFace &f, int point) const { return dot(f.normal, points_[std::size_t(point)]) - f.offset; }

    int addFace(int a, int b, int c) {
        BuildFace f;
        f.v[0] = a;
        f.v[1] = b;
        f.v[2] = c;
        Vec3 pa = points_[std::size_t(a)], pb = points_[std::size_t(b)], pc = points_[std::size_t(c)];
        f.normal = direction(cross(pb - pa, pc - pa), Vec3{0, 1, 0});
        f.offset = dot(f.normal, pa);
        int index = int(faces_.size());
        faces_.push_back(std::move(f));
        edges_[edgeKey(a, b)] = index;
        edges_[edgeKey(b, c)] = index;
        edges_[edgeKey(c, a)] = index;
        return index;
    }

    void initial() {
        int n = int(points_.size());
        if (n < 4) throw std::invalid_argument("a convex hull needs at least four points");
        int extremes[6] = {0, 0, 0, 0, 0, 0};
        for (int i = 0; i < n; ++i) {
            for (int axis = 0; axis < 3; ++axis) {
                if (component(points_[std::size_t(i)], axis) < component(points_[std::size_t(extremes[axis * 2])], axis)) extremes[axis * 2] = i;
                if (component(points_[std::size_t(i)], axis) > component(points_[std::size_t(extremes[axis * 2 + 1])], axis)) extremes[axis * 2 + 1] = i;
            }
        }
        int i0 = 0, i1 = 0;
        float best = -1;
        for (int a = 0; a < 6; ++a)
            for (int b = a + 1; b < 6; ++b) {
                float d = squared(points_[std::size_t(extremes[a])] - points_[std::size_t(extremes[b])]);
                if (d > best) {
                    best = d;
                    i0 = extremes[a];
                    i1 = extremes[b];
                }
            }
        if (best <= epsilon_ * epsilon_) throw std::invalid_argument("the hull points are all in one place");
        Vec3 p0 = points_[std::size_t(i0)], p1 = points_[std::size_t(i1)];
        Vec3 line = normalize(p1 - p0);
        int i2 = -1;
        best = epsilon_ * epsilon_;
        for (int i = 0; i < n; ++i) {
            Vec3 d = points_[std::size_t(i)] - p0;
            float off = squared(d - line * dot(d, line));
            if (off > best) {
                best = off;
                i2 = i;
            }
        }
        if (i2 < 0) throw std::invalid_argument("the hull points are all on one line");
        Vec3 p2 = points_[std::size_t(i2)];
        Vec3 planeNormal = normalize(cross(p1 - p0, p2 - p0));
        int i3 = -1;
        best = epsilon_;
        for (int i = 0; i < n; ++i) {
            float d = std::fabs(dot(points_[std::size_t(i)] - p0, planeNormal));
            if (d > best) {
                best = d;
                i3 = i;
            }
        }
        if (i3 < 0) throw std::invalid_argument("the hull points are all on one plane");
        if (dot(points_[std::size_t(i3)] - p0, planeNormal) > 0) std::swap(i1, i2);
        addFace(i0, i1, i2);
        addFace(i0, i3, i1);
        addFace(i1, i3, i2);
        addFace(i2, i3, i0);
        for (int i = 0; i < n; ++i) {
            if (i == i0 || i == i1 || i == i2 || i == i3) continue;
            assign(i, 0, int(faces_.size()));
        }
    }

    void assign(int point, int firstFace, int endFace) {
        int bestFace = -1;
        float best = epsilon_;
        for (int f = firstFace; f < endFace; ++f) {
            if (!faces_[std::size_t(f)].alive) continue;
            float d = distance(faces_[std::size_t(f)], point);
            if (d > best) {
                best = d;
                bestFace = f;
            }
        }
        if (bestFace >= 0) faces_[std::size_t(bestFace)].outside.push_back(point);
    }

    void expand(int start) {
        BuildFace &seed = faces_[std::size_t(start)];
        int eye = seed.outside[0];
        float far = distance(seed, eye);
        for (int p : seed.outside) {
            float d = distance(seed, p);
            if (d > far) {
                far = d;
                eye = p;
            }
        }
        std::vector<int> visible{start};
        faces_[std::size_t(start)].visited = true;
        for (std::size_t i = 0; i < visible.size(); ++i) {
            const BuildFace &f = faces_[std::size_t(visible[i])];
            for (int e = 0; e < 3; ++e) {
                auto it = edges_.find(edgeKey(f.v[(e + 1) % 3], f.v[e]));
                if (it == edges_.end()) continue;
                BuildFace &neighbour = faces_[std::size_t(it->second)];
                if (neighbour.visited || !neighbour.alive) continue;
                if (distance(neighbour, eye) > epsilon_) {
                    neighbour.visited = true;
                    visible.push_back(it->second);
                }
            }
        }
        std::vector<std::pair<int, int>> horizon;
        for (int index : visible) {
            const BuildFace &f = faces_[std::size_t(index)];
            for (int e = 0; e < 3; ++e) {
                int a = f.v[e], b = f.v[(e + 1) % 3];
                auto it = edges_.find(edgeKey(b, a));
                if (it == edges_.end() || !faces_[std::size_t(it->second)].visited) horizon.push_back({a, b});
            }
        }
        std::vector<int> orphans;
        for (int index : visible) {
            BuildFace &f = faces_[std::size_t(index)];
            f.alive = false;
            for (int p : f.outside)
                if (p != eye) orphans.push_back(p);
            f.outside.clear();
            for (int e = 0; e < 3; ++e) {
                auto it = edges_.find(edgeKey(f.v[e], f.v[(e + 1) % 3]));
                if (it != edges_.end() && it->second == index) edges_.erase(it);
            }
        }
        int first = int(faces_.size());
        for (auto [a, b] : horizon) addFace(a, b, eye);
        int end = int(faces_.size());
        for (int p : orphans) assign(p, first, end);
    }

    std::span<const Vec3> points_;
    float epsilon_ = 0;
    std::vector<BuildFace> faces_;
    std::unordered_map<std::uint64_t, int> edges_;
};

int findRoot(std::vector<int> &parent, int i) {
    while (parent[std::size_t(i)] != i) {
        parent[std::size_t(i)] = parent[std::size_t(parent[std::size_t(i)])];
        i = parent[std::size_t(i)];
    }
    return i;
}

}

std::shared_ptr<const ConvexHull> ConvexHull::build(std::span<const Vec3> points, float tolerance) {
    QuickHull builder(points, tolerance);
    std::vector<BuildFace> triangles = builder.run();
    float epsilon = builder.epsilon();
    int count = int(triangles.size());

    std::unordered_map<std::uint64_t, int> owner;
    for (int i = 0; i < count; ++i)
        for (int e = 0; e < 3; ++e) owner[edgeKey(triangles[std::size_t(i)].v[e], triangles[std::size_t(i)].v[(e + 1) % 3])] = i;

    std::vector<int> parent(static_cast<std::size_t>(count));
    std::iota(parent.begin(), parent.end(), 0);
    for (int i = 0; i < count; ++i) {
        const BuildFace &f = triangles[std::size_t(i)];
        for (int e = 0; e < 3; ++e) {
            auto it = owner.find(edgeKey(f.v[(e + 1) % 3], f.v[e]));
            if (it == owner.end()) continue;
            const BuildFace &g = triangles[std::size_t(it->second)];
            if (dot(f.normal, g.normal) > 1.0f - 1e-4f) {
                bool flat = true;
                for (int k = 0; k < 3; ++k)
                    if (std::fabs(dot(f.normal, points[std::size_t(g.v[k])]) - f.offset) > epsilon) flat = false;
                if (flat) {
                    int ra = findRoot(parent, i), rb = findRoot(parent, it->second);
                    if (ra != rb) parent[std::size_t(std::max(ra, rb))] = std::min(ra, rb);
                }
            }
        }
    }

    std::map<int, std::vector<int>> groups;
    for (int i = 0; i < count; ++i) groups[findRoot(parent, i)].push_back(i);

    auto hull = std::make_shared<ConvexHull>();
    std::unordered_map<int, int> remap;
    auto vertexIndex = [&](int original) {
        auto it = remap.find(original);
        if (it != remap.end()) return it->second;
        int index = int(hull->vertices_.size());
        hull->vertices_.push_back(points[std::size_t(original)]);
        remap[original] = index;
        return index;
    };

    auto emit = [&](Vec3 normal, const std::vector<int> &loop) {
        HullFace face;
        face.normal = normal;
        face.first = int(hull->faceVertices_.size());
        face.count = int(loop.size());
        float offset = -INFINITY;
        for (int v : loop) {
            int index = vertexIndex(v);
            hull->faceVertices_.push_back(index);
            offset = std::max(offset, dot(normal, points[std::size_t(v)]));
        }
        face.offset = offset;
        hull->faces_.push_back(face);
    };

    for (auto &[root, members] : groups) {
        (void)root;
        if (members.size() == 1) {
            const BuildFace &f = triangles[std::size_t(members[0])];
            emit(f.normal, {f.v[0], f.v[1], f.v[2]});
            continue;
        }
        Vec3 sum;
        std::unordered_map<std::uint64_t, bool> inGroup;
        for (int m : members) {
            const BuildFace &f = triangles[std::size_t(m)];
            Vec3 pa = points[std::size_t(f.v[0])], pb = points[std::size_t(f.v[1])], pc = points[std::size_t(f.v[2])];
            sum += cross(pb - pa, pc - pa);
            for (int e = 0; e < 3; ++e) inGroup[edgeKey(f.v[e], f.v[(e + 1) % 3])] = true;
        }
        Vec3 normal = direction(sum, triangles[std::size_t(members[0])].normal);
        std::map<int, int> next;
        bool simple = true;
        for (int m : members) {
            const BuildFace &f = triangles[std::size_t(m)];
            for (int e = 0; e < 3; ++e) {
                int a = f.v[e], b = f.v[(e + 1) % 3];
                if (inGroup.count(edgeKey(b, a))) continue;
                if (next.count(a)) simple = false;
                next[a] = b;
            }
        }
        std::vector<int> loop;
        if (simple && !next.empty()) {
            int startVertex = next.begin()->first;
            int v = startVertex;
            do {
                loop.push_back(v);
                auto it = next.find(v);
                if (it == next.end()) {
                    simple = false;
                    break;
                }
                v = it->second;
            } while (v != startVertex && loop.size() <= next.size());
            if (loop.size() != next.size()) simple = false;
        }
        if (!simple) {
            for (int m : members) {
                const BuildFace &f = triangles[std::size_t(m)];
                emit(f.normal, {f.v[0], f.v[1], f.v[2]});
            }
            continue;
        }
        emit(normal, loop);
    }

    for (Vec3 v : hull->vertices_) hull->bounds_.include(v);

    Vec3 reference;
    for (Vec3 v : hull->vertices_) reference += v;
    reference = reference / float(hull->vertices_.size());
    float volume = 0;
    Vec3 weighted;
    Mat3 covariance = Mat3::zero();
    const Mat3 canonical{Vec3{2, 1, 1} * (1.0f / 120.0f), Vec3{1, 2, 1} * (1.0f / 120.0f), Vec3{1, 1, 2} * (1.0f / 120.0f)};
    for (const HullFace &face : hull->faces_) {
        Vec3 a = hull->vertices_[std::size_t(hull->faceVertices_[std::size_t(face.first)])] - reference;
        for (int k = 1; k + 1 < face.count; ++k) {
            Vec3 b = hull->vertices_[std::size_t(hull->faceVertices_[std::size_t(face.first + k)])] - reference;
            Vec3 c = hull->vertices_[std::size_t(hull->faceVertices_[std::size_t(face.first + k + 1)])] - reference;
            Mat3 A{a, b, c};
            float det = A.determinant();
            volume += det / 6.0f;
            weighted += (a + b + c) * (det / 24.0f);
            covariance = covariance + A * canonical * A.transposed() * det;
        }
    }
    if (!(volume > 0)) throw std::invalid_argument("the hull has no volume");
    Vec3 centre = weighted / volume;
    covariance = covariance - Mat3::outer(centre, centre) * volume;
    hull->volume_ = volume;
    hull->centroid_ = centre + reference;
    hull->unitInertia_ = Mat3::diagonal(Vec3{1, 1, 1} * covariance.trace()) - covariance;
    return hull;
}

Vec3 ConvexHull::support(Vec3 d) const {
    std::size_t best = 0;
    float bestDot = dot(vertices_[0], d);
    for (std::size_t i = 1; i < vertices_.size(); ++i) {
        float v = dot(vertices_[i], d);
        if (v > bestDot) {
            bestDot = v;
            best = i;
        }
    }
    return vertices_[best];
}

int ConvexHull::supportingFace(Vec3 d) const {
    int best = 0;
    float bestDot = -INFINITY;
    for (int i = 0; i < int(faces_.size()); ++i) {
        float v = dot(faces_[std::size_t(i)].normal, d);
        if (v > bestDot) {
            bestDot = v;
            best = i;
        }
    }
    return best;
}

}
