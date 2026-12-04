// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

// =========================================================================
// Your tests (at least 12 more). Spec §8 lists what they must cover.
// =========================================================================

// ---------------- Heap ----------------

// top() and pop() throw on an empty heap; std::greater makes a max-heap;
// Tests top_k with the example, k == 0, k > n, and empty input.
TEST(heap_empty_throws_and_top_k_edge_cases) {
    MinHeap<int> empty;
    CHECK_THROWS(empty.top(), std::out_of_range);
    CHECK_THROWS(empty.pop(), std::out_of_range);

    MinHeap<int, std::greater<int>> maxh;
    for (int x : {3, 9, 1, 9, 4}) maxh.push(x);
    std::vector<int> got;
    while (!maxh.empty()) got.push_back(maxh.pop());
    CHECK_EQ(got, (std::vector<int>{9, 9, 4, 3, 1}));

    std::vector<int> v{5, 1, 9, 3, 7};
    CHECK_EQ(top_k(v, 2), (std::vector<int>{9, 7}));
    CHECK_EQ(top_k(v, 0), (std::vector<int>{}));
    CHECK_EQ(top_k(v, 10), (std::vector<int>{9, 7, 5, 3, 1}));
    CHECK_EQ(top_k(std::vector<int>{}, 3), (std::vector<int>{}));
}

// Checks top_k against a full sort and prints the runtimes.
TEST(heap_top_k_matches_sort_and_timing) {
    std::mt19937 rng(309);
    std::uniform_int_distribution<int> dist(0, 1000000);
    std::vector<int> data(100000);
    for (int& x : data) x = dist(rng);

    auto t0 = std::chrono::steady_clock::now();
    std::vector<int> best = top_k(data, 10);
    auto t1 = std::chrono::steady_clock::now();
    std::vector<int> sorted = data;
    std::sort(sorted.begin(), sorted.end(), std::greater<int>());
    auto t2 = std::chrono::steady_clock::now();

    std::vector<int> want(sorted.begin(), sorted.begin() + 10);
    CHECK_EQ(best, want);

    double ms_topk = std::chrono::duration<double, std::milli>(t1 - t0).count();
    double ms_sort = std::chrono::duration<double, std::milli>(t2 - t1).count();
    std::printf("    [timing] n = 100000: top_k(k=10) %.3f ms, std::sort %.3f ms\n", ms_topk, ms_sort);
}

// ---------------- LRU ----------------

// get() makes a key most recent; updating a key does not evict anything;
// contains() does not change the order; clear() keeps the hit, miss, and eviction counts.
TEST(lru_recency_update_and_stats) {
    LruCache<std::string, int> c(3);
    c.put("a", 1);
    c.put("b", 2);
    c.put("c", 3);
    REQUIRE(c.get("a") != nullptr);
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"a", "c", "b"}));

    c.put("b", 20);   // update: no eviction; moves to the front
    CHECK_EQ(c.stats().evictions, std::size_t{0});
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"b", "a", "c"}));
    REQUIRE(c.get("b") != nullptr);
    CHECK_EQ(*c.get("b"), 20);

    c.put("d", 4);    // full: removes the least recent key, "c"
    CHECK(!c.contains("c"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"d", "b", "a"}));
    CHECK(c.get("c") == nullptr);
    CHECK_EQ(c.stats().hits, std::size_t{3});
    CHECK_EQ(c.stats().misses, std::size_t{1});
    CHECK_EQ(c.stats().evictions, std::size_t{1});

    c.clear();
    CHECK_EQ(c.size(), std::size_t{0});
    CHECK_EQ(c.stats().hits, std::size_t{3});   // stats stay the same
}

// Tests capacities 0 and 1, and erasing the first, middle, and last nodes.
TEST(lru_capacity_zero_one_and_erase) {
    LruCache<int, int> zero(0);
    zero.put(1, 1);
    CHECK_EQ(zero.size(), std::size_t{0});
    CHECK(zero.get(1) == nullptr);

    LruCache<int, std::string> one(1);
    one.put(1, "x");
    one.put(2, "y");
    CHECK(!one.contains(1));
    CHECK_EQ(one.keys_mru_to_lru(), (std::vector<int>{2}));
    CHECK_EQ(one.stats().evictions, std::size_t{1});

    LruCache<int, int> c(5);
    for (int i = 1; i <= 5; ++i) c.put(i, i * 10);   // list order: 5 4 3 2 1
    CHECK(c.erase(5));   // first node
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 3, 2, 1}));
    CHECK(c.erase(3));   // middle node
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 2, 1}));
    CHECK(c.erase(1));   // last node
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<int>{4, 2}));
    CHECK(!c.erase(99)); // key is not present
    CHECK_EQ(c.stats().evictions, std::size_t{0});   // erase does not count as an eviction
}

