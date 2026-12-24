#include "asset/mesh_processing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <deque>
#include <limits>
#include <queue>
#include <string>
#include <unordered_map>

namespace numen::asset {

Bounds3 computeBounds(const std::vector<Vec3> &positions) {
    Bounds3 b;
    for (Vec3 p : positions) b.include(p);
    return b;
}

scene::Sphere computeBoundingSphere(const std::vector<Vec3> &positions) {
    scene::Sphere best;
    if (positions.empty()) return best;
    auto farthest = [&](Vec3 from) {
        std::size_t index = 0;
        float d = -1;
        for (std::size_t i = 0; i < positions.size(); ++i) {
            float l = length(positions[i] - from);
            if (l > d) {
                d = l;
                index = i;
            }
        }
        return positions[index];
    };
    Vec3 a = farthest(positions[0]);
    Vec3 b = farthest(a);
    scene::Sphere ritter{(a + b) * 0.5f, length(b - a) * 0.5f};
    for (int pass = 0; pass < 2; ++pass) {
        for (Vec3 p : positions) {
            float d = length(p - ritter.centre);
            if (d > ritter.radius) {
                float grown = (ritter.radius + d) * 0.5f;
                ritter.centre = ritter.centre + (p - ritter.centre) * ((grown - ritter.radius) / d);
                ritter.radius = grown;
            }
        }
    }
    Bounds3 box = computeBounds(positions);
    scene::Sphere boxed{box.centre(), 0};
    for (Vec3 p : positions) boxed.radius = std::max(boxed.radius, length(p - boxed.centre));
    best = boxed.radius < ritter.radius ? boxed : ritter;
    best.radius *= 1 + 1e-6f;
    return best;
}

void computeBounds(Primitive &primitive) {
    primitive.bounds = computeBounds(primitive.positions);
    primitive.sphere = computeBoundingSphere(primitive.positions);
}

namespace {

template <class T> void expand(std::vector<T> &values, const std::vector<std::uint32_t> &indices) {
    if (values.empty()) return;
    std::vector<T> out;
    out.reserve(indices.size());
    for (std::uint32_t i : indices) out.push_back(i < values.size() ? values[i] : T{});
    values = std::move(out);
}

template <class T> void reorder(std::vector<T> &values, const std::vector<std::uint32_t> &order) {
    if (values.empty()) return;
    std::vector<T> out;
    out.reserve(order.size());
    for (std::uint32_t i : order) out.push_back(values[i]);
    values = std::move(out);
}

template <class F> void eachAttribute(Primitive &p, F &&f) {
    f(p.positions);
    f(p.normals);
    f(p.tangents);
    f(p.uv0);
    f(p.uv1);
    f(p.colours);
    f(p.joints);
    f(p.weights);
    for (MorphTargetData &t : p.targets) {
        f(t.positions);
        f(t.normals);
        f(t.tangents);
    }
}

float cornerAngle(Vec3 p, Vec3 a, Vec3 b) {
    Vec3 u = normalize(a - p), v = normalize(b - p);
    return std::acos(std::clamp(dot(u, v), -1.0f, 1.0f));
}

}

void unweld(Primitive &primitive) {
    std::vector<std::uint32_t> indices = primitive.indices;
    eachAttribute(primitive, [&](auto &values) { expand(values, indices); });
    for (std::size_t i = 0; i < primitive.indices.size(); ++i) primitive.indices[i] = static_cast<std::uint32_t>(i);
}

void computeFlatNormals(Primitive &primitive) {
    unweld(primitive);
    primitive.normals.assign(primitive.positions.size(), Vec3{0, 0, 1});
    for (std::size_t t = 0; t + 2 < primitive.indices.size(); t += 3) {
        Vec3 a = primitive.positions[t], b = primitive.positions[t + 1], c = primitive.positions[t + 2];
        Vec3 n = cross(b - a, c - a);
        n = length(n) > 0 ? normalize(n) : Vec3{0, 0, 1};
        primitive.normals[t] = primitive.normals[t + 1] = primitive.normals[t + 2] = n;
    }
    primitive.generatedNormals = true;
}

std::vector<Vec3> computeSmoothNormals(const std::vector<Vec3> &positions, const std::vector<std::uint32_t> &indices) {
    std::vector<Vec3> normals(positions.size());
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        std::uint32_t i0 = indices[t], i1 = indices[t + 1], i2 = indices[t + 2];
        Vec3 a = positions[i0], b = positions[i1], c = positions[i2];
        Vec3 n = cross(b - a, c - a);
        if (length(n) <= 0) continue;
        n = normalize(n);
        normals[i0] += n * cornerAngle(a, b, c);
        normals[i1] += n * cornerAngle(b, c, a);
        normals[i2] += n * cornerAngle(c, a, b);
    }
    for (Vec3 &n : normals) n = length(n) > 0 ? normalize(n) : Vec3{0, 0, 1};
    return normals;
}

