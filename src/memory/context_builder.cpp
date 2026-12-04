// src/memory/context_builder.cpp Spec §4.4.

#include "memory/context_builder.h"
#include "util/min_heap.h"

#include <utility>

ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent) {
    ContextPlan plan;
    std::size_t n = items.size();

    // total item size
    std::size_t total = 0;
    for (const ContextItem& it : items) total += it.tokens;

    std::vector<bool> keep(n, true);

    if (total > budget) {
        // Last keep recent items are here unsigned
        std::size_t first_recent = (keep_recent >= n) ? 0 : n - keep_recent;

        // pushes every unprotected item
        MinHeap<std::pair<int, std::size_t>> heap;
        for (std::size_t i = 0; i < n; ++i) {
            bool is_protected = items[i].role == Role::System || items[i].pinned ||
                                i >= first_recent;
            if (!is_protected) heap.push({drop_rank(items[i].role), i});
        }

        // Gets rid of the oldest item until the total is fit
        while (total > budget && !heap.empty()) {
            std::size_t i = heap.pop().second;
            keep[i] = false;
            total -= items[i].tokens;
        }
    }

    for (std::size_t i = 0; i < n; ++i) {
        if (keep[i]) plan.keep.push_back(i);
    }
    plan.total_tokens = total;
    plan.over_budget = total > budget;
    return plan;
}