// ---------------- BST ----------------

static std::vector<std::uint64_t> bst_ids(const MemoryIndex& t) {
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    return ids;
}

/*
   Tests the three remove cases, root removal, duplicate inserts, and in-order traversal.
   Second tree: the root is removed, and successor 60 has a right child:
            50
          /    \
        30      70
               /  \
             60    80
               \
                65
*/
TEST(bst_remove_cases_and_duplicates) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 20, 40, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "x"}));
    CHECK(t.remove(20));   // leaf node
    CHECK(t.remove(30));   // one child: 40
    CHECK(t.remove(70));   // two children
    CHECK_EQ(bst_ids(t), (std::vector<std::uint64_t>{40, 50, 60, 80}));
    CHECK(!t.remove(70));  // already removed
    CHECK_EQ(t.size(), std::size_t{4});

    MemoryIndex r;
    for (std::uint64_t id : {50, 30, 70, 60, 80, 65}) REQUIRE(r.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    CHECK(r.remove(50));   // root has two children
    CHECK_EQ(bst_ids(r), (std::vector<std::uint64_t>{30, 60, 65, 70, 80}));
    REQUIRE(r.find(65) != nullptr);
    CHECK_EQ(r.find(65)->text, std::string("m65"));
    while (r.size() > 0) {
        std::vector<std::uint64_t> ids = bst_ids(r);
        CHECK(r.remove(ids[ids.size() / 2]));
    }
    CHECK_EQ(r.height(), std::size_t{0});

    MemoryIndex d;
    CHECK(d.insert(MemoryRecord{5, "five"}));
    CHECK(!d.insert(MemoryRecord{5, "other"}));
    CHECK_EQ(d.size(), std::size_t{1});
    CHECK_EQ(d.find(5)->text, std::string("five"));
    for (std::uint64_t id : {9, 2, 7, 1, 8, 3}) d.insert(MemoryRecord{id, ""});
    CHECK_EQ(bst_ids(d), (std::vector<std::uint64_t>{1, 2, 3, 5, 7, 8, 9}));
}

/*
   Tests height() on a hand-drawn tree, then prints the heights for
   ids 1..1000 inserted in order and in shuffled order.
            50
          /    \
        30      70
       /  \       \
     20    40      80
                     \
                      90
*/
TEST(bst_height_hand_drawn_and_sequential) {
    MemoryIndex t;
    CHECK_EQ(t.height(), std::size_t{0});
    for (std::uint64_t id : {50, 30, 70, 20, 40, 80}) t.insert(MemoryRecord{id, ""});
    CHECK_EQ(t.height(), std::size_t{3});
    t.insert(MemoryRecord{90, ""});
    CHECK_EQ(t.height(), std::size_t{4});

    std::vector<std::uint64_t> ids;
    for (std::uint64_t i = 1; i <= 1000; ++i) ids.push_back(i);
    MemoryIndex seq;
    for (std::uint64_t id : ids) seq.insert(MemoryRecord{id, ""});
    std::mt19937 rng(309);
    std::shuffle(ids.begin(), ids.end(), rng);
    MemoryIndex shuf;
    for (std::uint64_t id : ids) shuf.insert(MemoryRecord{id, ""});

    std::printf("    [height] ids 1..1000 in order: %zu, shuffled: %zu\n", seq.height(), shuf.height());
    CHECK_EQ(seq.height(), std::size_t{1000});
    CHECK(shuf.height() < 50);
}

// ---------------- Context ----------------

// System, pinned, and recent items stay; tools are removed first, then older items;
// over_budget is true only when the kept items are still over the budget.
TEST(ctx_protected_drop_order_and_over_budget) {
    std::vector<ContextItem> items{
        {Role::System, 30, false},   // 0 stays because it is the system item
        {Role::Tool, 10, false},     // 1 is removed
        {Role::Tool, 40, true},      // 2 stays because it is pinned
        {Role::User, 10, false},     // 3 is removed
        {Role::Assistant, 10, false},// 4 is removed
        {Role::User, 20, false}};    // 5 stays because it is recent
    ContextPlan p = select_context(items, 50, 1);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 2, 5}));
    CHECK_EQ(p.total_tokens, std::size_t{90});
    CHECK(p.over_budget);
    CHECK(!select_context(items, 90, 1).over_budget);   // total is exactly the budget

    std::vector<ContextItem> order{
        {Role::User, 10, false},      // item 0
        {Role::Assistant, 10, false}, // item 1
        {Role::Tool, 10, false},      // item 2
        {Role::User, 10, false},      // item 3
        {Role::Assistant, 10, false}, // item 4
        {Role::Tool, 10, false}};     // item 5
    CHECK_EQ(select_context(order, 60, 0).keep, (std::vector<std::size_t>{0, 1, 2, 3, 4, 5}));
    // Removes 3: both tools (2 and 5), then the oldest assistant (1).
    CHECK_EQ(select_context(order, 30, 0).keep, (std::vector<std::size_t>{0, 3, 4}));
    // If keep_recent is larger than the list, every item stays.
    CHECK_EQ(select_context(order, 10, 100).keep.size(), std::size_t{6});
}

