#include "navmesh.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_map>

namespace numen::navigation {

namespace {

constexpr int kOpen = 1 << 29;
constexpr int kMaxSpan = 1 << 20;
constexpr int kBorderRegion = 0x40000000;
constexpr int kDx[4] = {-1, 0, 1, 0};
constexpr int kDz[4] = {0, 1, 0, -1};

struct Span {
    int low = 0;
    int high = 0;
    std::uint8_t area = kAreaNone;
};

struct Heightfield {
    int width = 0;
    int depth = 0;
    Vec3 origin;
    float cellSize = 0;
    float cellHeight = 0;
    float range = 0;
    std::vector<std::vector<Span>> columns;

    std::vector<Span> &column(int x, int z) { return columns[static_cast<std::size_t>(z) * width + x]; }
};

struct Cell {
    int x = 0;
    int z = 0;
    int y = 0;
    int h = 0;
    std::uint8_t area = kAreaNone;
    int region = 0;
    int distance = 0;
    std::array<int, 4> con{-1, -1, -1, -1};
};

struct Compact {
    int width = 0;
    int depth = 0;
    std::vector<std::pair<int, int>> columns;
    std::vector<Cell> cells;
};

struct GridVertex {
    int x = 0;
    int y = 0;
    int z = 0;
};

struct ContourPoint {
    int x = 0;
    int y = 0;
    int z = 0;
    int region = 0;
};

struct Limits {
    int climb = 0;
    int height = 0;
    int radius = 0;
    int border = 0;
};

void addSpan(std::vector<Span> &column, int low, int high, std::uint8_t area, int merge) {
    Span s{low, high, area};
    std::size_t i = 0;
    while (i < column.size()) {
        Span &c = column[i];
        if (c.high < s.low) {
            ++i;
            continue;
        }
        if (c.low > s.high) break;
        std::uint8_t merged;
        if (std::abs(s.high - c.high) <= merge)
            merged = std::max(s.area, c.area);
        else
            merged = s.high > c.high ? s.area : c.area;
        s.low = std::min(s.low, c.low);
        s.high = std::max(s.high, c.high);
        s.area = merged;
        column.erase(column.begin() + static_cast<std::ptrdiff_t>(i));
    }
    column.insert(column.begin() + static_cast<std::ptrdiff_t>(i), s);
}

float axisOf(Vec3 v, int axis) { return axis == 0 ? v.x : v.z; }

void split(const std::vector<Vec3> &in, int axis, float value, std::vector<Vec3> &below, std::vector<Vec3> &above) {
    below.clear();
    above.clear();
    std::size_t n = in.size();
    for (std::size_t i = 0; i < n; ++i) {
        Vec3 a = in[i], b = in[(i + 1) % n];
        float da = axisOf(a, axis) - value, db = axisOf(b, axis) - value;
        if (da <= 0) below.push_back(a);
        if (da >= 0) above.push_back(a);
        if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
            Vec3 p = a + (b - a) * (da / (da - db));
            below.push_back(p);
            above.push_back(p);
        }
    }
}

void rasterize(Heightfield &hf, Vec3 a, Vec3 b, Vec3 c, std::uint8_t area, int merge) {
    Bounds3 tb;
    tb.include(a);
    tb.include(b);
    tb.include(c);
    float cs = hf.cellSize, ch = hf.cellHeight;
    if (tb.upper.x < hf.origin.x || tb.lower.x > hf.origin.x + hf.width * cs) return;
    if (tb.upper.z < hf.origin.z || tb.lower.z > hf.origin.z + hf.depth * cs) return;
    int z0 = std::clamp(static_cast<int>(std::floor((tb.lower.z - hf.origin.z) / cs)), 0, hf.depth - 1);
    int z1 = std::clamp(static_cast<int>(std::floor((tb.upper.z - hf.origin.z) / cs)), 0, hf.depth - 1);
    std::vector<Vec3> in{a, b, c}, row, rest, cell, rowRest, junk;
    split(in, 2, hf.origin.z + z0 * cs, junk, rest);
    in.swap(rest);
    for (int z = z0; z <= z1; ++z) {
        split(in, 2, hf.origin.z + (z + 1) * cs, row, rest);
        in.swap(rest);
        if (row.size() < 3) continue;
        float minX = row[0].x, maxX = row[0].x;
        for (auto &p : row) {
            minX = std::min(minX, p.x);
            maxX = std::max(maxX, p.x);
        }
        int x0 = std::clamp(static_cast<int>(std::floor((minX - hf.origin.x) / cs)), 0, hf.width - 1);
        int x1 = std::clamp(static_cast<int>(std::floor((maxX - hf.origin.x) / cs)), 0, hf.width - 1);
        split(row, 0, hf.origin.x + x0 * cs, junk, rowRest);
        row.swap(rowRest);
        for (int x = x0; x <= x1; ++x) {
            split(row, 0, hf.origin.x + (x + 1) * cs, cell, rowRest);
            row.swap(rowRest);
            if (cell.size() < 3) continue;
            float lo = cell[0].y, hi = cell[0].y;
            for (auto &p : cell) {
                lo = std::min(lo, p.y);
                hi = std::max(hi, p.y);
            }
            lo -= hf.origin.y;
            hi -= hf.origin.y;
            if (hi < 0 || lo > hf.range) continue;
            lo = std::max(lo, 0.0f);
            int low = std::clamp(static_cast<int>(std::floor(lo / ch)), 0, kMaxSpan - 1);
            int high = std::clamp(static_cast<int>(std::ceil(hi / ch)), low + 1, kMaxSpan);
            addSpan(hf.column(x, z), low, high, area, merge);
        }
    }
}

void filterLowHanging(Heightfield &hf, int climb) {
    for (auto &column : hf.columns) {
        bool previousWalkable = false;
        std::uint8_t previousArea = kAreaNone;
        int previousTop = 0;
        for (auto &s : column) {
            bool walkable = s.area != kAreaNone;
            if (!walkable && previousWalkable && s.high - previousTop <= climb) s.area = previousArea;
            previousWalkable = walkable;
            previousArea = s.area;
            previousTop = s.high;
        }
    }
}

void filterLedges(Heightfield &hf, int height, int climb) {
    std::vector<std::uint8_t> marks;
    for (int z = 0; z < hf.depth; ++z) {
        for (int x = 0; x < hf.width; ++x) {
            auto &column = hf.column(x, z);
            for (std::size_t i = 0; i < column.size(); ++i) {
                Span &s = column[i];
                if (s.area == kAreaNone) continue;
                int floor = s.high;
                int ceiling = i + 1 < column.size() ? column[i + 1].low : kOpen;
                int lowest = kOpen;
                int accessibleLow = floor, accessibleHigh = floor;
                for (int d = 0; d < 4 && lowest >= -climb; ++d) {
                    int nx = x + kDx[d], nz = z + kDz[d];
                    if (nx < 0 || nz < 0 || nx >= hf.width || nz >= hf.depth) {
                        lowest = -climb - 1;
                        break;
                    }
                    auto &other = hf.column(nx, nz);
                    int firstLow = other.empty() ? kOpen : other[0].low;
                    if (std::min(ceiling, firstLow) - floor >= height) {
                        lowest = -climb - 1;
                        break;
                    }
                    for (std::size_t k = 0; k < other.size(); ++k) {
                        int nFloor = other[k].high;
                        int nCeiling = k + 1 < other.size() ? other[k + 1].low : kOpen;
                        if (std::min(ceiling, nCeiling) - std::max(floor, nFloor) < height) continue;
                        int drop = nFloor - floor;
                        lowest = std::min(lowest, drop);
                        if (std::abs(drop) <= climb) {
                            accessibleLow = std::min(accessibleLow, nFloor);
                            accessibleHigh = std::max(accessibleHigh, nFloor);
                        }
                    }
                }
                if (lowest < -climb || accessibleHigh - accessibleLow > climb) s.area = kAreaNone;
            }
        }
    }
}

void filterLowHeight(Heightfield &hf, int height) {
    for (auto &column : hf.columns) {
        for (std::size_t i = 0; i < column.size(); ++i) {
            int ceiling = i + 1 < column.size() ? column[i + 1].low : kOpen;
            if (ceiling - column[i].high < height) column[i].area = kAreaNone;
        }
    }
}

Compact compact(Heightfield &hf, const Limits &limits) {
    Compact c;
    c.width = hf.width;
    c.depth = hf.depth;
    c.columns.resize(static_cast<std::size_t>(hf.width) * hf.depth);
    for (int z = 0; z < hf.depth; ++z) {
        for (int x = 0; x < hf.width; ++x) {
            auto &column = hf.column(x, z);
            int first = static_cast<int>(c.cells.size());
            for (std::size_t i = 0; i < column.size(); ++i) {
                if (column[i].area == kAreaNone) continue;
                Cell cell;
                cell.x = x;
                cell.z = z;
                cell.y = column[i].high;
                cell.h = (i + 1 < column.size() ? column[i + 1].low : kOpen) - column[i].high;
                cell.area = column[i].area;
                c.cells.push_back(cell);
            }
            c.columns[static_cast<std::size_t>(z) * hf.width + x] = {first, static_cast<int>(c.cells.size()) - first};
        }
    }
    for (auto &cell : c.cells) {
        for (int d = 0; d < 4; ++d) {
            int nx = cell.x + kDx[d], nz = cell.z + kDz[d];
            if (nx < 0 || nz < 0 || nx >= c.width || nz >= c.depth) continue;
            auto [first, count] = c.columns[static_cast<std::size_t>(nz) * c.width + nx];
            for (int k = first; k < first + count; ++k) {
                const Cell &n = c.cells[static_cast<std::size_t>(k)];
                int bottom = std::max(cell.y, n.y), top = std::min(cell.y + cell.h, n.y + n.h);
                if (top - bottom >= limits.height && std::abs(n.y - cell.y) <= limits.climb) {
                    cell.con[d] = k;
                    break;
                }
            }
        }
    }
    return c;
}

Vec3 cellCentre(const Heightfield &hf, const Cell &cell) {
    return {hf.origin.x + (cell.x + 0.5f) * hf.cellSize, hf.origin.y + cell.y * hf.cellHeight, hf.origin.z + (cell.z + 0.5f) * hf.cellSize};
}

bool insideObstacle(const Obstacle &o, Vec3 p, float climb) {
    if (o.shape == Obstacle::Shape::Cylinder) {
        float dx = p.x - o.position.x, dz = p.z - o.position.z;
        return dx * dx + dz * dz <= o.radius * o.radius && p.y >= o.position.y - climb && p.y <= o.position.y + o.height;
    }
    Vec3 d = p - o.position;
    return std::fabs(d.x) <= o.halfExtents.x && std::fabs(d.z) <= o.halfExtents.z && d.y >= -o.halfExtents.y - climb && d.y <= o.halfExtents.y;
}

bool insideOutline(const std::vector<Vec2> &outline, float x, float z) {
    bool inside = false;
    for (std::size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++) {
        const Vec2 &a = outline[i], &b = outline[j];
        if ((a.y > z) != (b.y > z) && x < (b.x - a.x) * (z - a.y) / (b.y - a.y) + a.x) inside = !inside;
    }
    return inside;
}

void erode(Compact &c, int radius) {
    if (radius <= 0) return;
    constexpr int kFar = 0xffff;
    for (auto &cell : c.cells) {
        if (cell.area == kAreaNone) {
            cell.distance = 0;
            continue;
        }
        int connected = 0;
        for (int d = 0; d < 4; ++d)
            if (cell.con[d] >= 0 && c.cells[static_cast<std::size_t>(cell.con[d])].area != kAreaNone) ++connected;
        cell.distance = connected == 4 ? kFar : 0;
    }
    auto relax = [&](Cell &cell, int dir, int diagonal) {
        if (cell.con[dir] < 0) return;
        const Cell &a = c.cells[static_cast<std::size_t>(cell.con[dir])];
        cell.distance = std::min(cell.distance, a.distance + 2);
        if (a.con[diagonal] >= 0) cell.distance = std::min(cell.distance, c.cells[static_cast<std::size_t>(a.con[diagonal])].distance + 3);
    };
    for (auto &cell : c.cells) {
        if (cell.distance == 0) continue;
        relax(cell, 0, 3);
        relax(cell, 3, 2);
    }
    for (auto it = c.cells.rbegin(); it != c.cells.rend(); ++it) {
        if (it->distance == 0) continue;
        relax(*it, 2, 1);
        relax(*it, 1, 0);
    }
    for (auto &cell : c.cells)
        if (cell.distance < radius * 2) cell.area = kAreaNone;
}

int regionAt(const Compact &c, int index) { return index < 0 ? 0 : c.cells[static_cast<std::size_t>(index)].region; }

bool inner(const Compact &c, const Cell &cell, int border) {
    return cell.x >= border && cell.z >= border && cell.x < c.width - border && cell.z < c.depth - border;
}

int findRoot(std::vector<int> &parent, int i) {
    while (parent[static_cast<std::size_t>(i)] != i) {
        parent[static_cast<std::size_t>(i)] = parent[static_cast<std::size_t>(parent[static_cast<std::size_t>(i)])];
        i = parent[static_cast<std::size_t>(i)];
    }
    return i;
}

int buildRegions(Compact &c, int border, int minCells) {
    for (auto &cell : c.cells) {
        cell.region = 0;
        if (cell.area == kAreaNone || inner(c, cell, border)) continue;
        if (cell.z < border) cell.region = kBorderRegion | 3;
        else if (cell.z >= c.depth - border) cell.region = kBorderRegion | 4;
        else if (cell.x < border) cell.region = kBorderRegion | 1;
        else cell.region = kBorderRegion | 2;
    }
    std::vector<int> sweepOf(c.cells.size(), 0);
    int next = 1;
    struct Sweep {
        int region = 0;
        int neighbour = 0;
        int count = 0;
    };
    std::vector<Sweep> sweeps;
    for (int z = border; z < c.depth - border; ++z) {
        sweeps.assign(1, Sweep{});
        std::vector<int> counts(static_cast<std::size_t>(next), 0);
        for (int x = border; x < c.width - border; ++x) {
            auto [first, count] = c.columns[static_cast<std::size_t>(z) * c.width + x];
            for (int i = first; i < first + count; ++i) {
                Cell &cell = c.cells[static_cast<std::size_t>(i)];
                if (cell.area == kAreaNone || (cell.region & kBorderRegion)) continue;
                int sid = 0;
                if (cell.con[0] >= 0) {
                    const Cell &a = c.cells[static_cast<std::size_t>(cell.con[0])];
                    if (!(a.region & kBorderRegion) && a.area == cell.area && sweepOf[static_cast<std::size_t>(cell.con[0])] > 0)
                        sid = sweepOf[static_cast<std::size_t>(cell.con[0])];
                }
                if (!sid) {
                    sid = static_cast<int>(sweeps.size());
                    sweeps.push_back({});
                }
                sweepOf[static_cast<std::size_t>(i)] = sid;
                if (cell.con[3] >= 0) {
                    const Cell &b = c.cells[static_cast<std::size_t>(cell.con[3])];
                    int rb = b.region;
                    if (rb > 0 && !(rb & kBorderRegion) && b.area == cell.area) {
                        Sweep &s = sweeps[static_cast<std::size_t>(sid)];
                        if (s.neighbour == 0 || s.neighbour == rb) {
                            s.neighbour = rb;
                            ++s.count;
                            ++counts[static_cast<std::size_t>(rb)];
                        } else {
                            s.neighbour = -1;
                        }
                    }
                }
            }
        }
        for (std::size_t s = 1; s < sweeps.size(); ++s) {
            Sweep &sw = sweeps[s];
            if (sw.neighbour > 0 && counts[static_cast<std::size_t>(sw.neighbour)] == sw.count)
                sw.region = sw.neighbour;
            else
                sw.region = next++;
        }
        for (int x = border; x < c.width - border; ++x) {
            auto [first, count] = c.columns[static_cast<std::size_t>(z) * c.width + x];
            for (int i = first; i < first + count; ++i)
                if (sweepOf[static_cast<std::size_t>(i)] > 0) c.cells[static_cast<std::size_t>(i)].region = sweeps[static_cast<std::size_t>(sweepOf[static_cast<std::size_t>(i)])].region;
        }
    }
    std::vector<int> parent(static_cast<std::size_t>(next));
    std::iota(parent.begin(), parent.end(), 0);
    std::vector<int> size(static_cast<std::size_t>(next), 0);
    std::vector<bool> edge(static_cast<std::size_t>(next), false);
    for (const auto &cell : c.cells) {
        if (cell.region <= 0 || (cell.region & kBorderRegion)) continue;
        ++size[static_cast<std::size_t>(cell.region)];
        for (int d = 0; d < 4; ++d) {
            int r = regionAt(c, cell.con[d]);
            if (r & kBorderRegion) edge[static_cast<std::size_t>(cell.region)] = true;
            else if (r > 0 && r != cell.region) {
                int ra = findRoot(parent, cell.region), rb = findRoot(parent, r);
                if (ra != rb) parent[static_cast<std::size_t>(ra)] = rb;
            }
        }
    }
    std::vector<int> islandSize(static_cast<std::size_t>(next), 0);
    std::vector<bool> islandEdge(static_cast<std::size_t>(next), false);
    for (int r = 1; r < next; ++r) {
        int root = findRoot(parent, r);
        islandSize[static_cast<std::size_t>(root)] += size[static_cast<std::size_t>(r)];
        if (edge[static_cast<std::size_t>(r)]) islandEdge[static_cast<std::size_t>(root)] = true;
    }
    std::vector<int> remap(static_cast<std::size_t>(next), 0);
    int regions = 0;
    for (int r = 1; r < next; ++r) {
        int root = findRoot(parent, r);
        if (size[static_cast<std::size_t>(r)] == 0) continue;
        if (islandSize[static_cast<std::size_t>(root)] < minCells && !islandEdge[static_cast<std::size_t>(root)]) continue;
        remap[static_cast<std::size_t>(r)] = ++regions;
    }
    for (auto &cell : c.cells)
        if (cell.region > 0 && !(cell.region & kBorderRegion)) cell.region = remap[static_cast<std::size_t>(cell.region)];
    return regions;
}

int cornerHeight(const Compact &c, const Cell &cell, int dir) {
    int h = cell.y;
    int dirp = (dir + 1) & 3;
    if (cell.con[dir] >= 0) {
        const Cell &a = c.cells[static_cast<std::size_t>(cell.con[dir])];
        h = std::max(h, a.y);
        if (a.con[dirp] >= 0) h = std::max(h, c.cells[static_cast<std::size_t>(a.con[dirp])].y);
    }
    if (cell.con[dirp] >= 0) {
        const Cell &b = c.cells[static_cast<std::size_t>(cell.con[dirp])];
        h = std::max(h, b.y);
        if (b.con[dir] >= 0) h = std::max(h, c.cells[static_cast<std::size_t>(b.con[dir])].y);
    }
    return h;
}

std::vector<ContourPoint> walk(const Compact &c, std::vector<std::uint8_t> &mask, int start) {
    std::vector<ContourPoint> raw;
    int i = start;
    int dir = 0;
    while (dir < 4 && !(mask[static_cast<std::size_t>(i)] & (1 << dir))) ++dir;
    if (dir == 4) return raw;
    int startDir = dir;
    for (int guard = 0; guard < 1 << 20; ++guard) {
        const Cell &cell = c.cells[static_cast<std::size_t>(i)];
        if (mask[static_cast<std::size_t>(i)] & (1 << dir)) {
            ContourPoint p{cell.x, cornerHeight(c, cell, dir), cell.z, regionAt(c, cell.con[dir])};
            if (cell.con[dir] >= 0 && c.cells[static_cast<std::size_t>(cell.con[dir])].area == kAreaNone) p.region = 0;
            if (dir == 0) p.z += 1;
            else if (dir == 1) {
                p.x += 1;
                p.z += 1;
            } else if (dir == 2)
                p.x += 1;
            raw.push_back(p);
            mask[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(mask[static_cast<std::size_t>(i)] & ~(1 << dir));
            dir = (dir + 1) & 3;
        } else {
            if (cell.con[dir] < 0) break;
            i = cell.con[dir];
            dir = (dir + 3) & 3;
        }
        if (i == start && dir == startDir) break;
    }
    return raw;
}

float pointSegment2(const ContourPoint &p, const ContourPoint &a, const ContourPoint &b) {
    float dx = static_cast<float>(b.x - a.x), dz = static_cast<float>(b.z - a.z);
    float px = static_cast<float>(p.x - a.x), pz = static_cast<float>(p.z - a.z);
    float d = dx * dx + dz * dz;
    float t = d > 0 ? std::clamp((px * dx + pz * dz) / d, 0.0f, 1.0f) : 0;
    float ex = px - dx * t, ez = pz - dz * t;
    return ex * ex + ez * ez;
}

std::vector<ContourPoint> simplify(const std::vector<ContourPoint> &raw, float maxError, float maxLength) {
    std::size_t n = raw.size();
    std::vector<ContourPoint> points(n);
    for (std::size_t k = 0; k < n; ++k) {
        points[k] = raw[k];
        points[k].region = raw[(k + 1) % n].region;
    }
    std::vector<std::size_t> keep;
    for (std::size_t k = 0; k < n; ++k)
        if (points[(k + n - 1) % n].region != points[k].region) keep.push_back(k);
    if (keep.empty()) {
        std::size_t lowest = 0, highest = 0;
        for (std::size_t k = 1; k < n; ++k) {
            const auto &p = points[k];
            if (p.x < points[lowest].x || (p.x == points[lowest].x && p.z < points[lowest].z)) lowest = k;
            if (p.x > points[highest].x || (p.x == points[highest].x && p.z > points[highest].z)) highest = k;
        }
        keep.push_back(std::min(lowest, highest));
        if (lowest != highest) keep.push_back(std::max(lowest, highest));
    }
    float error2 = maxError * maxError;
    for (std::size_t k = 0; k < keep.size() && keep.size() >= 2;) {
        std::size_t a = keep[k], b = keep[(k + 1) % keep.size()];
        if (points[a].region != 0) {
            ++k;
            continue;
        }
        std::size_t best = n;
        float bestDistance = error2;
        for (std::size_t j = (a + 1) % n; j != b; j = (j + 1) % n) {
            float d = pointSegment2(points[j], points[a], points[b]);
            if (d > bestDistance) {
                bestDistance = d;
                best = j;
            }
        }
        if (best < n)
            keep.insert(keep.begin() + static_cast<std::ptrdiff_t>(k + 1), best);
        else
            ++k;
    }
    if (maxLength > 0) {
        float length2 = maxLength * maxLength;
        for (std::size_t k = 0; k < keep.size() && keep.size() >= 2;) {
            std::size_t a = keep[k], b = keep[(k + 1) % keep.size()];
            std::size_t between = (b + n - a) % n;
            float dx = static_cast<float>(points[b].x - points[a].x), dz = static_cast<float>(points[b].z - points[a].z);
            if (points[a].region == 0 && between > 1 && dx * dx + dz * dz > length2)
                keep.insert(keep.begin() + static_cast<std::ptrdiff_t>(k + 1), (a + between / 2) % n);
            else
                ++k;
        }
    }
    std::vector<ContourPoint> out;
    for (auto k : keep) out.push_back(points[k]);
    for (std::size_t k = 0; k < out.size() && out.size() > 1;) {
        auto &a = out[k];
        auto &b = out[(k + 1) % out.size()];
        if (a.x == b.x && a.z == b.z) {
            a.region = b.region;
            out.erase(out.begin() + static_cast<std::ptrdiff_t>((k + 1) % out.size()));
            if (k >= out.size()) k = 0;
        } else {
            ++k;
        }
    }
    long long area = 0;
    for (std::size_t k = 0; k < out.size(); ++k) {
        const auto &a = out[k];
        const auto &b = out[(k + 1) % out.size()];
        area += static_cast<long long>(a.x) * b.z - static_cast<long long>(b.x) * a.z;
    }
    if (area < 0) {
        std::size_t m = out.size();
        std::vector<ContourPoint> reversed(m);
        for (std::size_t k = 0; k < m; ++k) {
            reversed[k] = out[m - 1 - k];
            reversed[k].region = out[(2 * m - 2 - k) % m].region;
        }
        out.swap(reversed);
    }
    return out;
}

long long area2i(const ContourPoint &a, const ContourPoint &b, const ContourPoint &c) {
    return static_cast<long long>(b.x - a.x) * (c.z - a.z) - static_cast<long long>(c.x - a.x) * (b.z - a.z);
}

bool samePlace(const ContourPoint &a, const ContourPoint &b) { return a.x == b.x && a.z == b.z; }

std::vector<std::array<int, 3>> triangulate(const std::vector<ContourPoint> &v) {
    std::vector<std::array<int, 3>> triangles;
    std::vector<int> ring(v.size());
    std::iota(ring.begin(), ring.end(), 0);
    while (ring.size() > 3) {
        std::size_t m = ring.size();
        std::size_t best = m;
        long long bestLength = 0;
        for (std::size_t k = 0; k < m; ++k) {
            int p = ring[(k + m - 1) % m], i = ring[k], q = ring[(k + 1) % m];
            const auto &P = v[static_cast<std::size_t>(p)], &I = v[static_cast<std::size_t>(i)], &Q = v[static_cast<std::size_t>(q)];
            if (area2i(P, I, Q) <= 0) continue;
            bool ear = true;
            for (std::size_t j = 0; j < m && ear; ++j) {
                int r = ring[j];
                if (r == p || r == i || r == q) continue;
                const auto &R = v[static_cast<std::size_t>(r)];
                if (samePlace(R, P) || samePlace(R, I) || samePlace(R, Q)) continue;
                if (area2i(P, I, R) >= 0 && area2i(I, Q, R) >= 0 && area2i(Q, P, R) >= 0) ear = false;
            }
            if (!ear) continue;
            long long dx = Q.x - P.x, dz = Q.z - P.z;
            long long length = dx * dx + dz * dz;
            if (best == m || length < bestLength) {
                best = k;
                bestLength = length;
            }
        }
        if (best == m) {
            std::size_t flat = m;
            for (std::size_t k = 0; k < m && flat == m; ++k) {
                const auto &P = v[static_cast<std::size_t>(ring[(k + m - 1) % m])], &I = v[static_cast<std::size_t>(ring[k])],
                           &Q = v[static_cast<std::size_t>(ring[(k + 1) % m])];
                if (area2i(P, I, Q) == 0) flat = k;
            }
            if (flat == m) return triangles;
            ring.erase(ring.begin() + static_cast<std::ptrdiff_t>(flat));
            continue;
        }
        triangles.push_back({ring[(best + m - 1) % m], ring[best], ring[(best + 1) % m]});
        ring.erase(ring.begin() + static_cast<std::ptrdiff_t>(best));
    }
    if (ring.size() == 3 && area2i(v[static_cast<std::size_t>(ring[0])], v[static_cast<std::size_t>(ring[1])], v[static_cast<std::size_t>(ring[2])]) > 0)
        triangles.push_back({ring[0], ring[1], ring[2]});
    return triangles;
}

std::vector<std::vector<int>> mergePolygons(const std::vector<ContourPoint> &v, const std::vector<std::array<int, 3>> &triangles, int most) {
    std::vector<std::vector<int>> polygons;
    for (const auto &t : triangles) polygons.push_back({t[0], t[1], t[2]});
    auto edgeKey = [](int a, int b) { return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(a)) << 32) | static_cast<std::uint32_t>(b); };
    for (;;) {
        std::unordered_map<std::uint64_t, std::pair<int, int>> edges;
        for (std::size_t p = 0; p < polygons.size(); ++p) {
            const auto &poly = polygons[p];
            for (std::size_t e = 0; e < poly.size(); ++e) edges[edgeKey(poly[e], poly[(e + 1) % poly.size()])] = {static_cast<int>(p), static_cast<int>(e)};
        }
        int bestA = -1, bestB = -1, bestEa = 0, bestEb = 0;
        long long bestLength = -1;
        for (std::size_t a = 0; a < polygons.size(); ++a) {
            const auto &A = polygons[a];
            int na = static_cast<int>(A.size());
            for (int ea = 0; ea < na; ++ea) {
                int u = A[static_cast<std::size_t>(ea)], w = A[static_cast<std::size_t>((ea + 1) % na)];
                auto it = edges.find(edgeKey(w, u));
                if (it == edges.end()) continue;
                int b = it->second.first, eb = it->second.second;
                if (b <= static_cast<int>(a)) continue;
                const auto &B = polygons[static_cast<std::size_t>(b)];
                int nb = static_cast<int>(B.size());
                if (na + nb - 2 > most) continue;
                const auto &U = v[static_cast<std::size_t>(u)], &W = v[static_cast<std::size_t>(w)];
                const auto &aPrev = v[static_cast<std::size_t>(A[static_cast<std::size_t>((ea + na - 1) % na)])];
                const auto &aNext = v[static_cast<std::size_t>(A[static_cast<std::size_t>((ea + 2) % na)])];
                const auto &bPrev = v[static_cast<std::size_t>(B[static_cast<std::size_t>((eb + nb - 1) % nb)])];
                const auto &bNext = v[static_cast<std::size_t>(B[static_cast<std::size_t>((eb + 2) % nb)])];
                if (area2i(aPrev, U, bNext) <= 0 || area2i(bPrev, W, aNext) <= 0) continue;
                long long dx = W.x - U.x, dz = W.z - U.z;
                long long length = dx * dx + dz * dz;
                if (length > bestLength) {
                    bestLength = length;
                    bestA = static_cast<int>(a);
                    bestB = b;
                    bestEa = ea;
                    bestEb = eb;
                }
            }
        }
        if (bestA < 0) break;
        const auto &A = polygons[static_cast<std::size_t>(bestA)];
        const auto &B = polygons[static_cast<std::size_t>(bestB)];
        int na = static_cast<int>(A.size()), nb = static_cast<int>(B.size());
        std::vector<int> merged;
        for (int i = 0; i < na - 1; ++i) merged.push_back(A[static_cast<std::size_t>((bestEa + 1 + i) % na)]);
        for (int i = 0; i < nb - 1; ++i) merged.push_back(B[static_cast<std::size_t>((bestEb + 1 + i) % nb)]);
        polygons[static_cast<std::size_t>(bestA)] = std::move(merged);
        polygons.erase(polygons.begin() + bestB);
    }
    return polygons;
}

}

