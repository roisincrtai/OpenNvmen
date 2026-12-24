#include "bvh.hpp"

#include "workers.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace numen::light {

float surfaceArea(const Bounds3 &bounds) {
    if (bounds.empty()) return 0;
    Vec3 e = bounds.extent();
    return 2 * (e.x * e.y + e.y * e.z + e.z * e.x);
}

namespace {

constexpr int kMaxBins = 64;
constexpr std::size_t kParallelGrain = 8192;

struct Bin {
    Bounds3 bounds;
    std::uint32_t count = 0;
};

struct Binning {
    std::array<std::array<Bin, kMaxBins>, 3> axes;
};

struct Extent {
    Bounds3 bounds;
    Bounds3 centres;
};

struct Choice {
    int axis = -1;
    float position = 0;
    float cost = INFINITY;
    std::size_t index = 0;
};

struct Task {
    std::int32_t node;
    std::uint32_t begin;
    std::uint32_t end;
};

class Builder {
public:
    Builder(std::span<const Bounds3> boxes, const BuildOptions &options, std::vector<std::uint32_t> &order)
        : boxes_(boxes), options_(options), order_(order), centres_(boxes.size()) {
        options_.bins = std::clamp(options_.bins, 2, kMaxBins);
        options_.leafSize = std::max(options_.leafSize, 1);
        options_.maxLeafSize = std::max(options_.maxLeafSize, options_.leafSize);
        for (std::size_t i = 0; i < boxes.size(); ++i) centres_[i] = boxes[i].centre();
    }

    void top(std::vector<Node> &nodes, std::vector<Task> &tasks, std::uint32_t threshold) {
        nodes.reserve(boxes_.size() * 2);
        nodes.push_back({});
        grow(nodes, 0, 0, static_cast<std::uint32_t>(boxes_.size()), true, threshold, &tasks);
    }

    void subtree(std::vector<Node> &nodes, std::uint32_t begin, std::uint32_t end) {
        nodes.reserve((end - begin) * 2);
        nodes.push_back({});
        grow(nodes, 0, begin, end, false, 0, nullptr);
    }

private:
    std::span<const Bounds3> boxes_;
    BuildOptions options_;
    std::vector<std::uint32_t> &order_;
    std::vector<Vec3> centres_;

    Extent measure(std::uint32_t begin, std::uint32_t end, bool parallel) const {
        auto gather = [&](std::size_t from, std::size_t to) {
            Extent e;
            for (std::size_t i = from; i < to; ++i) {
                std::uint32_t p = order_[i];
                e.bounds.include(boxes_[p]);
                e.centres.include(centres_[p]);
            }
            return e;
        };
        std::size_t count = end - begin;
        if (!parallel || count < kParallelGrain * 2) return gather(begin, end);
        std::vector<Extent> parts((count + kParallelGrain - 1) / kParallelGrain);
        Workers::shared().run(count, kParallelGrain, [&](std::size_t from, std::size_t to) {
            parts[from / kParallelGrain] = gather(begin + from, begin + to);
        });
        Extent all;
        for (const auto &part : parts) {
            all.bounds.include(part.bounds);
            all.centres.include(part.centres);
        }
        return all;
    }