std::vector<Vec4> computeTangents(const std::vector<Vec3> &positions, const std::vector<Vec3> &normals,
                                  const std::vector<Vec2> &uvs, const std::vector<std::uint32_t> &indices) {
    std::size_t n = positions.size();
    std::vector<Vec3> tangent(n), bitangent(n);
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        std::uint32_t idx[3] = {indices[t], indices[t + 1], indices[t + 2]};
        Vec3 p0 = positions[idx[0]], p1 = positions[idx[1]], p2 = positions[idx[2]];
        Vec2 w0 = uvs[idx[0]], w1 = uvs[idx[1]], w2 = uvs[idx[2]];
        Vec3 e1 = p1 - p0, e2 = p2 - p0;
        float du1 = w1.x - w0.x, dv1 = -(w1.y - w0.y);
        float du2 = w2.x - w0.x, dv2 = -(w2.y - w0.y);
        float r = du1 * dv2 - du2 * dv1;
        if (std::fabs(r) < 1e-20f) continue;
        Vec3 sdir = (e1 * dv2 - e2 * dv1) / r;
        Vec3 tdir = (e2 * du1 - e1 * du2) / r;
        float angles[3] = {cornerAngle(p0, p1, p2), cornerAngle(p1, p2, p0), cornerAngle(p2, p0, p1)};
        for (int k = 0; k < 3; ++k) {
            tangent[idx[k]] += sdir * angles[k];
            bitangent[idx[k]] += tdir * angles[k];
        }
    }
    std::vector<Vec4> out(n);
    for (std::size_t i = 0; i < n; ++i) {
        Vec3 nn = i < normals.size() ? normals[i] : Vec3{0, 0, 1};
        Vec3 t = tangent[i] - nn * dot(nn, tangent[i]);
        if (length(t) < 1e-12f) {
            Vec3 axis = std::fabs(nn.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            t = cross(axis, nn);
            t = cross(nn, t);
        }
        t = normalize(t);
        float w = dot(cross(nn, t), bitangent[i]) < 0 ? -1.0f : 1.0f;
        out[i] = {t.x, t.y, t.z, w};
    }
    return out;
}

std::vector<std::uint32_t> triangulate(PrimitiveMode mode, const std::vector<std::uint32_t> &indices) {
    std::vector<std::uint32_t> out;
    auto add = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        if (a == b || b == c || a == c) return;
        out.insert(out.end(), {a, b, c});
    };
    if (mode == PrimitiveMode::Triangles) {
        for (std::size_t i = 0; i + 2 < indices.size(); i += 3) add(indices[i], indices[i + 1], indices[i + 2]);
    } else if (mode == PrimitiveMode::TriangleStrip) {
        for (std::size_t i = 0; i + 2 < indices.size(); ++i) {
            if (i % 2 == 0) add(indices[i], indices[i + 1], indices[i + 2]);
            else add(indices[i], indices[i + 2], indices[i + 1]);
        }
    } else if (mode == PrimitiveMode::TriangleFan) {
        for (std::size_t i = 0; i + 2 < indices.size(); ++i) add(indices[i + 1], indices[i + 2], indices[0]);
    }
    return out;
}