NavMeshBuilder::NavMeshBuilder(const BuildSettings &settings, Geometry geometry) : settings_(settings), geometry_(std::move(geometry)) {
    settings_.cellSize = std::max(settings_.cellSize, 1e-3f);
    settings_.cellHeight = std::max(settings_.cellHeight, 1e-3f);
    settings_.maxVerticesPerPolygon = std::clamp(settings_.maxVerticesPerPolygon, 3, kMaxPolygonVertices);
    if (geometry_.areas.size() < geometry_.triangles.size()) geometry_.areas.resize(geometry_.triangles.size(), kAreaGround);
    bounds_ = geometry_.bounds();
    if (bounds_.empty()) bounds_ = Bounds3{{0, 0, 0}, {0, 0, 0}};
    float cs = settings_.cellSize;
    if (settings_.tileSize > 0) {
        tileCells_ = std::max(1, static_cast<int>(std::ceil(settings_.tileSize / cs)));
        tileWorld_ = static_cast<float>(tileCells_) * cs;
        tilesX_ = std::max(1, static_cast<int>(std::ceil((bounds_.upper.x - bounds_.lower.x) / tileWorld_)));
        tilesZ_ = std::max(1, static_cast<int>(std::ceil((bounds_.upper.z - bounds_.lower.z) / tileWorld_)));
    }
    buckets_.resize(static_cast<std::size_t>(tilesX_) * tilesZ_);
    float pad = static_cast<float>(border()) * cs;
    for (std::size_t t = 0; t < geometry_.triangles.size(); ++t) {
        Bounds3 tb;
        for (auto i : geometry_.triangles[t]) tb.include(geometry_.vertices[i]);
        if (tileWorld_ <= 0) {
            buckets_[0].push_back(static_cast<std::uint32_t>(t));
            continue;
        }
        int x0 = std::clamp(static_cast<int>(std::floor((tb.lower.x - pad - bounds_.lower.x) / tileWorld_)), 0, tilesX_ - 1);
        int x1 = std::clamp(static_cast<int>(std::floor((tb.upper.x + pad - bounds_.lower.x) / tileWorld_)), 0, tilesX_ - 1);
        int z0 = std::clamp(static_cast<int>(std::floor((tb.lower.z - pad - bounds_.lower.z) / tileWorld_)), 0, tilesZ_ - 1);
        int z1 = std::clamp(static_cast<int>(std::floor((tb.upper.z + pad - bounds_.lower.z) / tileWorld_)), 0, tilesZ_ - 1);
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) buckets_[static_cast<std::size_t>(z) * tilesX_ + x].push_back(static_cast<std::uint32_t>(t));
    }
    dirty_.assign(buckets_.size(), false);
}

