// src/skills/dep_graph.cpp Spec §6.2.

#include "skills/dep_graph.h"

#include <algorithm>
#include <queue>
#include <unordered_set>

bool DepGraph::add_node(const std::string& name) {
    if (has_node(name)) return false;
    requires_[name];   // add a new node
    return true;
}

bool DepGraph::add_edge(const std::string& from, const std::string& to) {
    auto it = requires_.find(from);
    if (it == requires_.end()) return false;   // node doesn't exist
    std::vector<std::string>& reqs = it->second;
    for (const std::string& r : reqs) {
        if (r == to) return false;             // already added
    }
    reqs.push_back(to);
    required_by_[to].push_back(from);          // store the reverse connection
    return true;
}

bool DepGraph::has_node(const std::string& name) const {
    return requires_.find(name) != requires_.end();
}

std::size_t DepGraph::node_count() const noexcept {
    return requires_.size();
}

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    static const std::vector<std::string> kNone;
    auto it = requires_.find(name);
    if (it == requires_.end()) return kNone;
    return it->second;
}

bool DepGraph::order_from(const std::string& root, std::vector<std::string>* out,
                          std::string* error) const {
    if (!has_node(root)) {
        *error = "unknown: " + root;
        return false;
    }
    out->clear();
    std::unordered_map<std::string, int> color;
    std::vector<std::string> path;
    return dfs(root, color, path, out, error);
}

bool DepGraph::dfs(const std::string& node, std::unordered_map<std::string, int>& color,
                   std::vector<std::string>& path, std::vector<std::string>* out,
                   std::string* error) const {
    color[node] = 1;          // mark as being visited
    path.push_back(node);

    for (const std::string& x : requirements(node)) {
        // Check if the requirement exists.
        if (!has_node(x)) {
            *error = "missing: " + x + " (required by " + node + ")";
            return false;
        }

        int c = 0;            // 0 means not visited
        auto it = color.find(x);
        if (it != color.end()) c = it->second;

        // Check if this node creates a cycle
        if (c == 1) {
            std::size_t start = 0;
            while (path[start] != x) ++start;
            std::string msg = "cycle: ";
            for (std::size_t i = start; i < path.size(); ++i) msg += path[i] + " -> ";
            msg += x;
            *error = msg;
            return false;
        }

        // Visit nodes that haven't been checked yet
        if (c == 0) {
            if (!dfs(x, color, path, out, error)) return false;
        }
    }

    color[node] = 2;    // mark as finished
    path.pop_back();
    out->push_back(node);     // add after its requirements
    return true;
}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    std::vector<std::string> result;
    std::unordered_set<std::string> seen;
    seen.insert(name);        // avoid adding the starting node again

    //search through the connected nodes level by level.
    std::vector<std::string> level;
    level.push_back(name);
    while (!level.empty()) {
        std::vector<std::string> next;
        for (const std::string& node : level) {
            auto it = required_by_.find(node);
            if (it == required_by_.end()) continue;
            for (const std::string& parent : it->second) {
                if (seen.count(parent) == 0) {
                    seen.insert(parent);
                    next.push_back(parent);
                }
            }
        }
        std::sort(next.begin(), next.end());   // sort alphabetically
        for (const std::string& s : next) result.push_back(s);
        level = next;
    }
    return result;
}