std::size_t weldVertices(Primitive &primitive) {
    std::size_t n = primitive.positions.size();
    std::unordered_map<std::string, std::uint32_t> seen;
    std::vector<std::uint32_t> remap(n);
    std::vector<std::uint32_t> keep;
    std::string key;
    for (std::size_t v = 0; v < n; ++v) {
        key.clear();
        eachAttribute(primitive, [&](auto &values) {
            if (values.empty()) return;
            const char *bytes = reinterpret_cast<const char *>(&values[v]);
            key.append(bytes, sizeof(values[v]));
        });
        auto [it, inserted] = seen.emplace(key, static_cast<std::uint32_t>(keep.size()));
        if (inserted) keep.push_back(static_cast<std::uint32_t>(v));
        remap[v] = it->second;
    }
    eachAttribute(primitive, [&](auto &values) { reorder(values, keep); });
    for (std::uint32_t &i : primitive.indices) i = remap[i];
    return keep.size();
}

void optimizeVertexFetch(Primitive &primitive) {
    std::size_t n = primitive.positions.size();
    std::vector<std::uint32_t> remap(n, std::numeric_limits<std::uint32_t>::max());
    std::vector<std::uint32_t> order;
    for (std::uint32_t &i : primitive.indices) {
        if (remap[i] == std::numeric_limits<std::uint32_t>::max()) {
            remap[i] = static_cast<std::uint32_t>(order.size());
            order.push_back(i);
        }
        i = remap[i];
    }
    eachAttribute(primitive, [&](auto &values) { reorder(values, order); });
}

std::vector<std::uint32_t> optimizeVertexCache(const std::vector<std::uint32_t> &indices, std::size_t vertexCount) {
    constexpr int kCache = 32;
    std::size_t triangles = indices.size() / 3;
    std::vector<std::uint32_t> out;
    out.reserve(triangles * 3);
    if (triangles == 0) return out;
    std::vector<std::uint32_t> offsets(vertexCount + 1, 0);
    for (std::size_t i = 0; i < triangles * 3; ++i) ++offsets[indices[i] + 1];
    for (std::size_t v = 0; v < vertexCount; ++v) offsets[v + 1] += offsets[v];
    std::vector<std::uint32_t> adjacency(triangles * 3);
    std::vector<std::uint32_t> fill(offsets.begin(), offsets.end() - 1);
    for (std::size_t i = 0; i < triangles * 3; ++i) adjacency[fill[indices[i]]++] = static_cast<std::uint32_t>(i / 3);
    std::vector<std::uint32_t> remaining(vertexCount);
    for (std::size_t v = 0; v < vertexCount; ++v) remaining[v] = offsets[v + 1] - offsets[v];
    std::vector<int> cachePosition(vertexCount, -1);
    std::vector<float> vertexScore(vertexCount, 0);
    std::vector<float> triangleScore(triangles, 0);
    std::vector<char> emitted(triangles, 0);
    auto score = [&](std::uint32_t v) {
        if (remaining[v] == 0) return -1.0f;
        float s = 0;
        int p = cachePosition[v];
        if (p >= 0) {
            if (p < 3) s = 0.75f;
            else s = std::pow(1.0f - static_cast<float>(p - 3) / (kCache - 3), 1.5f);
        }
        return s + 2.0f / std::sqrt(static_cast<float>(remaining[v]));
    };
    for (std::size_t v = 0; v < vertexCount; ++v) vertexScore[v] = score(static_cast<std::uint32_t>(v));
    for (std::size_t t = 0; t < triangles; ++t)
        triangleScore[t] = vertexScore[indices[t * 3]] + vertexScore[indices[t * 3 + 1]] + vertexScore[indices[t * 3 + 2]];
    std::vector<std::uint32_t> cache;
    std::size_t cursor = 0;
    std::size_t best = 0;
    for (std::size_t t = 1; t < triangles; ++t)
        if (triangleScore[t] > triangleScore[best]) best = t;
    for (std::size_t emittedCount = 0; emittedCount < triangles; ++emittedCount) {
        emitted[best] = 1;
        std::uint32_t tri[3] = {indices[best * 3], indices[best * 3 + 1], indices[best * 3 + 2]};
        out.insert(out.end(), tri, tri + 3);
        for (std::uint32_t v : tri) {
            std::uint32_t *begin = adjacency.data() + offsets[v];
            std::uint32_t *end = begin + remaining[v];
            std::uint32_t *found = std::find(begin, end, static_cast<std::uint32_t>(best));
            if (found != end) {
                std::swap(*found, *(end - 1));
                --remaining[v];
            }
        }
        std::vector<std::uint32_t> next(tri, tri + 3);
        for (std::uint32_t v : cache)
            if (v != tri[0] && v != tri[1] && v != tri[2]) next.push_back(v);
        for (std::size_t i = 0; i < next.size(); ++i) cachePosition[next[i]] = i < static_cast<std::size_t>(kCache) ? static_cast<int>(i) : -1;
        for (std::uint32_t v : next) {
            vertexScore[v] = score(v);
            for (std::uint32_t k = 0; k < remaining[v]; ++k) {
                std::uint32_t t = adjacency[offsets[v] + k];
                triangleScore[t] = vertexScore[indices[t * 3]] + vertexScore[indices[t * 3 + 1]] + vertexScore[indices[t * 3 + 2]];
            }
        }
        if (next.size() > static_cast<std::size_t>(kCache)) next.resize(kCache);
        cache = std::move(next);
        float bestScore = -1;
        bool found = false;
        for (std::uint32_t v : cache) {
            for (std::uint32_t k = 0; k < remaining[v]; ++k) {
                std::uint32_t t = adjacency[offsets[v] + k];
                if (!emitted[t] && triangleScore[t] > bestScore) {
                    bestScore = triangleScore[t];
                    best = t;
                    found = true;
                }
            }
        }
        if (!found) {
            while (cursor < triangles && emitted[cursor]) ++cursor;
            if (cursor >= triangles) break;
            best = cursor;
        }
    }
    return out;
}

