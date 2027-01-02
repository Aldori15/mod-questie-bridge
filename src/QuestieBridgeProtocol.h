/*
 * Copyright (C) 2026 Questie contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef QUESTIE_BRIDGE_PROTOCOL_H
#define QUESTIE_BRIDGE_PROTOCOL_H

#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace QuestieBridge
{
constexpr std::uint32_t ProtocolVersion = 23;
// Optional INFO fields are plain chat text. Never send control characters,
// WoW markup, or protocol separators from a custom world database label.
inline std::string BuildInfoDetails(std::string_view date, std::string_view database)
{
    date = date.substr(0, 10);
    if (date.size() != 10 || date[4] != '-' || date[7] != '-' || date == "1970-01-01"
        || date.find_first_not_of("0123456789-") != std::string_view::npos)
        date = "unknown";
    if (database.empty() || database.size() > 64
        || database.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ._+-()/:")
            != std::string_view::npos)
        database = "unknown";
    return "~" + std::string(date) + '~' + std::string(database);
}

// One-shot diagnostics use their own request number, independent of snapshot ACKs.
struct QuestQuery
{
    std::uint32_t Request;
    std::uint32_t QuestId;
};

inline std::optional<QuestQuery> ParseQuestQuery(std::string_view body)
{
    auto const separator = body.find('~');
    if (separator == std::string_view::npos)
        return std::nullopt;
    auto parse = [](std::string_view field, std::uint32_t& value)
    {
        if (field.empty() || field.front() == '0')
            return false;
        auto const end = field.data() + field.size();
        auto const result = std::from_chars(field.data(), end, value);
        return result.ec == std::errc() && result.ptr == end;
    };
    QuestQuery query{};
    if (!parse(body.substr(0, separator), query.Request) || !parse(body.substr(separator + 1), query.QuestId))
        return std::nullopt;
    return query;
}

template <typename Player, typename Quest>
std::string QuestResetState(Player* player, Quest const* quest)
{
    // Match RewardQuest's ordering. SatisfyQuestDay also checks the daily
    // limit for ordinary quests, so only use it for the separate DF list.
    if (quest->IsDFQuest())
        return player->SatisfyQuestDay(quest, false) ? "D0" : "D1";
    if (quest->IsDaily())
        return player->IsDailyQuestDone(quest->GetQuestId()) ? "D1" : "D0";
    if (quest->IsWeekly())
        return player->SatisfyQuestWeek(quest, false) ? "W0" : "W1";
    if (quest->IsMonthly())
        return player->SatisfyQuestMonth(quest, false) ? "M0" : "M1";
    if (quest->IsSeasonal())
        return player->SatisfyQuestSeasonal(quest, false) ? "S0" : "S1";
    return quest->IsRepeatable() ? "R" : "N";
}

using CapabilityMask = std::array<std::uint32_t, 4>;

struct WireCapability
{
    std::string_view Name;
    std::size_t Bit;
};

// Permanent wire assignments; these are not configuration flags.
constexpr std::array<WireCapability, 20> WireCapabilities = {{
    {"EVENTS", 0}, {"VALUES", 1}, {"SCOURGE", 2}, {"QUELDANAS", 3},
    {"KALUAK", 4}, {"HEARTBEAT", 5}, {"QUESTPOOLS", 6}, {"WINTERGRASP", 7},
    {"ICC", 8}, {"RESETS", 9}, {"PHASES", 10}, {"PATROLS", 11},
    {"QUESTXP", 12}, {"QUESTREP", 13}, {"QUESTMONEY", 14},
    {"QUESTDISABLES", 15}, {"QUESTGIVERS", 16}, {"QUESTGIVERTEMPLATES", 17}, {"QUESTCONDITIONS", 18},
    {"QUESTMINLEVELS", 19}
}};

inline std::string EncodeCapabilityMask(CapabilityMask const& words)
{
    std::size_t count = words.size();
    while (count > 1 && !words[count - 1])
        --count;
    std::string result;
    constexpr char digits[] = "0123456789ABCDEF";
    for (std::size_t index = 0; index < count; ++index)
    {
        if (index)
            result += '.';
        for (int shift = 28; shift >= 0; shift -= 4)
            result += digits[(words[index] >> shift) & 15];
    }
    return result;
}

inline std::optional<std::string> EncodeCapabilities(std::string_view names)
{
    CapabilityMask words{};
    while (!names.empty())
    {
        auto const separator = names.find(',');
        auto const name = names.substr(0, separator);
        bool found = false;
        for (auto const& capability : WireCapabilities)
            if (capability.Name == name)
            {
                auto& word = words[capability.Bit / 32];
                std::uint32_t const bit = std::uint32_t{1} << (capability.Bit % 32);
                if (word & bit)
                    return std::nullopt;
                word |= bit;
                found = true;
                break;
            }
        if (!found)
            return std::nullopt;
        if (separator == std::string_view::npos)
            break;
        names.remove_prefix(separator + 1);
        if (names.empty())
            return std::nullopt;
    }
    return EncodeCapabilityMask(words);
}

inline std::optional<std::vector<std::string>> PackSnapshotRows(std::vector<std::string> const& rows)
{
    if (rows.size() > 4096)
        return std::nullopt;
    std::vector<std::string> parts;
    std::string part;
    for (auto const& row : rows)
    {
        if (row.empty() || row.size() > 150)
            return std::nullopt;
        if (!part.empty() && part.size() + row.size() + 1 > 150)
        {
            parts.push_back(std::move(part));
            part.clear();
        }
        if (!part.empty())
            part += ';';
        part += row;
    }
    if (!part.empty())
        parts.push_back(std::move(part));
    if (parts.size() > 1024)
        return std::nullopt;
    return parts;
}

struct SnapshotCatalog
{
    std::string Id = std::string(64, '0');
    std::size_t RowCount = 0;
    std::vector<std::string> Parts;
};

inline bool ValidCatalogId(std::string_view id)
{
    return id.size() == 64 && id.find_first_not_of("0123456789ABCDEF") == std::string_view::npos;
}

inline std::optional<SnapshotCatalog> BuildSnapshotCatalog(std::string id,
    std::vector<std::string> const& rows)
{
    auto parts = PackSnapshotRows(rows);
    if (!ValidCatalogId(id) || !parts)
        return std::nullopt;
    return SnapshotCatalog{std::move(id), rows.size(), std::move(*parts)};
}

inline std::optional<std::vector<std::string>> BuildSnapshotMessages(std::string const& token,
    std::uint64_t sequence, std::string_view names, std::vector<std::string> const& rows,
    SnapshotCatalog const& catalog = {}, bool reuseCatalog = false)
{
    auto const caps = EncodeCapabilities(names);
    constexpr char tokenCharacters[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    if (!caps || token.empty() || token.size() > 32
        || token.find_first_not_of(tokenCharacters) != std::string::npos
        || !sequence || sequence > 9007199254740991ULL
        || !ValidCatalogId(catalog.Id)
        || catalog.RowCount > 4096 || rows.size() > 4096 - catalog.RowCount)
        return std::nullopt;
    auto parts = PackSnapshotRows(rows);
    if (!parts)
        return std::nullopt;
    auto const sharedParts = reuseCatalog ? 0 : catalog.Parts.size();
    auto const partCount = sharedParts + parts->size();
    if (partCount > 1024)
        return std::nullopt;
    std::string const header = "~" + std::to_string(ProtocolVersion) + '~' + token + '~' + std::to_string(sequence);
    std::vector<std::string> messages;
    messages.push_back("BEGIN" + header + '~' + *caps + '~'
        + std::to_string(rows.size() + (reuseCatalog ? 0 : catalog.RowCount)) + '~' + std::to_string(partCount)
        + '~' + catalog.Id + '~' + (reuseCatalog ? "R" : std::to_string(catalog.RowCount)));
    for (std::size_t index = 0; index < partCount; ++index)
        messages.push_back("PART" + header + '~' + std::to_string(index + 1) + '~'
            + (index < sharedParts ? catalog.Parts[index] : (*parts)[index - sharedParts]));
    messages.push_back("END" + header);
    for (auto const& message : messages)
        if (message.size() > 240)
            return std::nullopt;
    return messages;
}
}

#endif