int NavMeshBuilder::border() const { return static_cast<int>(std::ceil(settings_.agentRadius / settings_.cellSize)) + 3; }

NavMeshSettings NavMeshBuilder::meshSettings() const {
    NavMeshSettings s;
    s.origin = bounds_.lower;
    s.tileSize = tileWorld_;
    s.cellSize = settings_.cellSize;
    s.climb = settings_.agentClimb;
    return s;
}

Bounds3 NavMeshBuilder::tileBounds(int x, int z) const {
    if (tileWorld_ <= 0) return bounds_;
    Bounds3 b;
    b.lower = {bounds_.lower.x + x * tileWorld_, bounds_.lower.y, bounds_.lower.z + z * tileWorld_};
    b.upper = {b.lower.x + tileWorld_, bounds_.upper.y, b.lower.z + tileWorld_};
    return b;
}

TileData NavMeshBuilder::buildTile(int tx, int tz, BuildStatistics *statistics) const {
    TileData out;
    out.x = tx;
    out.z = tz;
    if (tx < 0 || tz < 0 || tx >= tilesX_ || tz >= tilesZ_) return out;
    const float cs = settings_.cellSize, ch = settings_.cellHeight;
    Limits limits;
    limits.climb = static_cast<int>(std::floor(settings_.agentClimb / ch));
    limits.height = static_cast<int>(std::ceil(settings_.agentHeight / ch));
    limits.radius = static_cast<int>(std::ceil(settings_.agentRadius / cs));
    limits.border = border();
    Bounds3 tb = tileBounds(tx, tz);
    int cellsX = tileWorld_ > 0 ? tileCells_ : std::max(1, static_cast<int>(std::ceil((tb.upper.x - tb.lower.x) / cs)));
    int cellsZ = tileWorld_ > 0 ? tileCells_ : std::max(1, static_cast<int>(std::ceil((tb.upper.z - tb.lower.z) / cs)));

    Heightfield hf;
    hf.width = cellsX + 2 * limits.border;
    hf.depth = cellsZ + 2 * limits.border;
    hf.origin = {tb.lower.x - limits.border * cs, bounds_.lower.y - ch, tb.lower.z - limits.border * cs};
    hf.cellSize = cs;
    hf.cellHeight = ch;
    hf.range = bounds_.upper.y - bounds_.lower.y + 2 * ch;
    hf.columns.resize(static_cast<std::size_t>(hf.width) * hf.depth);

    float walkableY = std::cos(settings_.maxSlopeDegrees * kPi / 180.0f);
    for (auto t : buckets_[static_cast<std::size_t>(tz) * tilesX_ + tx]) {
        const auto &tri = geometry_.triangles[t];
        Vec3 a = geometry_.vertices[tri[0]], b = geometry_.vertices[tri[1]], c = geometry_.vertices[tri[2]];
        Vec3 n = cross(b - a, c - a);
        float l = length(n);
        if (l <= 1e-12f) continue;
        std::uint8_t area = n.y / l > walkableY ? geometry_.areas[t] : kAreaNone;
        rasterize(hf, a, b, c, area, limits.climb);
    }
    filterLowHanging(hf, limits.climb);
    filterLedges(hf, limits.height, limits.climb);
    filterLowHeight(hf, limits.height);
    if (statistics)
        for (const auto &column : hf.columns) statistics->spans += column.size();

    Compact chf = compact(hf, limits);
    for (const auto &[id, o] : obstacles_) {
        (void)id;
        for (auto &cell : chf.cells)
            if (cell.area != kAreaNone && insideObstacle(o, cellCentre(hf, cell), settings_.agentClimb)) cell.area = kAreaNone;
    }
    out.samples.origin = {hf.origin.x, 0, hf.origin.z};
    out.samples.cellSize = cs;
    out.samples.width = chf.width;
    out.samples.depth = chf.depth;
    out.samples.first.reserve(chf.columns.size() + 1);
    for (const auto &[first, count] : chf.columns) {
        out.samples.first.push_back(static_cast<std::uint32_t>(out.samples.heights.size()));
        for (int k = first; k < first + count; ++k) out.samples.heights.push_back(hf.origin.y + chf.cells[static_cast<std::size_t>(k)].y * ch);
    }
    out.samples.first.push_back(static_cast<std::uint32_t>(out.samples.heights.size()));
    erode(chf, limits.radius);
    for (const auto &[id, volume] : volumes_) {
        (void)id;
        if (volume.outline.size() < 3) continue;
        for (auto &cell : chf.cells) {
            if (cell.area == kAreaNone) continue;
            Vec3 p = cellCentre(hf, cell);
            if (p.y >= volume.minY && p.y <= volume.maxY && insideOutline(volume.outline, p.x, p.z)) cell.area = volume.area;
        }
    }
    int regions = buildRegions(chf, limits.border, settings_.minRegionCells);
    if (statistics) {
        statistics->cells += chf.cells.size();
        statistics->regions += static_cast<std::size_t>(regions);
    }

    std::vector<std::uint8_t> mask(chf.cells.size(), 0);
    std::vector<std::uint8_t> regionArea(static_cast<std::size_t>(regions) + 1, kAreaGround);
    for (std::size_t i = 0; i < chf.cells.size(); ++i) {
        const Cell &cell = chf.cells[i];
        if (cell.region <= 0 || (cell.region & kBorderRegion) || cell.area == kAreaNone) continue;
        regionArea[static_cast<std::size_t>(cell.region)] = cell.area;
        std::uint8_t m = 0;
        for (int d = 0; d < 4; ++d) {
            int r = regionAt(chf, cell.con[d]);
            if (cell.con[d] >= 0 && chf.cells[static_cast<std::size_t>(cell.con[d])].area == kAreaNone) r = 0;
            if (r != cell.region) m = static_cast<std::uint8_t>(m | (1 << d));
        }
        mask[i] = m;
    }

    std::vector<GridVertex> grid;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> weld;
    int tolerance = std::max(2, limits.climb);
    auto addVertex = [&](const ContourPoint &p) {
        std::uint64_t k = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(p.x)) << 32) | static_cast<std::uint32_t>(p.z);
        auto &bucket = weld[k];
        for (auto i : bucket)
            if (std::abs(grid[i].y - p.y) <= tolerance) return i;
        auto i = static_cast<std::uint32_t>(grid.size());
        grid.push_back({p.x, p.y, p.z});
        bucket.push_back(i);
        return i;
    };

    struct Built {
        std::vector<std::uint32_t> vertices;
        std::uint8_t area;
    };
    std::vector<Built> built;
    float maxError = settings_.maxEdgeError / cs;
    float maxLength = settings_.maxEdgeLength / cs;
    for (std::size_t i = 0; i < chf.cells.size(); ++i) {
        if (!mask[i]) continue;
        const Cell &cell = chf.cells[i];
        if (cell.region <= 0 || (cell.region & kBorderRegion)) continue;
        auto raw = walk(chf, mask, static_cast<int>(i));
        if (raw.size() < 3) continue;
        auto contour = simplify(raw, maxError, maxLength);
        if (contour.size() < 3) continue;
        if (statistics) ++statistics->contours;
        auto triangles = triangulate(contour);
        auto polygons = mergePolygons(contour, triangles, settings_.maxVerticesPerPolygon);
        for (const auto &poly : polygons) {
            Built b;
            b.area = regionArea[static_cast<std::size_t>(cell.region)];
            for (int local : poly) b.vertices.push_back(addVertex(contour[static_cast<std::size_t>(local)]));
            bool distinct = true;
            for (std::size_t m = 0; m < b.vertices.size() && distinct; ++m)
                for (std::size_t q = m + 1; q < b.vertices.size(); ++q)
                    if (b.vertices[m] == b.vertices[q]) distinct = false;
            if (distinct && b.vertices.size() >= 3) built.push_back(std::move(b));
        }
    }

    auto edgeKey = [](std::uint32_t a, std::uint32_t b) { return (static_cast<std::uint64_t>(a) << 32) | b; };
    std::unordered_map<std::uint64_t, std::uint32_t> owners;
    for (std::size_t p = 0; p < built.size(); ++p) {
        const auto &vs = built[p].vertices;
        for (std::size_t e = 0; e < vs.size(); ++e) owners[edgeKey(vs[e], vs[(e + 1) % vs.size()])] = static_cast<std::uint32_t>(p);
    }
    int lowX = limits.border, highX = hf.width - limits.border, lowZ = limits.border, highZ = hf.depth - limits.border;
    out.vertices.reserve(grid.size());
    for (const auto &g : grid) out.vertices.push_back({hf.origin.x + g.x * cs, hf.origin.y + g.y * ch, hf.origin.z + g.z * cs});
    for (std::size_t p = 0; p < built.size(); ++p) {
        const auto &vs = built[p].vertices;
        Polygon poly;
        poly.count = static_cast<std::uint8_t>(vs.size());
        poly.area = built[p].area;
        poly.flags = kFlagWalk;
        for (std::size_t e = 0; e < vs.size(); ++e) {
            std::uint32_t a = vs[e], b = vs[(e + 1) % vs.size()];
            poly.vertices[e] = a;
            auto it = owners.find(edgeKey(b, a));
            if (it != owners.end() && it->second != p) {
                poly.neighbours[e] = it->second + 1;
                continue;
            }
            const GridVertex &ga = grid[a], &gb = grid[b];
            if (ga.x == lowX && gb.x == lowX) poly.neighbours[e] = kExternalEdge | 0u;
            else if (ga.z == highZ && gb.z == highZ) poly.neighbours[e] = kExternalEdge | 1u;
            else if (ga.x == highX && gb.x == highX) poly.neighbours[e] = kExternalEdge | 2u;
            else if (ga.z == lowZ && gb.z == lowZ) poly.neighbours[e] = kExternalEdge | 3u;
            else poly.neighbours[e] = kNoNeighbour;
        }
        out.polygons.push_back(poly);
    }
    if (statistics) statistics->polygons += out.polygons.size();
    return out;
}

