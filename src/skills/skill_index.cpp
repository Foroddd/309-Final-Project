// src/skills/skill_index.cpp Spec §6.3. An inverted index.

#include "skills/skill_index.h"
#include "util/min_heap.h"
#include "util/text.h"

#include <utility>

void SkillIndex::add(std::size_t doc_id, std::string_view text) {
    //Add each word to the document list.
    for (const std::string& word : unique_tokens(text)) {
        postings_[word].push_back(doc_id);
    }
}

const std::vector<std::size_t>* SkillIndex::postings(std::string_view word) const {
    auto it = postings_.find(std::string(word));
    if (it == postings_.end()) return nullptr;
    return &it->second;
}

std::size_t SkillIndex::word_count() const noexcept {
    return postings_.size();
}

std::vector<std::size_t> SkillIndex::search(std::string_view query, std::size_t k) const {
    std::vector<std::size_t> result;
    if (k == 0) return result;

    // count how many query words each document has.
    std::unordered_map<std::size_t, std::size_t> score;
    for (const std::string& word : unique_tokens(query)) {
        const std::vector<std::size_t>* list = postings(word);
        if (list == nullptr) continue;
        for (std::size_t doc : *list) ++score[doc];
    }
    if (score.empty()) return result;

    // store each document's score and ID.
    std::vector<std::pair<std::size_t, std::size_t>> scored;
    for (const auto& entry : score) scored.push_back({entry.second, entry.first});

    // Lower scores rank lower. If tied, larger IDs rank lower
    auto worse = [](const std::pair<std::size_t, std::size_t>& a,
                    const std::pair<std::size_t, std::size_t>& b) {
        if (a.first != b.first) return a.first < b.first;
        return a.second > b.second;
    };

    for (const auto& p : top_k(scored, k, worse)) result.push_back(p.second);
    return result;
}