// Trees.h - B-Tree and B+ Tree for integer keys (demonstration structures).
//
// Both trees map a key (record id) to a value (byte offset of the record in the data
// file). They live in memory and are rebuilt from the data file when needed.
// Only insert, search and display are implemented (no delete) - on a data change
// the GUI simply rebuilds the tree from the data file.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace evara {

// ---------------------------------------------------------------- B-Tree
// Minimum degree t: every node except the root has between t-1 and 2t-1 keys.
class BTree {
public:
    explicit BTree(int minDegree = 2);
    void clear();
    bool insert(int32_t key, int64_t value);                         // false if key exists
    bool search(int32_t key, int64_t &value, int &nodesVisited) const;
    size_t size() const { return count_; }
    int height() const;                                              // number of levels (0 when empty)
    size_t nodeCount() const;
    int minDegree() const { return t_; }
    std::vector<std::string> levels() const;                         // one text line per level
    std::vector<int32_t> inorder() const;

private:
    struct Node {
        bool leaf = true;
        std::vector<int32_t> keys;
        std::vector<int64_t> vals;
        std::vector<std::unique_ptr<Node>> kids;
    };
    void splitChild(Node *x, size_t i);
    void insertNonFull(Node *x, int32_t key, int64_t val);
    static size_t countNodes(const Node *n);
    static void walk(const Node *n, std::vector<int32_t> &out);

    int t_;
    std::unique_ptr<Node> root_;
    size_t count_ = 0;
};

// --------------------------------------------------------------- B+ Tree
// 'order' = maximum number of children of an internal node (maximum keys = order-1).
// All keys and values live in the leaves; leaves are linked for range scans.
class BPlusTree {
public:
    explicit BPlusTree(int order = 4);
    void clear();
    bool insert(int32_t key, int64_t value);
    bool search(int32_t key, int64_t &value, int &nodesVisited) const;
    std::vector<std::pair<int32_t, int64_t>> rangeScan(int32_t lo, int32_t hi, int &leavesVisited) const;
    size_t size() const { return count_; }
    int height() const;
    size_t nodeCount() const;
    int order() const { return order_; }
    std::vector<std::string> levels() const;                         // internal levels + leaf level
    std::string leafChain() const;                                   // [1 2 3] -> [4 5 6] -> ...

private:
    struct Node {
        bool leaf = true;
        std::vector<int32_t> keys;
        std::vector<int64_t> vals;                                   // leaves only
        std::vector<std::unique_ptr<Node>> kids;                     // internal nodes only
        Node *next = nullptr;                                        // leaves only
    };
    bool insertRec(Node *n, int32_t key, int64_t val, int32_t &upKey, std::unique_ptr<Node> &newRight);
    const Node *findLeaf(int32_t key, int &visited) const;
    static size_t countNodes(const Node *n);

    int order_;
    size_t maxKeys_;
    std::unique_ptr<Node> root_;
    size_t count_ = 0;
};

} // namespace evara
