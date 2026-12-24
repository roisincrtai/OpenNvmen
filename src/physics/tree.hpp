#pragma once

#include "physics/algebra.hpp"

#include <vector>

namespace numen::physics {

class DynamicTree {
public:
    static constexpr int none = -1;

    int create(const Bounds3 &bounds, std::uint32_t user);
    void destroy(int proxy);
    bool move(int proxy, const Bounds3 &tight, Vec3 displacement, float margin);
    void enlarge(int proxy, const Bounds3 &bounds);

    const Bounds3 &bounds(int proxy) const { return nodes_[std::size_t(proxy)].bounds; }
    std::uint32_t user(int proxy) const { return nodes_[std::size_t(proxy)].user; }
    int height() const { return root_ == none ? 0 : nodes_[std::size_t(root_)].height; }
    int leafCount() const { return leaves_; }
    int nodeCount() const { return int(nodes_.size()) - free_; }
    bool validate() const;
    float areaRatio() const;

    template <class Visit> void query(const Bounds3 &region, Visit &&visit) const {
        if (root_ == none) return;
        int stack[256];
        int top = 0;
        stack[top++] = root_;
        while (top > 0) {
            int index = stack[--top];
            const Node &node = nodes_[std::size_t(index)];
            if (!node.bounds.overlaps(region)) continue;
            if (node.leaf()) {
                if (!visit(index)) return;
            } else if (top + 2 <= 256) {
                stack[top++] = node.child1;
                stack[top++] = node.child2;
            }
        }
    }

    template <class Visit> void rayCast(Vec3 origin, Vec3 dir, float maxDistance, Visit &&visit) const {
        if (root_ == none) return;
        Vec3 inverse = reciprocal(dir);
        float limit = maxDistance;
        std::vector<int> stack{root_};
        while (!stack.empty()) {
            int index = stack.back();
            stack.pop_back();
            const Node &node = nodes_[std::size_t(index)];
            if (!slabs(node.bounds, origin, inverse, limit)) continue;
            if (node.leaf()) {
                limit = visit(index, limit);
                if (limit <= 0) return;
            } else {
                stack.push_back(node.child1);
                stack.push_back(node.child2);
            }
        }
    }

private:
    struct Node {
        Bounds3 bounds;
        int parent = none;
        int child1 = none;
        int child2 = none;
        int height = 0;
        std::uint32_t user = 0;
        bool leaf() const { return child1 == none; }
    };

    int allocate();
    void release(int index);
    void insertLeaf(int leaf);
    void removeLeaf(int leaf);
    int balance(int index);
    void refit(int index);
    int validateNode(int index, bool &ok) const;

    std::vector<Node> nodes_;
    int root_ = none;
    int freeList_ = none;
    int free_ = 0;
    int leaves_ = 0;
};

}