    Choice binned(std::uint32_t begin, std::uint32_t end, const Extent &extent, bool parallel) const {
        int bins = options_.bins;
        Vec3 low = extent.centres.lower, size = extent.centres.extent();
        auto fill = [&](std::size_t from, std::size_t to, Binning &binning) {
            for (std::size_t i = from; i < to; ++i) {
                std::uint32_t p = order_[i];
                for (int axis = 0; axis < 3; ++axis) {
                    float s = component(size, axis);
                    if (s <= 0) continue;
                    int b = static_cast<int>((component(centres_[p], axis) - component(low, axis)) / s * static_cast<float>(bins));
                    b = std::clamp(b, 0, bins - 1);
                    binning.axes[axis][b].bounds.include(boxes_[p]);
                    ++binning.axes[axis][b].count;
                }
            }
        };
        Binning binning;
        std::size_t count = end - begin;
        if (!parallel || count < kParallelGrain * 2) {
            fill(begin, end, binning);
        } else {
            std::vector<Binning> parts((count + kParallelGrain - 1) / kParallelGrain);
            Workers::shared().run(count, kParallelGrain, [&](std::size_t from, std::size_t to) {
                fill(begin + from, begin + to, parts[from / kParallelGrain]);
            });
            for (const auto &part : parts)
                for (int axis = 0; axis < 3; ++axis)
                    for (int b = 0; b < bins; ++b) {
                        binning.axes[axis][b].bounds.include(part.axes[axis][b].bounds);
                        binning.axes[axis][b].count += part.axes[axis][b].count;
                    }
        }
        Choice best;
        float parentArea = surfaceArea(extent.bounds);
        for (int axis = 0; axis < 3; ++axis) {
            float s = component(size, axis);
            if (s <= 0) continue;
            const auto &row = binning.axes[axis];
            std::array<float, kMaxBins> rightArea{};
            std::array<std::uint32_t, kMaxBins> rightCount{};
            Bounds3 right;
            std::uint32_t rc = 0;
            for (int b = bins - 1; b > 0; --b) {
                right.include(row[b].bounds);
                rc += row[b].count;
                rightArea[b] = surfaceArea(right);
                rightCount[b] = rc;
            }
            Bounds3 left;
            std::uint32_t lc = 0;
            for (int b = 0; b < bins - 1; ++b) {
                left.include(row[b].bounds);
                lc += row[b].count;
                if (lc == 0 || rightCount[b + 1] == 0) continue;
                float cost = options_.traversalCost +
                             options_.intersectionCost *
                                 (surfaceArea(left) * static_cast<float>(lc) + rightArea[b + 1] * static_cast<float>(rightCount[b + 1])) /
                                 parentArea;
                if (cost < best.cost) {
                    best.cost = cost;
                    best.axis = axis;
                    best.position = component(low, axis) + s * static_cast<float>(b + 1) / static_cast<float>(bins);
                    best.index = lc;
                }
            }
        }
        return best;
    }

    Choice sweep(std::uint32_t begin, std::uint32_t end, const Extent &extent) {
        Choice best;
        std::size_t count = end - begin;
        float parentArea = surfaceArea(extent.bounds);
        std::vector<float> rightArea(count);
        std::vector<std::uint32_t> sorted(order_.begin() + begin, order_.begin() + end);
        for (int axis = 0; axis < 3; ++axis) {
            std::sort(sorted.begin(), sorted.end(), [&](std::uint32_t a, std::uint32_t b) {
                float ca = component(centres_[a], axis), cb = component(centres_[b], axis);
                return ca < cb || (ca == cb && a < b);
            });
            Bounds3 right;
            for (std::size_t i = count; i-- > 1;) {
                right.include(boxes_[sorted[i]]);
                rightArea[i] = surfaceArea(right);
            }
            Bounds3 left;
            for (std::size_t i = 0; i + 1 < count; ++i) {
                left.include(boxes_[sorted[i]]);
                float cost = options_.traversalCost + options_.intersectionCost *
                                                          (surfaceArea(left) * static_cast<float>(i + 1) +
                                                           rightArea[i + 1] * static_cast<float>(count - i - 1)) /
                                                          parentArea;
                if (cost < best.cost) {
                    best.cost = cost;
                    best.axis = axis;
                    best.index = i + 1;
                }
            }
        }
        if (best.axis >= 0) {
            int axis = best.axis;
            std::sort(order_.begin() + begin, order_.begin() + end, [&](std::uint32_t a, std::uint32_t b) {
                float ca = component(centres_[a], axis), cb = component(centres_[b], axis);
                return ca < cb || (ca == cb && a < b);
            });
        }
        return best;
    }

