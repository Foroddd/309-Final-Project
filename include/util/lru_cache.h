// include/util/lru_cache.h
//
// Spec 4.2

#pragma once
#include <cstddef>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

template <typename Key, typename Value, typename Hash = std::hash<Key>>
class LruCache {
public:
    struct Stats {
        std::size_t hits = 0;        // get() found the key
        std::size_t misses = 0;      // get() did not find the key
        std::size_t evictions = 0;   // put() removed the LRU entry to make room
    };

    // A cache holding at most `capacity` entries. Capacity 0 is legal: such a
    // cache never stores anything (every get() is a miss).
    explicit LruCache(std::size_t capacity) : capacity_(capacity) {}

    // Frees every node.
    ~LruCache() { clear(); }

    // Copying a cache of raw-pointer nodes is not needed; forbid it.
    LruCache(const LruCache&) = delete;
    LruCache& operator=(const LruCache&) = delete;

    // Hit: marks the entry most recently used, counts a hit, and returns a
    //      pointer to its value (valid until the next put/erase/clear).
    // Miss: counts a miss and returns nullptr.
    const Value* get(const Key& key) {
        auto it = map_.find(key);
        if (it == map_.end()) {
            ++stats_.misses;
            return nullptr;
        }
        Node* n = it->second;
        move_to_front(n);
        ++stats_.hits;
        return &n->value;
    }

    // Key present: replaces its value and marks it most recently used (no
    //   eviction, no hit/miss counted).
    // Key absent: if the cache is full, evicts the least recently used entry
    //   (counting one eviction), then inserts the new entry as most recently
    //   used. With capacity 0, does nothing.
    void put(const Key& key, Value value) {
        if (capacity_ == 0) return;

        auto it = map_.find(key);
        if (it != map_.end()) {
            Node* n = it->second;
            n->value = std::move(value);
            move_to_front(n);
            return;
        }

        if (map_.size() >= capacity_) {
            Node* victim = tail_;
            unlink(victim);
            map_.erase(victim->key);   // reads the key before deleting node
            delete victim;
            ++stats_.evictions;
        }

        Node* n = new Node{key, std::move(value), nullptr, nullptr};
        push_front(n);
        map_[key] = n;
    }

    // True if the key is cached. Does NOT change recency or stats.
    bool contains(const Key& key) const {
        return map_.find(key) != map_.end();
    }

    // Removes the key if present (not an eviction). Returns whether it was.
    bool erase(const Key& key) {
        auto it = map_.find(key);
        if (it == map_.end()) return false;
        Node* n = it->second;
        unlink(n);
        map_.erase(it);
        delete n;
        return true;
    }

    // Removes every entry. Stats are kept.
    void clear() {
        Node* n = head_;
        while (n != nullptr) {
            Node* next = n->next; // saves it before delete
            delete n;
            n = next;
        }
        head_ = nullptr;
        tail_ = nullptr;
        map_.clear();
    }

    std::size_t size() const noexcept { return map_.size(); }
    std::size_t capacity() const noexcept { return capacity_; }
    Stats       stats() const noexcept { return stats_; }

    // Keys from most to least recently used, by walking the list from head_.
    // Used by the tests to check your recency order.
    std::vector<Key> keys_mru_to_lru() const {
        std::vector<Key> out;
        for (Node* n = head_; n != nullptr; n = n->next) out.push_back(n->key);
        return out;
    }

private:
    struct Node {
        Key   key;
        Value value;
        Node* prev;
        Node* next;
    };

    // Takes n out the list (isn't deleted)
    void unlink(Node* n) {
        if (n->prev != nullptr) n->prev->next = n->next;
        else head_ = n->next;            // n was  head
        if (n->next != nullptr) n->next->prev = n->prev;
        else tail_ = n->prev;            // n was tail
        n->prev = nullptr;
        n->next = nullptr;
    }

    // Puts n at the front
    void push_front(Node* n) {
        n->prev = nullptr;
        n->next = head_;
        if (head_ != nullptr) head_->prev = n;
        head_ = n;
        if (tail_ == nullptr) tail_ = n;  // if the list was emptuy 
    }

    void move_to_front(Node* n) {
        if (n == head_) return;        // was already most recent
        unlink(n);
        push_front(n);
    }

    std::unordered_map<Key, Node*, Hash> map_;
    Node*       head_ = nullptr;
    Node*       tail_ = nullptr;
    std::size_t capacity_;
    Stats       stats_;
};
