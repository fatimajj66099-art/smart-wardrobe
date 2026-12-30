// wardrobe.h : core data structures (C++17)
#pragma once
#include <algorithm>
#include <deque>
#include <functional>
#include <iostream>
#include <memory>
#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

const std::vector<std::string> CATS = {"Outerwear", "Tops", "Bottoms", "Shoes", "Accessories"};

struct ClothingItem {
    int id = 0;
    std::string name;
    int cat = 0;                 // index into CATS
    std::string sub, hex;
    int warmth = 1, grams = 0;
    std::string tags;            // C=Casual F=Formal S=Sport P=Party
    int wear = 0;
};

// Binary Search Tree. Average O(log n), worst O(n). Key = (value, id).
template <class T>
class BinaryTree {
public:
    using Key = std::pair<T, int>;
    virtual ~BinaryTree() = default;
    void insert(const Key& k) { insert(root, k); }
    void remove(const Key& k) { remove(root, k); }
    void clear() { root.reset(); }
    // order: 0 = pre-order, 1 = in-order, 2 = post-order
    std::vector<int> traverse(int order) const { std::vector<int> out; walk(root.get(), order, out); return out; }
    std::vector<int> range(const T& lo, const T& hi) const { std::vector<int> out; range(root.get(), lo, hi, out); return out; }
    void print() const { print(root.get(), 0); }
protected:
    struct Node {
        Key k;
        int h = 1;
        std::unique_ptr<Node> l, r;
        explicit Node(const Key& key) : k(key) {}
    };
    using Ptr = std::unique_ptr<Node>;
    Ptr root;
    static int height(const Ptr& n) { return n ? n->h : 0; }
    static void update(Node& n) { n.h = 1 + std::max(height(n.l), height(n.r)); }
    virtual Ptr fix(Ptr n) { update(*n); return n; }
private:
    void insert(Ptr& n, const Key& k) {
        if (!n) { n = std::make_unique<Node>(k); return; }
        insert(k < n->k ? n->l : n->r, k);
        n = fix(std::move(n));
    }
    void remove(Ptr& n, const Key& k) {
        if (!n) return;
        if (k < n->k) remove(n->l, k);
        else if (n->k < k) remove(n->r, k);
        else if (!n->l) n = std::move(n->r);
        else if (!n->r) n = std::move(n->l);
        else {                                   // two children: use in-order successor
            Node* m = n->r.get();
            while (m->l) m = m->l.get();
            Key successor = m->k;
            n->k = successor;
            remove(n->r, successor);
        }
        if (n) n = fix(std::move(n));
    }
    static void walk(const Node* n, int order, std::vector<int>& out) {
        if (!n) return;
        if (order == 0) out.push_back(n->k.second);
        walk(n->l.get(), order, out);
        if (order == 1) out.push_back(n->k.second);
        walk(n->r.get(), order, out);
        if (order == 2) out.push_back(n->k.second);
    }
    static void range(const Node* n, const T& lo, const T& hi, std::vector<int>& out) {
        if (!n) return;
        if (!(n->k.first < lo)) range(n->l.get(), lo, hi, out);
        if (!(n->k.first < lo) && !(hi < n->k.first)) out.push_back(n->k.second);
        if (!(hi < n->k.first)) range(n->r.get(), lo, hi, out);
    }
    static void print(const Node* n, int depth) {
        if (!n) return;
        print(n->r.get(), depth + 1);
        std::cout << std::string(depth * 4, ' ') << n->k.first << " #" << n->k.second
                  << " (bf " << height(n->l) - height(n->r) << ")\n";
        print(n->l.get(), depth + 1);
    }
};

using WardrobeBST = BinaryTree<std::string>;     // indexed by name

// AVL tree: insert, delete O(log n); range query O(log n + k)
class WardrobeAVL : public BinaryTree<int> {     // indexed by warmth
public:
    std::vector<std::string> rotations;
private:
    static Ptr rotateRight(Ptr n) {
        Ptr x = std::move(n->l);
        n->l = std::move(x->r);
        update(*n);
        x->r = std::move(n);
        update(*x);
        return x;
    }
    static Ptr rotateLeft(Ptr n) {
        Ptr x = std::move(n->r);
        n->r = std::move(x->l);
        update(*n);
        x->l = std::move(n);
        update(*x);
        return x;
    }
    Ptr fix(Ptr n) override {
        update(*n);
        int bf = height(n->l) - height(n->r);
        if (bf > 1) {
            bool lr = height(n->l->l) < height(n->l->r);
            if (lr) n->l = rotateLeft(std::move(n->l));
            rotations.push_back(lr ? "LR" : "LL");
            return rotateRight(std::move(n));
        }
        if (bf < -1) {
            bool rl = height(n->r->r) < height(n->r->l);
            if (rl) n->r = rotateRight(std::move(n->r));
            rotations.push_back(rl ? "RL" : "RR");
            return rotateLeft(std::move(n));
        }
        return n;
    }
};

