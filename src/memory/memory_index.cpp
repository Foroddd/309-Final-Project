// src/memory/memory_index.cpp Spec §4.3. Unbalanced BST

#include "memory/memory_index.h"

#include <utility>

MemoryIndex::~MemoryIndex() {
    destroy(root_);
}

// Deletes all nodes in the tree, starting with the children.
void MemoryIndex::destroy(Node* n) {
    if (n == nullptr) return;
    destroy(n->left);
    destroy(n->right);
    delete n;
}

bool MemoryIndex::insert(MemoryRecord rec) {
    // Go through the tree to find where the new node belongs
    Node* parent = nullptr;
    Node* cur = root_;
    while (cur != nullptr) {
        if (rec.id == cur->rec.id) return false;// don't add duplicates
        parent = cur;
        if (rec.id < cur->rec.id) cur = cur->left;
        else cur = cur->right;
    }

    Node* n = new Node;
    n->rec = std::move(rec);
    if (parent == nullptr) root_ = n;              // first node in the tree
    else if (n->rec.id < parent->rec.id) parent->left = n;
    else parent->right = n;
    ++count_;
    return true;
}

const MemoryRecord* MemoryIndex::find(std::uint64_t id) const {
    Node* cur = root_;
    while (cur != nullptr) {
        if (id == cur->rec.id) return &cur->rec;
        if (id < cur->rec.id) cur = cur->left;
        else cur = cur->right;
    }
    return nullptr;
}

bool MemoryIndex::remove(std::uint64_t id) {
    // Find the node we want to remove and its parent
    Node* parent = nullptr;
    Node* cur = root_;
    while (cur != nullptr && cur->rec.id != id) {
        parent = cur;
        if (id < cur->rec.id) cur = cur->left;
        else cur = cur->right;
    }
    if (cur == nullptr) return false;   // node wasn't found

    // If the node has 2 children, replace it with the next smallest node.
    if (cur->left != nullptr && cur->right != nullptr) {
        Node* succ_parent = cur;
        Node* succ = cur->right;
        while (succ->left != nullptr) {
            succ_parent = succ;
            succ = succ->left;
        }
        cur->rec = std::move(succ->rec);
        parent = succ_parent;
        cur = succ;
    }

    // Remove the node and connect its parent to its child, if it has one
    Node* child = (cur->left != nullptr) ? cur->left : cur->right;
    if (parent == nullptr) root_ = child;          // removing the root
    else if (parent->left == cur) parent->left = child;
    else parent->right = child;

    delete cur;
    --count_;
    return true;
}

std::size_t MemoryIndex::size() const noexcept { return count_; }

std::size_t MemoryIndex::height() const {
    return height_of(root_);
}

std::size_t MemoryIndex::height_of(const Node* n) {
    if (n == nullptr) return 0;
    std::size_t lh = height_of(n->left);
    std::size_t rh = height_of(n->right);
    return 1 + (lh > rh ? lh : rh);
}

void MemoryIndex::for_each_in_order(const std::function<void(const MemoryRecord&)>& fn) const {
    in_order(root_, fn);
}

void MemoryIndex::in_order(const Node* n, const std::function<void(const MemoryRecord&)>& fn) {
    if (n == nullptr) return;
    in_order(n->left, fn);
    fn(n->rec);
    in_order(n->right, fn);
}

void MemoryIndex::clear() {
    destroy(root_);
    root_ = nullptr;
    count_ = 0;
}
