#include "physics/tree.hpp"

namespace numen::physics {

int DynamicTree::allocate() {
    if (freeList_ == none) {
        nodes_.push_back({});
        return int(nodes_.size()) - 1;
    }
    int index = freeList_;
    freeList_ = nodes_[std::size_t(index)].parent;
    nodes_[std::size_t(index)] = Node{};
    --free_;
    return index;
}

void DynamicTree::release(int index) {
    nodes_[std::size_t(index)] = Node{};
    nodes_[std::size_t(index)].height = -1;
    nodes_[std::size_t(index)].parent = freeList_;
    freeList_ = index;
    ++free_;
}

int DynamicTree::create(const Bounds3 &bounds, std::uint32_t user) {
    int leaf = allocate();
    nodes_[std::size_t(leaf)].bounds = bounds;
    nodes_[std::size_t(leaf)].user = user;
    nodes_[std::size_t(leaf)].height = 0;
    insertLeaf(leaf);
    ++leaves_;
    return leaf;
}

void DynamicTree::destroy(int proxy) {
    removeLeaf(proxy);
    release(proxy);
    --leaves_;
}

bool DynamicTree::move(int proxy, const Bounds3 &tight, Vec3 displacement, float margin) {
    const Bounds3 &fat = nodes_[std::size_t(proxy)].bounds;
    Vec3 lead = absolute(displacement) * 4.0f;
    Bounds3 loose = expanded(expanded(tight, margin * 4.0f), lead);
    if (encloses(fat, tight) && encloses(loose, fat)) return false;
    Bounds3 next = expanded(tight, margin);
    Vec3 d = displacement * 2.0f;
    if (d.x < 0) next.lower.x += d.x; else next.upper.x += d.x;
    if (d.y < 0) next.lower.y += d.y; else next.upper.y += d.y;
    if (d.z < 0) next.lower.z += d.z; else next.upper.z += d.z;
    removeLeaf(proxy);
    nodes_[std::size_t(proxy)].bounds = next;
    insertLeaf(proxy);
    return true;
}

void DynamicTree::enlarge(int proxy, const Bounds3 &b) {
    removeLeaf(proxy);
    nodes_[std::size_t(proxy)].bounds = joined(nodes_[std::size_t(proxy)].bounds, b);
    insertLeaf(proxy);
}

void DynamicTree::refit(int index) {
    while (index != none) {
        index = balance(index);
        Node &node = nodes_[std::size_t(index)];
        const Node &a = nodes_[std::size_t(node.child1)];
        const Node &b = nodes_[std::size_t(node.child2)];
        node.height = 1 + std::max(a.height, b.height);
        node.bounds = joined(a.bounds, b.bounds);
        index = node.parent;
    }
}

void DynamicTree::insertLeaf(int leaf) {
    if (root_ == none) {
        root_ = leaf;
        nodes_[std::size_t(leaf)].parent = none;
        return;
    }
    Bounds3 leafBounds = nodes_[std::size_t(leaf)].bounds;
    int index = root_;
    while (!nodes_[std::size_t(index)].leaf()) {
        const Node &node = nodes_[std::size_t(index)];
        float area = surfaceArea(node.bounds);
        float combinedArea = surfaceArea(joined(node.bounds, leafBounds));
        float cost = 2.0f * combinedArea;
        float inheritance = 2.0f * (combinedArea - area);
        auto descend = [&](int child) {
            const Node &c = nodes_[std::size_t(child)];
            float joinedArea = surfaceArea(joined(leafBounds, c.bounds));
            return c.leaf() ? joinedArea + inheritance : joinedArea - surfaceArea(c.bounds) + inheritance;
        };
        float cost1 = descend(node.child1);
        float cost2 = descend(node.child2);
        if (cost < cost1 && cost < cost2) break;
        index = cost1 < cost2 ? node.child1 : node.child2;
    }
    int sibling = index;
    int oldParent = nodes_[std::size_t(sibling)].parent;
    int newParent = allocate();
    Node &p = nodes_[std::size_t(newParent)];
    p.parent = oldParent;
    p.bounds = joined(leafBounds, nodes_[std::size_t(sibling)].bounds);
    p.height = nodes_[std::size_t(sibling)].height + 1;
    p.child1 = sibling;
    p.child2 = leaf;
    if (oldParent != none) {
        Node &old = nodes_[std::size_t(oldParent)];
        if (old.child1 == sibling)
            old.child1 = newParent;
        else
            old.child2 = newParent;
    } else {
        root_ = newParent;
    }
    nodes_[std::size_t(sibling)].parent = newParent;
    nodes_[std::size_t(leaf)].parent = newParent;
    refit(newParent);
}

void DynamicTree::removeLeaf(int leaf) {
    if (leaf == root_) {
        root_ = none;
        return;
    }
    int parent = nodes_[std::size_t(leaf)].parent;
    int grand = nodes_[std::size_t(parent)].parent;
    int sibling = nodes_[std::size_t(parent)].child1 == leaf ? nodes_[std::size_t(parent)].child2 : nodes_[std::size_t(parent)].child1;
    if (grand != none) {
        Node &g = nodes_[std::size_t(grand)];
        if (g.child1 == parent)
            g.child1 = sibling;
        else
            g.child2 = sibling;
        nodes_[std::size_t(sibling)].parent = grand;
        release(parent);
        refit(grand);
    } else {
        root_ = sibling;
        nodes_[std::size_t(sibling)].parent = none;
        release(parent);
    }
    nodes_[std::size_t(leaf)].parent = none;
}

int DynamicTree::balance(int ia) {
    Node &a = nodes_[std::size_t(ia)];
    if (a.leaf() || a.height < 2) return ia;
    int ib = a.child1, ic = a.child2;
    Node &b = nodes_[std::size_t(ib)];
    Node &c = nodes_[std::size_t(ic)];
    int difference = c.height - b.height;
    auto replaceInParent = [&](int oldChild, int newChild, int parent) {
        if (parent != none) {
            Node &p = nodes_[std::size_t(parent)];
            if (p.child1 == oldChild)
                p.child1 = newChild;
            else
                p.child2 = newChild;
        } else {
            root_ = newChild;
        }
    };
    if (difference > 1) {
        int f = c.child1, g = c.child2;
        Node &nf = nodes_[std::size_t(f)];
        Node &ng = nodes_[std::size_t(g)];
        c.child1 = ia;
        c.parent = a.parent;
        a.parent = ic;
        replaceInParent(ia, ic, c.parent);
        if (nf.height > ng.height) {
            c.child2 = f;
            a.child2 = g;
            ng.parent = ia;
            a.bounds = joined(b.bounds, ng.bounds);
            c.bounds = joined(a.bounds, nf.bounds);
            a.height = 1 + std::max(b.height, ng.height);
            c.height = 1 + std::max(a.height, nf.height);
        } else {
            c.child2 = g;
            a.child2 = f;
            nf.parent = ia;
            a.bounds = joined(b.bounds, nf.bounds);
            c.bounds = joined(a.bounds, ng.bounds);
            a.height = 1 + std::max(b.height, nf.height);
            c.height = 1 + std::max(a.height, ng.height);
        }
        return ic;
    }
    if (difference < -1) {
        int d = b.child1, e = b.child2;
        Node &nd = nodes_[std::size_t(d)];
        Node &ne = nodes_[std::size_t(e)];
        b.child1 = ia;
        b.parent = a.parent;
        a.parent = ib;
        replaceInParent(ia, ib, b.parent);
        if (nd.height > ne.height) {
            b.child2 = d;
            a.child1 = e;
            ne.parent = ia;
            a.bounds = joined(c.bounds, ne.bounds);
            b.bounds = joined(a.bounds, nd.bounds);
            a.height = 1 + std::max(c.height, ne.height);
            b.height = 1 + std::max(a.height, nd.height);
        } else {
            b.child2 = e;
            a.child1 = d;
            nd.parent = ia;
            a.bounds = joined(c.bounds, nd.bounds);
            b.bounds = joined(a.bounds, ne.bounds);
            a.height = 1 + std::max(c.height, nd.height);
            b.height = 1 + std::max(a.height, ne.height);
        }
        return ib;
    }
    return ia;
}

int DynamicTree::validateNode(int index, bool &ok) const {
    const Node &node = nodes_[std::size_t(index)];
    if (node.leaf()) {
        if (node.height != 0) ok = false;
        return 0;
    }
    const Node &a = nodes_[std::size_t(node.child1)];
    const Node &b = nodes_[std::size_t(node.child2)];
    if (a.parent != index || b.parent != index) ok = false;
    if (!encloses(node.bounds, a.bounds) || !encloses(node.bounds, b.bounds)) ok = false;
    int ha = validateNode(node.child1, ok), hb = validateNode(node.child2, ok);
    int h = 1 + std::max(ha, hb);
    if (h != node.height) ok = false;
    return h;
}

bool DynamicTree::validate() const {
    if (root_ == none) return leaves_ == 0;
    if (nodes_[std::size_t(root_)].parent != none) return false;
    bool ok = true;
    validateNode(root_, ok);
    int count = 0;
    for (int i = freeList_; i != none; i = nodes_[std::size_t(i)].parent) ++count;
    return ok && count == free_ && int(nodes_.size()) - free_ == 2 * leaves_ - 1;
}

float DynamicTree::areaRatio() const {
    if (root_ == none) return 0;
    float rootArea = surfaceArea(nodes_[std::size_t(root_)].bounds);
    float total = 0;
    for (const Node &n : nodes_)
        if (n.height > 0) total += surfaceArea(n.bounds);
    return rootArea > 0 ? total / rootArea : 0;
}

}