// Binary heap: push/pop O(log n). 'before' decides max-heap or min-heap.
template <class T>
class Heap {
    std::vector<T> a;
    std::function<bool(const T&, const T&)> before;
public:
    explicit Heap(std::function<bool(const T&, const T&)> f) : before(std::move(f)) {}
    bool empty() const { return a.empty(); }
    void push(const T& x) {
        a.push_back(x);
        for (size_t i = a.size() - 1; i > 0;) {
            size_t p = (i - 1) / 2;
            if (!before(a[i], a[p])) break;
            std::swap(a[i], a[p]);
            i = p;
        }
    }
    T pop() {                                    // call only when not empty
        T top = a.front();
        a.front() = a.back();
        a.pop_back();
        for (size_t i = 0;;) {
            size_t j = 2 * i + 1;
            if (j >= a.size()) break;
            if (j + 1 < a.size() && before(a[j + 1], a[j])) j++;
            if (!before(a[j], a[i])) break;
            std::swap(a[i], a[j]);
            i = j;
        }
        return top;
    }
};

// N-ary tree: Wardrobe -> Category -> Sub-type -> items
class CategoryTree {
    struct Node {
        std::string name;
        std::vector<std::unique_ptr<Node>> kids;
        explicit Node(std::string n) : name(std::move(n)) {}
        Node* child(const std::string& n) {
            for (auto& k : kids) if (k->name == n) return k.get();
            kids.push_back(std::make_unique<Node>(n));
            return kids.back().get();
        }
    };
    Node root{"Wardrobe"};
    static void print(const Node& n, int depth) {
        std::cout << std::string(depth * 3, ' ') << n.name << '\n';
        for (auto& k : n.kids) print(*k, depth + 1);
    }
public:
    void clear() { root.kids.clear(); for (auto& c : CATS) root.child(c); }
    void add(const ClothingItem& x) { root.child(CATS[x.cat])->child(x.sub)->child(x.name + " #" + std::to_string(x.id)); }
    void print() const { print(root, 0); }
};

// Weighted adjacency list. BFS and DFS are O(V + E).
class OutfitGraph {
    std::unordered_map<int, std::vector<std::pair<int, int>>> adj;   // id -> (neighbour, weight)
    void dfs(int u, std::unordered_set<int>& seen, std::vector<int>& out) const {
        if (!seen.insert(u).second) return;
        out.push_back(u);
        auto it = adj.find(u);
        if (it != adj.end()) for (auto& e : it->second) dfs(e.first, seen, out);
    }
public:
    void clear() { adj.clear(); }
    void addEdge(int a, int b, int w) { adj[a].push_back({b, w}); adj[b].push_back({a, w}); }
    int weight(int a, int b) const {
        auto it = adj.find(a);
        if (it != adj.end()) for (auto& e : it->second) if (e.first == b) return e.second;
        return 0;
    }
    std::vector<int> dfs(int start) const { std::unordered_set<int> s; std::vector<int> out; dfs(start, s, out); return out; }
    std::vector<int> bfs(int start) const {
        std::vector<int> out;
        std::unordered_set<int> seen{start};
        std::queue<int> q;
        q.push(start);
        while (!q.empty()) {
            int u = q.front(); q.pop();
            out.push_back(u);
            auto it = adj.find(u);
            if (it == adj.end()) continue;
            for (auto& e : it->second) if (seen.insert(e.first).second) q.push(e.first);
        }
        return out;
    }
};

// FIFO laundry cooldown queue
struct LaundryQueue {
    std::deque<std::pair<int, int>> q;           // (item id, washes left)
    bool has(int id) const { for (auto& e : q) if (e.first == id) return true; return false; }
    void enqueue(int id, int cycles = 2) { q.push_back({id, cycles}); }
    void remove(int id) { q.erase(std::remove_if(q.begin(), q.end(), [id](auto& e) { return e.first == id; }), q.end()); }
    int wash() {
        for (auto& e : q) e.second--;
        int done = 0;
        while (!q.empty() && q.front().second <= 0) { q.pop_front(); done++; }
        return done;
    }
};

// Two stacks of state snapshots for undo / redo
struct HistoryStack {
    std::vector<std::string> undoStack, redoStack;
    void record(const std::string& s) { undoStack.push_back(s); redoStack.clear(); }
    static bool travel(std::vector<std::string>& from, std::vector<std::string>& to, std::string& state) {
        if (from.empty()) return false;
        to.push_back(state);
        state = from.back();
        from.pop_back();
        return true;
    }
};