    void grow(std::vector<Node> &nodes, std::int32_t index, std::uint32_t begin, std::uint32_t end, bool parallel,
              std::uint32_t threshold, std::vector<Task> *tasks) {
        std::uint32_t count = end - begin;
        Extent extent = measure(begin, end, parallel);
        nodes[index].lower = extent.bounds.lower;
        nodes[index].upper = extent.bounds.upper;
        if (tasks && count <= threshold) {
            tasks->push_back({index, begin, end});
            return;
        }
        auto makeLeaf = [&] {
            nodes[index].first = static_cast<std::int32_t>(begin);
            nodes[index].count = static_cast<std::int32_t>(count);
        };
        if (count <= 1) return makeLeaf();
        float leafCost = options_.intersectionCost * static_cast<float>(count);
        std::uint32_t middle = begin;
        Choice choice;
        if (options_.split == Split::Sweep) {
            choice = sweep(begin, end, extent);
            middle = begin + static_cast<std::uint32_t>(choice.index);
        } else if (options_.split == Split::Median) {
            Vec3 size = extent.centres.extent();
            int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
            if (component(size, axis) > 0) {
                middle = begin + count / 2;
                std::nth_element(order_.begin() + begin, order_.begin() + middle, order_.begin() + end, [&](std::uint32_t a, std::uint32_t b) {
                    return component(centres_[a], axis) < component(centres_[b], axis);
                });
                choice.axis = axis;
                choice.cost = 0;
            }
        } else {
            choice = binned(begin, end, extent, parallel);
            if (choice.axis >= 0) {
                int axis = choice.axis;
                Vec3 low = extent.centres.lower, size = extent.centres.extent();
                int bins = options_.bins;
                float s = component(size, axis);
                int cut = static_cast<int>(std::lround((choice.position - component(low, axis)) / s * static_cast<float>(bins)));
                auto split = std::partition(order_.begin() + begin, order_.begin() + end, [&](std::uint32_t p) {
                    int b = static_cast<int>((component(centres_[p], axis) - component(low, axis)) / s * static_cast<float>(bins));
                    return std::clamp(b, 0, bins - 1) < cut;
                });
                middle = static_cast<std::uint32_t>(split - order_.begin());
            }
        }
        bool worth = choice.axis >= 0 && (options_.split == Split::Median ? count > static_cast<std::uint32_t>(options_.leafSize)
                                                                           : choice.cost < leafCost || count > static_cast<std::uint32_t>(options_.leafSize));
        if (!worth && count <= static_cast<std::uint32_t>(options_.maxLeafSize)) return makeLeaf();
        if (choice.axis < 0 || middle == begin || middle == end) middle = begin + count / 2;
        std::int32_t left = static_cast<std::int32_t>(nodes.size());
        nodes.push_back({});
        nodes.push_back({});
        nodes[index].first = left;
        nodes[index].count = 0;
        grow(nodes, left, begin, middle, parallel, threshold, tasks);
        grow(nodes, left + 1, middle, end, parallel, threshold, tasks);
    }
};

}

Bvh Bvh::build(std::span<const Bounds3> bounds, const BuildOptions &options) {
    Bvh bvh;
    if (bounds.empty()) return bvh;
    bvh.order.resize(bounds.size());
    std::iota(bvh.order.begin(), bvh.order.end(), 0u);
    Builder builder(bounds, options, bvh.order);
    unsigned workers = Workers::shared().size();
    bool parallel = options.parallel && workers > 1 && bounds.size() >= 4096 && options.split != Split::Sweep;
    if (!parallel) {
        builder.subtree(bvh.nodes, 0, static_cast<std::uint32_t>(bounds.size()));
        bvh.nodes.shrink_to_fit();
        return bvh;
    }
    std::vector<Task> tasks;
    std::uint32_t threshold = std::max<std::uint32_t>(1024, static_cast<std::uint32_t>(bounds.size() / (workers * 8)));
    builder.top(bvh.nodes, tasks, threshold);
    std::vector<std::vector<Node>> parts(tasks.size());
    Workers::shared().run(tasks.size(), 1, [&](std::size_t from, std::size_t to) {
        for (std::size_t t = from; t < to; ++t) builder.subtree(parts[t], tasks[t].begin, tasks[t].end);
    });
    for (std::size_t t = 0; t < tasks.size(); ++t) {
        const auto &part = parts[t];
        std::int32_t base = static_cast<std::int32_t>(bvh.nodes.size()) - 1;
        auto relocate = [&](Node node) {
            if (!node.leaf()) node.first += base;
            return node;
        };
        bvh.nodes[tasks[t].node] = relocate(part[0]);
        for (std::size_t i = 1; i < part.size(); ++i) bvh.nodes.push_back(relocate(part[i]));
    }
    bvh.nodes.shrink_to_fit();
    return bvh;
}