float averageCacheMissRatio(const std::vector<std::uint32_t> &indices, std::size_t vertexCount, std::size_t cacheSize) {
    if (indices.size() < 3) return 0;
    std::deque<std::uint32_t> fifo;
    std::vector<char> inCache(vertexCount, 0);
    std::size_t misses = 0;
    for (std::uint32_t i : indices) {
        if (inCache[i]) continue;
        ++misses;
        fifo.push_back(i);
        inCache[i] = 1;
        if (fifo.size() > cacheSize) {
            inCache[fifo.front()] = 0;
            fifo.pop_front();
        }
    }
    return static_cast<float>(misses) / static_cast<float>(indices.size() / 3);
}

void optimize(Primitive &primitive) {
    if (primitive.mode != PrimitiveMode::Triangles) return;
    weldVertices(primitive);
    primitive.indices = optimizeVertexCache(primitive.indices, primitive.positions.size());
    optimizeVertexFetch(primitive);
}

namespace {

struct Quadric {
    std::array<double, 10> q{};

    static Quadric plane(double a, double b, double c, double d, double weight) {
        Quadric r;
        r.q = {a * a, a * b, a * c, a * d, b * b, b * c, b * d, c * c, c * d, d * d};
        for (double &v : r.q) v *= weight;
        return r;
    }
    void add(const Quadric &o) {
        for (std::size_t i = 0; i < 10; ++i) q[i] += o.q[i];
    }
    double evaluate(Vec3 p) const {
        double x = p.x, y = p.y, z = p.z;
        return q[0] * x * x + 2 * q[1] * x * y + 2 * q[2] * x * z + 2 * q[3] * x + q[4] * y * y + 2 * q[5] * y * z +
               2 * q[6] * y + q[7] * z * z + 2 * q[8] * z + q[9];
    }
};

struct Candidate {
    double cost;
    std::uint32_t from, to;
    std::uint32_t stampFrom, stampTo;
    bool operator>(const Candidate &o) const { return cost > o.cost; }
};

}

