/*
 * Copyright (C) 2026 Questie contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef QUESTIE_BRIDGE_CONDITIONS_H
#define QUESTIE_BRIDGE_CONDITIONS_H

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace QuestieBridge
{
constexpr std::size_t QuestConditionsMaxQuests = 512;
constexpr std::size_t QuestConditionsMaxNodes = 32;
constexpr std::size_t QuestConditionsMaxDepth = 8;

// Own IDs and prepared wire rows only. A condition reload frees all core pointers.
struct QuestConditionIndex
{
    struct Row
    {
        std::size_t Group;
        std::string Text;
    };

    std::vector<std::uint32_t> Representatives;
    std::vector<Row> Rows;
};

template <typename Quests, typename Conditions>
std::map<std::uint32_t, bool> FindQuestConditionCandidates(Quests const& quests, Conditions const& conditions)
{
    std::map<std::uint32_t, bool> candidates;
    for (auto const& [id, quest] : quests)
        if (id && quest && !conditions(id).empty())
            candidates.emplace(id, true);
    return candidates;
}

template <typename Conditions, typename References>
std::optional<std::string> QuestConditionSignature(Conditions const& conditions, References const& references,
    std::size_t& nodes, std::size_t depth = 0)
{
    if (conditions.empty() || conditions.size() > QuestConditionsMaxNodes || depth >= QuestConditionsMaxDepth)
        return std::nullopt;
    std::map<std::uint32_t, std::vector<std::string>> groups;
    for (auto const* condition : conditions)
    {
        if (!condition || ++nodes > QuestConditionsMaxNodes || condition->ScriptId
            || condition->ConditionTarget || condition->SourceGroup || condition->SourceId)
            return std::nullopt;
        std::string signature;
        if (condition->ReferenceId)
        {
            // AC does not apply NegativeCondition to reference rows. Do not infer it.
            if (condition->NegativeCondition)
                return std::nullopt;
            auto const nested = QuestConditionSignature(references(condition->ReferenceId),
                references, nodes, depth + 1);
            if (!nested)
                return std::nullopt;
            signature = '(' + *nested + ')';
        }
        else
        {
            auto const type = static_cast<std::uint32_t>(condition->ConditionType);
            if (condition->ConditionValue3 || !condition->ConditionValue1
                || (type != 8 && type != 27 && type != 47)
                || (type == 8 && condition->ConditionValue2)
                || (type == 27 && (condition->ConditionValue1 > 255 || condition->ConditionValue2 > 4)))
                return std::nullopt;
            signature = std::to_string(type) + ':' + std::to_string(condition->ConditionValue1)
                + ':' + std::to_string(condition->ConditionValue2) + ':'
                + (condition->NegativeCondition ? "1" : "0");
        }
        groups[condition->ElseGroup].push_back(std::move(signature));
    }
    std::vector<std::string> alternatives;
    for (auto& [id, predicates] : groups)
    {
        (void)id;
        std::sort(predicates.begin(), predicates.end());
        std::string group = "[";
        for (auto const& predicate : predicates)
            group += predicate + ',';
        alternatives.push_back(group + ']');
    }
    std::sort(alternatives.begin(), alternatives.end());
    std::string signature;
    for (auto const& group : alternatives)
        signature += group + '|';
    return signature;
}

template <typename Quests, typename Conditions, typename References>
std::optional<QuestConditionIndex> BuildQuestConditionIndex(Quests const& quests,
    Conditions const& conditions, References const& references)
{
    QuestConditionIndex index;
    std::map<std::string, std::size_t> groups;
    std::vector<std::pair<std::uint32_t, std::size_t>> ordered;
    for (auto const& [id, quest] : quests)
    {
        if (!id || !quest)
            continue;
        std::size_t nodes = 0;
        auto const signature = QuestConditionSignature(conditions(id), references, nodes);
        if (!signature)
            continue;
        if (ordered.size() >= QuestConditionsMaxQuests)
            return std::nullopt;
        auto const [group, inserted] = groups.try_emplace(*signature, groups.size());
        if (inserted)
            index.Representatives.push_back(id);
        ordered.emplace_back(id, group->second);
    }
    std::sort(ordered.begin(), ordered.end());
    index.Rows.reserve(ordered.size());
    for (auto const& [id, group] : ordered)
        index.Rows.push_back({group, "C:" + std::to_string(id)});
    return index;
}

// Keep only scalar copies of the rows visited by the classifier, including
// unsupported quests and nested references. A reload may replace all pointers
// without changing any IDs. Never cache a player's result.
class QuestConditionCache
{
    using Row = std::array<std::uint32_t, 12>;

    template <typename Condition>
    static Row Copy(Condition const* c)
    {
        if (!c)
            return {};
        return {1, static_cast<std::uint32_t>(c->ConditionType), c->ConditionValue1,
            c->ConditionValue2, c->ConditionValue3, c->ElseGroup, c->ReferenceId,
            c->ScriptId, c->ConditionTarget, c->SourceGroup,
            static_cast<std::uint32_t>(c->SourceId), c->NegativeCondition};
    }

    struct Lookup
    {
        std::uint32_t Id;
        bool Reference;
        bool Oversized;
        std::vector<Row> Rows;
    };

public:
    using Candidates = std::map<std::uint32_t, bool>;

    using Clock = std::chrono::steady_clock;

    bool DiscoveryDue(Clock::time_point now) const
    {
        return !_nextDiscovery || now >= *_nextDiscovery;
    }

    void SetCandidates(Clock::time_point now, Candidates candidates)
    {
        // Only new condition-bearing IDs need a full scan. Start one second
        // before the fifth regular state refresh to stagger the two scans.
        _nextDiscovery = now + std::chrono::seconds(_nextDiscovery ? 10 : 9);
        if (_candidates != candidates)
        {
            _candidates = std::move(candidates);
            _valid = false;
        }
    }

    template <typename Conditions, typename References>
    bool Refresh(Conditions const& conditions, References const& references)
    {
        if (_valid)
        {
            bool const unchanged = std::all_of(_lookups.begin(), _lookups.end(), [&](Lookup const& lookup)
            {
                auto const list = lookup.Reference ? references(lookup.Id) : conditions(lookup.Id);
                if (lookup.Oversized)
                    return list.size() > QuestConditionsMaxNodes;
                return std::equal(list.begin(), list.end(), lookup.Rows.begin(), lookup.Rows.end(),
                    [](auto const* c, Row const& row) { return Copy(c) == row; });
            });
            if (unchanged)
                return false;
        }

        _lookups.clear();
        _valid = true;
        auto record = [this](std::uint32_t id, bool reference, auto list)
        {
            // A larger list is never supported. Avoid retaining an unbounded copy.
            auto& lookup = _lookups.emplace_back(Lookup{id, reference, list.size() > QuestConditionsMaxNodes, {}});
            if (!lookup.Oversized)
            {
                lookup.Rows.reserve(list.size());
                for (auto const* c : list)
                    lookup.Rows.push_back(Copy(c));
            }
            return list;
        };
        _index = BuildQuestConditionIndex(_candidates,
            [&](auto id) { return record(id, false, conditions(id)); },
            [&](auto id) { return record(id, true, references(id)); });
        return true;
    }

    QuestConditionIndex const* Get() const
    {
        return _index ? &*_index : nullptr;
    }

private:
    std::optional<Clock::time_point> _nextDiscovery;
    Candidates _candidates;
    std::vector<Lookup> _lookups;
    std::optional<QuestConditionIndex> _index;
    bool _valid = false;
};

template <typename Evaluate>
bool AppendQuestConditions(QuestConditionIndex const& index, Evaluate const& evaluate,
    std::vector<std::string>& rows, std::string& caps, std::size_t reserved)
{
    std::array<bool, QuestConditionsMaxQuests> blocked{};
    for (std::size_t i = 0; i < index.Representatives.size(); ++i)
        blocked[i] = !evaluate(index.Representatives[i]);

    auto const count = std::count_if(index.Rows.begin(), index.Rows.end(),
        [&](auto const& row) { return blocked[row.Group]; });
    if (rows.size() + count + 1 + reserved > 4096)
        return false;
    if (!caps.empty())
        caps += ',';
    caps += "QUESTCONDITIONS";
    rows.reserve(rows.size() + count + 1);
    rows.push_back("P:QC_COUNT:" + std::to_string(count));
    if (count)
    {
        for (auto const& row : index.Rows)
            if (blocked[row.Group])
                rows.push_back(row.Text);
    }
    return true;
}
}

#endif
