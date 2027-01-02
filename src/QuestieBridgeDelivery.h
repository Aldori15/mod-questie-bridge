/*
 * Copyright (C) 2026 Questie contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef QUESTIE_BRIDGE_DELIVERY_H
#define QUESTIE_BRIDGE_DELIVERY_H

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace QuestieBridge
{
// One deadline for the whole update, including lock acquisition and shared work.
// Offer an existing queue half the remaining time and messages before polling players.
// Unused allowance returns to the player pass and then to final delivery.
struct UpdateBudget
{
    using Clock = std::chrono::steady_clock;

    Clock::time_point Deadline;
    std::size_t Messages;

    static constexpr std::size_t DispatchBatch = 8;

    template <typename Dispatch>
    void ServeBacklog(Clock::time_point now, Dispatch&& dispatch)
    {
        if (now >= Deadline || Messages < 2)
            return;

        std::size_t const reserved = Messages / 2;
        std::size_t available = reserved;
        dispatch(available, now + (Deadline - now) / 2);
        Messages -= reserved - available;
    }
};

class SnapshotDelivery
{
public:
    using Clock = std::chrono::steady_clock;

    SnapshotDelivery(std::vector<std::string> messages, Clock::time_point now)
        : _messages(std::move(messages)), _created(now) { }

    bool Expired(Clock::time_point now) const { return now - _created >= std::chrono::seconds(4); }
    bool CanContinue(Clock::time_point now, std::string_view queuedCatalog, std::string_view currentCatalog) const
    {
        return !Expired(now) && queuedCatalog == currentCatalog;
    }
    bool Complete() const { return _next == _messages.size(); }
    std::size_t Remaining() const { return _messages.size() - _next; }

    // Only resolve the player once per pass, even for a large snapshot.
    template <typename Sender, typename Now>
    std::size_t DispatchUntil(std::size_t allowance, Clock::time_point deadline, Sender&& send, Now&& now)
    {
        std::size_t sent = 0;
        while (!Complete() && sent < allowance && now() < deadline)
            sent += Dispatch(std::min(allowance - sent, UpdateBudget::DispatchBatch), send);

        return sent;
    }

    template <typename Sender>
    std::size_t Dispatch(std::size_t allowance, Sender&& send)
    {
        std::size_t sent = 0;
        while (!Complete() && sent < allowance)
        {
            send(_messages[_next++]);
            ++sent;
        }
        return sent;
    }

private:
    std::vector<std::string> _messages;
    Clock::time_point _created;
    std::size_t _next = 0;
};
}

#endif
