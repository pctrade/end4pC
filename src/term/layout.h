// How the panes of a tab are arranged: a tree where every node is a pane or a split in two. No window code, so it is tested alone with the session.
#pragma once

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <vector>

namespace t3r {

struct Box {
    double x = 0, y = 0, w = 0, h = 0;
    double cx() const { return x + w / 2; }
    double cy() const { return y + h / 2; }
};

enum class Dir { Left, Right, Up, Down };

struct Node {
    int pane = -1;                 // a leaf: the id of its pane
    bool sideBySide = false;       // a split: the two halves are left | right (otherwise top / bottom)
    double ratio = 0.5;            // the share of the first half
    std::unique_ptr<Node> a, b;
    bool leaf() const { return !a; }
};

inline std::unique_ptr<Node> leaf(int pane) {
    auto n = std::make_unique<Node>();
    n->pane = pane;
    return n;
}

// The leaf of `pane`, or nullptr.
inline Node* find(Node* n, int pane) {
    if (!n) return nullptr;
    if (n->leaf()) return n->pane == pane ? n : nullptr;
    if (Node* r = find(n->a.get(), pane)) return r;
    return find(n->b.get(), pane);
}

// The leaf of `pane` becomes a split holding it and the new pane (which comes second: right of it, or under it).
inline void split(Node* root, int pane, int added, bool sideBySide) {
    Node* n = find(root, pane);
    if (!n) return;
    n->a = leaf(pane);
    n->b = leaf(added);
    n->sideBySide = sideBySide;
    n->ratio = 0.5;
    n->pane = -1;
}

// Takes `pane` out: its sibling takes the place of their parent. False when it was the only pane (the tab goes away instead).
inline bool remove(std::unique_ptr<Node>& root, int pane) {
    if (!root || root->leaf()) return false;
    std::unique_ptr<Node>* slot = &root;
    while (true) {
        Node* parent = slot->get();
        const bool aHit = parent->a->leaf() && parent->a->pane == pane, bHit = parent->b->leaf() && parent->b->pane == pane;
        if (aHit || bHit) {
            std::unique_ptr<Node> keep = std::move(aHit ? parent->b : parent->a);
            *slot = std::move(keep);
            return true;
        }
        if (find(parent->a.get(), pane)) slot = &parent->a;
        else if (find(parent->b.get(), pane)) slot = &parent->b;
        else return false;
    }
}

// The boxes of all the panes inside `area`, with `gap` between neighbours.
inline void arrange(const Node* n, const Box& area, double gap, std::map<int, Box>& out) {
    if (!n) return;
    if (n->leaf()) { out[n->pane] = area; return; }
    if (n->sideBySide) {
        const double aw = std::floor((area.w - gap) * n->ratio);
        arrange(n->a.get(), {area.x, area.y, aw, area.h}, gap, out);
        arrange(n->b.get(), {area.x + aw + gap, area.y, area.w - gap - aw, area.h}, gap, out);
    } else {
        const double ah = std::floor((area.h - gap) * n->ratio);
        arrange(n->a.get(), {area.x, area.y, area.w, ah}, gap, out);
        arrange(n->b.get(), {area.x, area.y + ah + gap, area.w, area.h - gap - ah}, gap, out);
    }
}

inline void ids(const Node* n, std::vector<int>& out) {
    if (!n) return;
    if (n->leaf()) { out.push_back(n->pane); return; }
    ids(n->a.get(), out);
    ids(n->b.get(), out);
}

// The pane next to `from` in a direction: of those that lie that way, the one whose centre is nearest (a pane that overlaps `from` in the other axis first).
inline int neighbour(const std::map<int, Box>& boxes, int from, Dir dir) {
    const auto it = boxes.find(from);
    if (it == boxes.end()) return from;
    const Box& f = it->second;
    int best = from;
    double bestScore = 1e18;
    for (const auto& [id, b] : boxes) {
        if (id == from) continue;
        double along, across;  // the distance in the direction, and off to the side
        switch (dir) {
            case Dir::Left: along = f.x - (b.x + b.w); across = std::abs(b.cy() - f.cy()); if (b.cx() >= f.cx()) continue; break;
            case Dir::Right: along = b.x - (f.x + f.w); across = std::abs(b.cy() - f.cy()); if (b.cx() <= f.cx()) continue; break;
            case Dir::Up: along = f.y - (b.y + b.h); across = std::abs(b.cx() - f.cx()); if (b.cy() >= f.cy()) continue; break;
            default: along = b.y - (f.y + f.h); across = std::abs(b.cx() - f.cx()); if (b.cy() <= f.cy()) continue; break;
        }
        const double score = std::max(0.0, along) * 4 + across;
        if (score < bestScore) { bestScore = score; best = id; }
    }
    return best;
}

}  // namespace t3r
