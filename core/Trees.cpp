#include "Trees.h"

#include <algorithm>

namespace evara {

static std::string keysText(const std::vector<int32_t> &k, char open, char close)
{
    std::string s(1, open);
    for (size_t i = 0; i < k.size(); ++i) {
        if (i) s += ' ';
        s += std::to_string(k[i]);
    }
    s += close;
    return s;
}

// ================================================================= B-Tree
BTree::BTree(int minDegree) : t_(minDegree < 2 ? 2 : minDegree) { clear(); }

void BTree::clear()
{
    root_.reset(new Node);
    count_ = 0;
}

bool BTree::search(int32_t key, int64_t &value, int &visited) const
{
    visited = 0;
    const Node *n = root_.get();
    while (n) {
        ++visited;
        size_t i = 0;
        while (i < n->keys.size() && key > n->keys[i]) ++i;
        if (i < n->keys.size() && n->keys[i] == key) {
            value = n->vals[i];
            return true;
        }
        if (n->leaf) return false;
        n = n->kids[i].get();
    }
    return false;
}

void BTree::splitChild(Node *x, size_t i)
{
    size_t t = static_cast<size_t>(t_);
    Node *y = x->kids[i].get();                      // full node with 2t-1 keys
    std::unique_ptr<Node> z(new Node);
    z->leaf = y->leaf;
    z->keys.assign(y->keys.begin() + static_cast<std::ptrdiff_t>(t), y->keys.end());
    z->vals.assign(y->vals.begin() + static_cast<std::ptrdiff_t>(t), y->vals.end());
    int32_t midKey = y->keys[t - 1];
    int64_t midVal = y->vals[t - 1];
    if (!y->leaf) {
        for (size_t k = t; k < y->kids.size(); ++k) z->kids.push_back(std::move(y->kids[k]));
        y->kids.erase(y->kids.begin() + static_cast<std::ptrdiff_t>(t), y->kids.end());
    }
    y->keys.erase(y->keys.begin() + static_cast<std::ptrdiff_t>(t - 1), y->keys.end());
    y->vals.erase(y->vals.begin() + static_cast<std::ptrdiff_t>(t - 1), y->vals.end());
    x->keys.insert(x->keys.begin() + static_cast<std::ptrdiff_t>(i), midKey);
    x->vals.insert(x->vals.begin() + static_cast<std::ptrdiff_t>(i), midVal);
    x->kids.insert(x->kids.begin() + static_cast<std::ptrdiff_t>(i + 1), std::move(z));
}

void BTree::insertNonFull(Node *x, int32_t key, int64_t val)
{
    size_t maxKeys = static_cast<size_t>(2 * t_ - 1);
    if (x->leaf) {
        size_t pos = static_cast<size_t>(std::lower_bound(x->keys.begin(), x->keys.end(), key) - x->keys.begin());
        x->keys.insert(x->keys.begin() + static_cast<std::ptrdiff_t>(pos), key);
        x->vals.insert(x->vals.begin() + static_cast<std::ptrdiff_t>(pos), val);
        return;
    }
    size_t i = static_cast<size_t>(std::upper_bound(x->keys.begin(), x->keys.end(), key) - x->keys.begin());
    if (x->kids[i]->keys.size() == maxKeys) {
        splitChild(x, i);
        if (key > x->keys[i]) ++i;
    }
    insertNonFull(x->kids[i].get(), key, val);
}

bool BTree::insert(int32_t key, int64_t value)
{
    int64_t dummy;
    int visited;
    if (search(key, dummy, visited)) return false;
    size_t maxKeys = static_cast<size_t>(2 * t_ - 1);
    if (root_->keys.size() == maxKeys) {               // root is full: tree grows one level
        std::unique_ptr<Node> s(new Node);
        s->leaf = false;
        s->kids.push_back(std::move(root_));
        root_ = std::move(s);
        splitChild(root_.get(), 0);
    }
    insertNonFull(root_.get(), key, value);
    ++count_;
    return true;
}

int BTree::height() const
{
    if (count_ == 0) return 0;
    int h = 1;
    const Node *n = root_.get();
    while (!n->leaf) {
        n = n->kids[0].get();
        ++h;
    }
    return h;
}

size_t BTree::countNodes(const Node *n)
{
    size_t c = 1;
    for (size_t i = 0; i < n->kids.size(); ++i) c += countNodes(n->kids[i].get());
    return c;
}

size_t BTree::nodeCount() const { return count_ == 0 ? 0 : countNodes(root_.get()); }

std::vector<std::string> BTree::levels() const
{
    std::vector<std::string> out;
    if (count_ == 0) return out;
    std::vector<const Node *> cur(1, root_.get());
    while (!cur.empty()) {
        std::string line;
        std::vector<const Node *> nxt;
        for (size_t i = 0; i < cur.size(); ++i) {
            if (i) line += "  ";
            line += keysText(cur[i]->keys, '[', ']');
            for (size_t k = 0; k < cur[i]->kids.size(); ++k) nxt.push_back(cur[i]->kids[k].get());
        }
        out.push_back(line);
        cur.swap(nxt);
    }
    return out;
}

void BTree::walk(const Node *n, std::vector<int32_t> &out)
{
    for (size_t i = 0; i < n->keys.size(); ++i) {
        if (!n->leaf) walk(n->kids[i].get(), out);
        out.push_back(n->keys[i]);
    }
    if (!n->leaf) walk(n->kids.back().get(), out);
}

std::vector<int32_t> BTree::inorder() const
{
    std::vector<int32_t> v;
    if (count_) walk(root_.get(), v);
    return v;
}

// =============================================================== B+ Tree
BPlusTree::BPlusTree(int order) : order_(order < 3 ? 3 : order), maxKeys_(static_cast<size_t>(order_ - 1)) { clear(); }

void BPlusTree::clear()
{
    root_.reset(new Node);
    count_ = 0;
}

const BPlusTree::Node *BPlusTree::findLeaf(int32_t key, int &visited) const
{
    visited = 0;
    const Node *n = root_.get();
    while (true) {
        ++visited;
        if (n->leaf) return n;
        size_t idx = static_cast<size_t>(std::upper_bound(n->keys.begin(), n->keys.end(), key) - n->keys.begin());
        n = n->kids[idx].get();
    }
}

bool BPlusTree::search(int32_t key, int64_t &value, int &visited) const
{
    const Node *leaf = findLeaf(key, visited);
    auto it = std::lower_bound(leaf->keys.begin(), leaf->keys.end(), key);
    if (it != leaf->keys.end() && *it == key) {
        value = leaf->vals[static_cast<size_t>(it - leaf->keys.begin())];
        return true;
    }
    return false;
}

bool BPlusTree::insertRec(Node *n, int32_t key, int64_t val, int32_t &upKey, std::unique_ptr<Node> &newRight)
{
    if (n->leaf) {
        size_t pos = static_cast<size_t>(std::lower_bound(n->keys.begin(), n->keys.end(), key) - n->keys.begin());
        n->keys.insert(n->keys.begin() + static_cast<std::ptrdiff_t>(pos), key);
        n->vals.insert(n->vals.begin() + static_cast<std::ptrdiff_t>(pos), val);
        if (n->keys.size() <= maxKeys_) return false;
        size_t mid = n->keys.size() / 2;                // split the leaf; first key of right leaf is COPIED up
        std::unique_ptr<Node> r(new Node);
        r->leaf = true;
        r->keys.assign(n->keys.begin() + static_cast<std::ptrdiff_t>(mid), n->keys.end());
        r->vals.assign(n->vals.begin() + static_cast<std::ptrdiff_t>(mid), n->vals.end());
        n->keys.erase(n->keys.begin() + static_cast<std::ptrdiff_t>(mid), n->keys.end());
        n->vals.erase(n->vals.begin() + static_cast<std::ptrdiff_t>(mid), n->vals.end());
        r->next = n->next;
        n->next = r.get();
        upKey = r->keys[0];
        newRight = std::move(r);
        return true;
    }
    size_t idx = static_cast<size_t>(std::upper_bound(n->keys.begin(), n->keys.end(), key) - n->keys.begin());
    int32_t k = 0;
    std::unique_ptr<Node> nr;
    if (!insertRec(n->kids[idx].get(), key, val, k, nr)) return false;
    n->keys.insert(n->keys.begin() + static_cast<std::ptrdiff_t>(idx), k);
    n->kids.insert(n->kids.begin() + static_cast<std::ptrdiff_t>(idx + 1), std::move(nr));
    if (n->keys.size() <= maxKeys_) return false;
    size_t mid = n->keys.size() / 2;                    // split internal node; middle key MOVES up
    upKey = n->keys[mid];
    std::unique_ptr<Node> r(new Node);
    r->leaf = false;
    r->keys.assign(n->keys.begin() + static_cast<std::ptrdiff_t>(mid + 1), n->keys.end());
    for (size_t c = mid + 1; c < n->kids.size(); ++c) r->kids.push_back(std::move(n->kids[c]));
    n->keys.erase(n->keys.begin() + static_cast<std::ptrdiff_t>(mid), n->keys.end());
    n->kids.erase(n->kids.begin() + static_cast<std::ptrdiff_t>(mid + 1), n->kids.end());
    newRight = std::move(r);
    return true;
}

bool BPlusTree::insert(int32_t key, int64_t value)
{
    int64_t dummy;
    int visited;
    if (search(key, dummy, visited)) return false;
    int32_t up = 0;
    std::unique_ptr<Node> right;
    if (insertRec(root_.get(), key, value, up, right)) {   // root split: tree grows one level
        std::unique_ptr<Node> s(new Node);
        s->leaf = false;
        s->keys.push_back(up);
        s->kids.push_back(std::move(root_));
        s->kids.push_back(std::move(right));
        root_ = std::move(s);
    }
    ++count_;
    return true;
}

std::vector<std::pair<int32_t, int64_t>> BPlusTree::rangeScan(int32_t lo, int32_t hi, int &leaves) const
{
    std::vector<std::pair<int32_t, int64_t>> out;
    int visited;
    const Node *leaf = findLeaf(lo, visited);
    leaves = 1;
    while (leaf) {
        for (size_t i = 0; i < leaf->keys.size(); ++i) {
            if (leaf->keys[i] > hi) return out;
            if (leaf->keys[i] >= lo) out.push_back(std::make_pair(leaf->keys[i], leaf->vals[i]));
        }
        leaf = leaf->next;
        if (leaf) ++leaves;
    }
    return out;
}

int BPlusTree::height() const
{
    if (count_ == 0) return 0;
    int h = 1;
    const Node *n = root_.get();
    while (!n->leaf) {
        n = n->kids[0].get();
        ++h;
    }
    return h;
}

size_t BPlusTree::countNodes(const Node *n)
{
    size_t c = 1;
    for (size_t i = 0; i < n->kids.size(); ++i) c += countNodes(n->kids[i].get());
    return c;
}

size_t BPlusTree::nodeCount() const { return count_ == 0 ? 0 : countNodes(root_.get()); }

std::vector<std::string> BPlusTree::levels() const
{
    std::vector<std::string> out;
    if (count_ == 0) return out;
    std::vector<const Node *> cur(1, root_.get());
    while (!cur.empty()) {
        std::string line;
        std::vector<const Node *> nxt;
        bool leafLevel = cur[0]->leaf;
        for (size_t i = 0; i < cur.size(); ++i) {
            if (i) line += "  ";
            line += leafLevel ? keysText(cur[i]->keys, '[', ']') : keysText(cur[i]->keys, '(', ')');
            for (size_t k = 0; k < cur[i]->kids.size(); ++k) nxt.push_back(cur[i]->kids[k].get());
        }
        out.push_back(line);
        cur.swap(nxt);
    }
    return out;
}

std::string BPlusTree::leafChain() const
{
    std::string s;
    const Node *n = root_.get();
    while (!n->leaf) n = n->kids[0].get();
    for (; n; n = n->next) {
        if (!s.empty()) s += " -> ";
        s += keysText(n->keys, '[', ']');
    }
    return s;
}

} // namespace evara