NavMesh NavMeshBuilder::build(BuildStatistics *statistics) const {
    NavMesh mesh(meshSettings());
    for (int z = 0; z < tilesZ_; ++z) {
        for (int x = 0; x < tilesX_; ++x) {
            TileData data = buildTile(x, z, statistics);
            if (!data.polygons.empty()) mesh.setTile(std::move(data));
        }
    }
    return mesh;
}

void NavMeshBuilder::touch(const Bounds3 &box) {
    if (tileWorld_ <= 0) {
        dirty_[0] = true;
        return;
    }
    float pad = static_cast<float>(border()) * settings_.cellSize;
    int x0 = std::clamp(static_cast<int>(std::floor((box.lower.x - pad - bounds_.lower.x) / tileWorld_)), 0, tilesX_ - 1);
    int x1 = std::clamp(static_cast<int>(std::floor((box.upper.x + pad - bounds_.lower.x) / tileWorld_)), 0, tilesX_ - 1);
    int z0 = std::clamp(static_cast<int>(std::floor((box.lower.z - pad - bounds_.lower.z) / tileWorld_)), 0, tilesZ_ - 1);
    int z1 = std::clamp(static_cast<int>(std::floor((box.upper.z + pad - bounds_.lower.z) / tileWorld_)), 0, tilesZ_ - 1);
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) dirty_[static_cast<std::size_t>(z) * tilesX_ + x] = true;
}