SimplifyResult simplify(const std::vector<Vec3> &positions, const std::vector<std::uint32_t> &indices,
                        std::size_t targetIndexCount, float maxError) {
    SimplifyResult result;
    std::size_t triangleCount = indices.size() / 3;
    if (indices.size() <= targetIndexCount || triangleCount == 0) {
        result.indices = indices;
        return result;
    }
    std::unordered_map<std::string, std::uint32_t> groupOfPosition;
    std::vector<std::uint32_t> group(positions.size());
    std::vector<Vec3> groupPosition;
    for (std::size_t v = 0; v < positions.size(); ++v) {
        std::string key(reinterpret_cast<const char *>(&positions[v]), sizeof(Vec3));
        auto [it, inserted] = groupOfPosition.emplace(key, static_cast<std::uint32_t>(groupPosition.size()));
        if (inserted) {
            groupPosition.push_back(positions[v]);
        }
        group[v] = it->second;
    }
    std::size_t groups = groupPosition.size();
    std::vector<std::array<std::uint32_t, 3>> corners(triangleCount);
    std::vector<char> alive(triangleCount, 1);
    std::vector<std::vector<std::uint32_t>> fan(groups);
    std::vector<std::vector<std::uint32_t>> membersUsed(groups);
    for (std::size_t t = 0; t < triangleCount; ++t) {
        for (int k = 0; k < 3; ++k) {
            std::uint32_t v = indices[t * 3 + static_cast<std::size_t>(k)];
            corners[t][static_cast<std::size_t>(k)] = v;
            std::vector<std::uint32_t> &used = membersUsed[group[v]];
            if (std::find(used.begin(), used.end(), v) == used.end()) used.push_back(v);
        }
        std::uint32_t g0 = group[corners[t][0]], g1 = group[corners[t][1]], g2 = group[corners[t][2]];
        if (g0 == g1 || g1 == g2 || g0 == g2) {
            alive[t] = 0;
            continue;
        }
        for (std::uint32_t g : {g0, g1, g2}) fan[g].push_back(static_cast<std::uint32_t>(t));
    }
    std::vector<char> locked(groups, 0);
    for (std::size_t g = 0; g < groups; ++g)
        if (membersUsed[g].size() > 1) locked[g] = 1;
    auto groupsOf = [&](std::size_t t) {
        return std::array<std::uint32_t, 3>{group[corners[t][0]], group[corners[t][1]], group[corners[t][2]]};
    };
    auto hasGroup = [&](std::size_t t, std::uint32_t g) {
        auto gs = groupsOf(t);
        return gs[0] == g || gs[1] == g || gs[2] == g;
    };
    auto sharedTriangles = [&](std::uint32_t a, std::uint32_t b) {
        int n = 0;
        for (std::uint32_t t : fan[a])
            if (alive[t] && hasGroup(t, b)) ++n;
        return n;
    };
    std::vector<Quadric> quadric(groups);
    std::vector<char> boundary(groups, 0);
    for (std::size_t t = 0; t < triangleCount; ++t) {
        if (!alive[t]) continue;
        auto gs = groupsOf(t);
        Vec3 a = groupPosition[gs[0]], b = groupPosition[gs[1]], c = groupPosition[gs[2]];
        Vec3 n = cross(b - a, c - a);
        if (length(n) <= 0) continue;
        n = normalize(n);
        Quadric face = Quadric::plane(n.x, n.y, n.z, -dot(n, a), 1);
        for (std::uint32_t g : gs) quadric[g].add(face);
        for (int k = 0; k < 3; ++k) {
            std::uint32_t u = gs[static_cast<std::size_t>(k)], v = gs[static_cast<std::size_t>((k + 1) % 3)];
            if (sharedTriangles(u, v) != 1) continue;
            Vec3 edge = groupPosition[v] - groupPosition[u];
            Vec3 side = cross(n, edge);
            if (length(side) <= 0) continue;
            side = normalize(side);
            Quadric constraint = Quadric::plane(side.x, side.y, side.z, -dot(side, groupPosition[u]), 1);
            quadric[u].add(constraint);
            quadric[v].add(constraint);
            boundary[u] = boundary[v] = 1;
        }
    }
    std::vector<std::uint32_t> stamp(groups, 0);
    std::vector<char> groupAlive(groups, 1);
    std::priority_queue<Candidate, std::vector<Candidate>, std::greater<Candidate>> heap;
    auto neighbours = [&](std::uint32_t g) {
        std::vector<std::uint32_t> out;
        for (std::uint32_t t : fan[g]) {
            if (!alive[t]) continue;
            for (std::uint32_t h : groupsOf(t))
                if (h != g && std::find(out.begin(), out.end(), h) == out.end()) out.push_back(h);
        }
        return out;
    };
    auto consider = [&](std::uint32_t from, std::uint32_t to) {
        if (locked[from]) return;
        if (boundary[from] && sharedTriangles(from, to) != 1) return;
        Quadric q = quadric[from];
        q.add(quadric[to]);
        double cost = std::max(0.0, q.evaluate(groupPosition[to]));
        heap.push({cost, from, to, stamp[from], stamp[to]});
    };
    for (std::uint32_t g = 0; g < groups; ++g)
        for (std::uint32_t h : neighbours(g)) consider(g, h);
    std::size_t liveTriangles = 0;
    for (char a : alive) liveTriangles += a ? 1 : 0;
    double limit = static_cast<double>(maxError) * static_cast<double>(maxError);
    double worst = 0;
    while (liveTriangles * 3 > targetIndexCount && !heap.empty()) {
        Candidate c = heap.top();
        heap.pop();
        if (!groupAlive[c.from] || !groupAlive[c.to] || stamp[c.from] != c.stampFrom || stamp[c.to] != c.stampTo) continue;
        if (c.cost > limit) break;
        std::uint32_t a = c.from, b = c.to;
        int shared = sharedTriangles(a, b);
        if (shared == 0) continue;
        std::vector<std::uint32_t> na = neighbours(a), nb = neighbours(b);
        int common = 0;
        for (std::uint32_t x : na)
            if (std::find(nb.begin(), nb.end(), x) != nb.end()) ++common;
        if (common != shared) continue;
        bool flips = false;
        std::uint32_t replacement = std::numeric_limits<std::uint32_t>::max();
        for (std::uint32_t t : fan[a]) {
            if (!alive[t]) continue;
            auto gs = groupsOf(t);
            if (hasGroup(t, b)) {
                for (int k = 0; k < 3; ++k)
                    if (gs[static_cast<std::size_t>(k)] == b) replacement = corners[t][static_cast<std::size_t>(k)];
                continue;
            }
            Vec3 p[3], q[3];
            for (int k = 0; k < 3; ++k) {
                p[k] = groupPosition[gs[static_cast<std::size_t>(k)]];
                q[k] = gs[static_cast<std::size_t>(k)] == a ? groupPosition[b] : p[k];
            }
            Vec3 before = cross(p[1] - p[0], p[2] - p[0]);
            Vec3 after = cross(q[1] - q[0], q[2] - q[0]);
            float lb = length(before), la = length(after);
            if (la <= 1e-12f * std::max(1.0f, lb) || dot(before, after) < 0.2f * lb * la) {
                flips = true;
                break;
            }
        }
        if (flips || replacement == std::numeric_limits<std::uint32_t>::max()) continue;
        for (std::uint32_t t : fan[a]) {
            if (!alive[t]) continue;
            if (hasGroup(t, b)) {
                alive[t] = 0;
                --liveTriangles;
                continue;
            }
            for (int k = 0; k < 3; ++k)
                if (group[corners[t][static_cast<std::size_t>(k)]] == a) corners[t][static_cast<std::size_t>(k)] = replacement;
            fan[b].push_back(t);
        }
        fan[a].clear();
        groupAlive[a] = 0;
        quadric[b].add(quadric[a]);
        if (boundary[a]) boundary[b] = 1;
        worst = std::max(worst, c.cost);
        std::vector<std::uint32_t> around = neighbours(b);
        ++stamp[b];
        for (std::uint32_t x : around) {
            consider(b, x);
            consider(x, b);
        }
        std::vector<std::uint32_t> &fb = fan[b];
        fb.erase(std::remove_if(fb.begin(), fb.end(), [&](std::uint32_t t) { return !alive[t]; }), fb.end());
    }
    for (std::size_t t = 0; t < triangleCount; ++t)
        if (alive[t]) result.indices.insert(result.indices.end(), corners[t].begin(), corners[t].end());
    result.error = static_cast<float>(std::sqrt(worst));
    return result;
}

std::vector<Lod> generateLods(const Primitive &primitive, const std::vector<float> &ratios, float maxError) {
    std::vector<Lod> lods;
    std::vector<std::uint32_t> current = primitive.indices;
    float error = 0;
    std::size_t original = primitive.indices.size() / 3;
    for (float ratio : ratios) {
        std::size_t target = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(static_cast<double>(original) * ratio))) * 3;
        SimplifyResult r = simplify(primitive.positions, current, target, maxError);
        error = std::max(error, r.error);
        current = r.indices;
        lods.push_back({current, error});
    }
    return lods;
}

}
