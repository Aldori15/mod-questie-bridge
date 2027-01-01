/*
 * Copyright (C) 2027 Questie contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef QUESTIE_BRIDGE_MIN_LEVELS_H
#define QUESTIE_BRIDGE_MIN_LEVELS_H

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace QuestieBridge
{
// Only IDs and serialized values survive an update. Never retain Quest pointers
// across .reload quest_template or share one character's hook results with another.
class QuestMinLevels
{
    using Clock = std::chrono::steady_clock;
    using Rows = std::vector<std::string>;

public:
    struct Context
    {
        std::uint32_t Level, Map, Zone;
        bool operator==(Context const&) const = default;
    };

    template <typename Lookup>
    bool Advance(Clock::time_point now, Clock::time_point deadline, Context context,
        std::vector<std::uint32_t> const& ids, Lookup const& lookup)
    {
        bool changed = false;
        if (_context != context)
        {
            changed = !_published.empty();
            *this = {};
            _context = context;
        }
        if (now < _nextScan)
            return changed;

        // Spread hook calls over subscriber visits. Publish only complete passes.
        for (unsigned step = 0; _cursor < ids.size(); ++step)
        {
            if (step == 512 || (step % 32 == 0 && Clock::now() >= deadline))
                return changed;
            auto const id = ids[_cursor++];
            auto const level = lookup(id);
            if (!level)
                continue;
            if (*level > 255 || ++_count > 32768)
                return Finish(now, {});
            if (_first && id == _last + 1 && *level == _level)
                _last = id;
            else
            {
                if (!Flush())
                    return Finish(now, {});
                _first = _last = id;
                _level = *level;
            }
        }

        if (!Flush())
            return Finish(now, {});
        _building.push_back("P:MIN_COUNT:" + std::to_string(_count));
        return Finish(now, std::move(_building)) || changed;
    }

    void Append(std::vector<std::string>& rows, std::string& caps, std::size_t reserved) const
    {
        if (_published.empty() || rows.size() + reserved + _published.size() > 4096)
            return;
        if (!caps.empty())
            caps += ',';
        caps += "QUESTMINLEVELS";
        rows.insert(rows.end(), _published.begin(), _published.end());
    }

private:
    bool Flush()
    {
        if (!_first)
            return true;
        std::string range = std::to_string(_first) + '-' + std::to_string(_last) + '=' + std::to_string(_level);
        if (_building.empty() || _building.back().size() + 1 + range.size() > 150)
        {
            if (_building.size() >= 256)
                return false;
            _building.push_back("L:" + range);
        }
        else
            _building.back() += ',' + range;
        return true;
    }

    bool Finish(Clock::time_point now, Rows rows)
    {
        bool const changed = rows != _published;
        _published = std::move(rows);
        _building.clear();
        _first = _count = 0;
        _cursor = 0;
        _nextScan = now + std::chrono::seconds(30);
        return changed;
    }

    Context _context{};
    Clock::time_point _nextScan{};
    std::size_t _cursor = 0;
    std::uint32_t _first = 0, _last = 0, _level = 0, _count = 0;
    Rows _published, _building;
};
}

#endif