std::uint32_t NavMeshBuilder::addObstacle(const Obstacle &obstacle) {
    std::uint32_t id = nextId_++;
    obstacles_.push_back({id, obstacle});
    touch(obstacle.bounds());
    return id;
}

bool NavMeshBuilder::moveObstacle(std::uint32_t id, const Obstacle &obstacle) {
    for (auto &[key, o] : obstacles_) {
        if (key != id) continue;
        touch(o.bounds());
        o = obstacle;
        touch(o.bounds());
        return true;
    }
    return false;
}

bool NavMeshBuilder::removeObstacle(std::uint32_t id) {
    for (std::size_t i = 0; i < obstacles_.size(); ++i) {
        if (obstacles_[i].first != id) continue;
        touch(obstacles_[i].second.bounds());
        obstacles_.erase(obstacles_.begin() + static_cast<std::ptrdiff_t>(i));
        return true;
    }
    return false;
}

std::uint32_t NavMeshBuilder::addAreaVolume(const AreaVolume &volume) {
    std::uint32_t id = nextId_++;
    volumes_.push_back({id, volume});
    Bounds3 b;
    for (auto p : volume.outline) b.include(Vec3{p.x, bounds_.lower.y, p.y});
    if (!b.empty()) touch(b);
    return id;
}

bool NavMeshBuilder::removeAreaVolume(std::uint32_t id) {
    for (std::size_t i = 0; i < volumes_.size(); ++i) {
        if (volumes_[i].first != id) continue;
        Bounds3 b;
        for (auto p : volumes_[i].second.outline) b.include(Vec3{p.x, bounds_.lower.y, p.y});
        if (!b.empty()) touch(b);
        volumes_.erase(volumes_.begin() + static_cast<std::ptrdiff_t>(i));
        return true;
    }
    return false;
}

std::vector<std::pair<int, int>> NavMeshBuilder::dirtyTiles() const {
    std::vector<std::pair<int, int>> out;
    for (int z = 0; z < tilesZ_; ++z)
        for (int x = 0; x < tilesX_; ++x)
            if (dirty_[static_cast<std::size_t>(z) * tilesX_ + x]) out.push_back({x, z});
    return out;
}

std::size_t NavMeshBuilder::update(NavMesh &mesh, std::size_t most) {
    std::size_t rebuilt = 0;
    for (int z = 0; z < tilesZ_; ++z) {
        for (int x = 0; x < tilesX_; ++x) {
            auto index = static_cast<std::size_t>(z) * tilesX_ + x;
            if (!dirty_[index]) continue;
            if (most > 0 && rebuilt >= most) return rebuilt;
            TileData data = buildTile(x, z);
            if (data.polygons.empty())
                mesh.removeTile(x, z);
            else
                mesh.setTile(std::move(data));
            dirty_[index] = false;
            ++rebuilt;
        }
    }
    return rebuilt;
}

}