// ---------------- Policy ----------------

static CommandRequest cmd(const std::string& program, std::vector<std::string> args = {}) {
    CommandRequest r;
    r.program = program;
    r.args = std::move(args);
    return r;
}

// Tests allow, deny, and ask for each policy, plus a rate limit of 0
// and checks that its stored request count stays within the limit.
TEST(pol_each_policy) {
    AllowlistPolicy allow({"ls", "git"});
    Decision d = allow.evaluate(cmd("ls"));
    CHECK(d.kind == Decision::Kind::Allow);
    CHECK_EQ(d.policy, std::string("allowlist"));
    CHECK(allow.evaluate(cmd("rm")).kind == Decision::Kind::Deny);
    CHECK(allow.evaluate(cmd("lss")).kind == Decision::Kind::Deny);   // only an exact match is allowed

    ArgumentPatternPolicy pat({";", "rm -rf", ""});
    CHECK(pat.evaluate(cmd("cat", {"a;", "rm", "b"})).kind == Decision::Kind::Deny);
    d = pat.evaluate(cmd("rm", {"-rf", "/"}));
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("patterns"));
    CHECK(pat.evaluate(cmd("echo", {"hi"})).kind == Decision::Kind::Allow);   // an empty pattern is ignored

    ConfirmPolicy conf({"git"});
    d = conf.evaluate(cmd("git", {"status"}));
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("confirm"));
    CHECK(conf.evaluate(cmd("ls")).kind == Decision::Kind::Allow);

    ManualClock clock(0);
    RateLimitPolicy none(0, 10.0, clock);
    CHECK(none.evaluate(cmd("ls")).kind == Decision::Kind::Deny);
    RateLimitPolicy p(3, 5.0, clock);
    for (int i = 0; i < 3; ++i) CHECK(p.evaluate(cmd("ls")).kind == Decision::Kind::Allow);
    for (int i = 0; i < 10; ++i) CHECK(p.evaluate(cmd("ls")).kind == Decision::Kind::Deny);
    CHECK_EQ(p.tracked(), std::size_t{3});   // denied requests are not counted
}

// An empty chain denies; all-Allow returns "chain"; Deny takes priority over Ask;
// nested chains return the policy that made the final decision.
TEST(pol_chain_precedence_and_nesting) {
    PolicyChain empty;
    Decision d = empty.evaluate(cmd("ls"));
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("chain"));
    CHECK(!empty.add(nullptr));

    PolicyChain ok;
    ok.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "a"));
    ok.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "b"));
    d = ok.evaluate(cmd("ls"));
    CHECK(d.kind == Decision::Kind::Allow);
    CHECK_EQ(d.policy, std::string("chain"));

    PolicyChain mixed;
    mixed.add(std::make_unique<FixedPolicy>(Decision::Kind::Ask, "asker"));
    mixed.add(std::make_unique<FixedPolicy>(Decision::Kind::Deny, "denier"));
    CHECK_EQ(mixed.evaluate(cmd("ls")).policy, std::string("denier"));

    auto inner = std::make_unique<PolicyChain>();
    inner->add(std::make_unique<AllowlistPolicy>(std::vector<std::string>{"ls", "git"}));
    inner->add(std::make_unique<ConfirmPolicy>(std::vector<std::string>{"git"}));
    PolicyChain outer;
    outer.add(std::make_unique<ArgumentPatternPolicy>(std::vector<std::string>{";"}));
    outer.add(std::move(inner));
    d = outer.evaluate(cmd("rm"));
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("allowlist"));   // returns the leaf policy, not "chain"
    d = outer.evaluate(cmd("git", {"status"}));
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("confirm"));
}

// ---------------- Graph ----------------

static DepGraph make_graph(const std::vector<std::string>& nodes,
                           const std::vector<std::pair<std::string, std::string>>& edges) {
    DepGraph g;
    for (const std::string& n : nodes) g.add_node(n);
    for (const auto& e : edges) g.add_edge(e.first, e.second);
    return g;
}