void Bvh::refit(std::span<const Bounds3> bounds) {
    auto leaves = [&](std::size_t from, std::size_t to) {
        for (std::size_t i = from; i < to; ++i) {
            Node &node = nodes[i];
            if (!node.leaf()) continue;
            Bounds3 box;
            for (std::int32_t k = 0; k < node.count; ++k) box.include(bounds[order[node.first + k]]);
            node.lower = box.lower;
            node.upper = box.upper;
        }
    };
    if (nodes.size() > 4 * kParallelGrain) Workers::shared().run(nodes.size(), kParallelGrain, leaves);
    else leaves(0, nodes.size());
    for (std::size_t i = nodes.size(); i-- > 0;) {
        Node &node = nodes[i];
        if (node.leaf()) continue;
        const Node &a = nodes[node.first];
        const Node &b = nodes[node.first + 1];
        node.lower = min(a.lower, b.lower);
        node.upper = max(a.upper, b.upper);
    }
}

float Bvh::cost(float traversalCost, float intersectionCost) const {
    if (nodes.empty()) return 0;
    float root = surfaceArea(nodes[0].bounds());
    if (root <= 0) return intersectionCost * static_cast<float>(order.size());
    double total = 0;
    for (const auto &node : nodes) {
        double share = surfaceArea(node.bounds()) / root;
        total += node.leaf() ? share * intersectionCost * node.count : share * traversalCost;
    }
    return static_cast<float>(total);
}

int Bvh::depth() const {
    if (nodes.empty()) return 0;
    std::vector<std::pair<std::int32_t, int>> stack{{0, 1}};
    int deepest = 0;
    while (!stack.empty()) {
        auto [index, level] = stack.back();
        stack.pop_back();
        deepest = std::max(deepest, level);
        if (!nodes[index].leaf()) {
            stack.push_back({nodes[index].first, level + 1});
            stack.push_back({nodes[index].first + 1, level + 1});
        }
    }
    return deepest;
}

bool Bvh::valid(std::span<const Bounds3> bounds, bool tight) const {
    if (nodes.empty()) return bounds.empty();
    std::vector<int> seen(bounds.size(), 0);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const Node &node = nodes[i];
        Bounds3 box;
        if (node.leaf()) {
            if (node.first < 0 || static_cast<std::size_t>(node.first + node.count) > order.size()) return false;
            for (std::int32_t k = 0; k < node.count; ++k) {
                std::uint32_t p = order[node.first + k];
                if (p >= bounds.size()) return false;
                ++seen[p];
                box.include(bounds[p]);
            }
        } else {
            if (node.first <= static_cast<std::int32_t>(i) || static_cast<std::size_t>(node.first + 1) >= nodes.size()) return false;
            box.include(nodes[node.first].bounds());
            box.include(nodes[node.first + 1].bounds());
        }
        Bounds3 own = node.bounds();
        if (!own.contains(box.lower) || !own.contains(box.upper)) return false;
        if (tight && !(own.lower == box.lower && own.upper == box.upper)) return false;
    }
    for (int s : seen)
        if (s != 1) return false;
    return true;
}

}