// Tests a chain, self-loop, three-node cycle, missing requirement, and
// unknown root, including the exact error messages.
TEST(graph_chain_and_error_messages) {
    std::vector<std::string> out;
    std::string err;

    DepGraph chain = make_graph({"a", "b", "c"}, {{"a", "b"}, {"b", "c"}});
    REQUIRE(chain.order_from("a", &out, &err));
    CHECK_EQ(out, (std::vector<std::string>{"c", "b", "a"}));

    DepGraph self = make_graph({"a"}, {{"a", "a"}});
    CHECK(!self.order_from("a", &out, &err));
    CHECK_EQ(err, std::string("cycle: a -> a"));

    DepGraph three = make_graph({"a", "b", "c"}, {{"a", "b"}, {"b", "c"}, {"c", "a"}});
    CHECK(!three.order_from("a", &out, &err));
    CHECK_EQ(err, std::string("cycle: a -> b -> c -> a"));

    DepGraph miss = make_graph({"a", "b"}, {{"a", "b"}, {"b", "gone"}});
    CHECK(!miss.order_from("a", &out, &err));
    CHECK_EQ(err, std::string("missing: gone (required by b)"));

    CHECK(!miss.order_from("nope", &out, &err));
    CHECK_EQ(err, std::string("unknown: nope"));
}

// dependents() lists closest items first and sorts ties alphabetically;
// it also handles cycles and names that are not nodes.
TEST(graph_dependents_ordering) {
    DepGraph g = make_graph({"app", "zeta", "alpha", "lib", "util", "x", "y"},
                            {{"zeta", "lib"}, {"alpha", "lib"}, {"lib", "util"},
                             {"app", "zeta"}, {"x", "y"}, {"y", "x"}, {"x", "ghost"}});
    CHECK_EQ(g.dependents("util"), (std::vector<std::string>{"lib", "alpha", "zeta", "app"}));
    CHECK_EQ(g.dependents("app"), (std::vector<std::string>{}));
    CHECK_EQ(g.dependents("x"), (std::vector<std::string>{"y"}));          // cycle does not include the starting node
    CHECK_EQ(g.dependents("ghost"), (std::vector<std::string>{"x", "y"})); // ghost is not a graph node
}

// ---------------- Index 

// Each document appears once in the postings; results match linear_search
// on generated documents, and the test prints the timing results.
TEST(index_postings_and_timing) {
    SkillIndex small;
    small.add(0, "Format format FORMAT numbers");
    small.add(1, "numbers numbers");
    REQUIRE(small.postings("format") != nullptr);
    CHECK_EQ(*small.postings("format"), (std::vector<std::size_t>{0}));
    CHECK_EQ(*small.postings("numbers"), (std::vector<std::size_t>{0, 1}));
    CHECK_EQ(small.word_count(), std::size_t{2});

    std::mt19937 rng(309);
    std::vector<std::string> vocab;
    for (int i = 0; i < 2000; ++i) vocab.push_back("w" + std::to_string(i));
    std::uniform_int_distribution<std::size_t> pick(0, vocab.size() - 1);

    for (std::size_t n : {std::size_t{100}, std::size_t{1000}, std::size_t{5000}}) {
        std::vector<std::string> docs;
        SkillIndex ix;
        for (std::size_t id = 0; id < n; ++id) {
            std::string text;
            for (int w = 0; w < 12; ++w) text += vocab[pick(rng)] + " ";
            docs.push_back(text);
            ix.add(id, text);
        }
        std::vector<std::string> queries;
        for (int q = 0; q < 50; ++q) queries.push_back(vocab[pick(rng)] + " " + vocab[pick(rng)]);

        for (const std::string& q : queries) CHECK_EQ(ix.search(q, 5), linear_search(docs, q, 5));

        auto t0 = std::chrono::steady_clock::now();
        for (const std::string& q : queries) (void)ix.search(q, 5);
        auto t1 = std::chrono::steady_clock::now();
        for (const std::string& q : queries) (void)linear_search(docs, q, 5);
        auto t2 = std::chrono::steady_clock::now();
        double idx_ms = std::chrono::duration<double, std::milli>(t1 - t0).count() / queries.size();
        double lin_ms = std::chrono::duration<double, std::milli>(t2 - t1).count() / queries.size();
        std::printf("    [timing] %zu docs: index %.4f ms/query, linear %.4f ms/query\n", n, idx_ms, lin_ms);
    }
}

int main(int argc, char** argv) { return mt::run_all(argc, argv); }