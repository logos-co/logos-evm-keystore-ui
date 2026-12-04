#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The keystore.accounts.open deliveries waiting for the person, by the signer manager's handle:
// at most one per request, in the order they came. The one on screen is among them until it is
// answered; the rest wait their turn behind it.
//
// intents_module drops an accepted delivery at its backstop, or when the asker withdraws it,
// without telling the provider. An entry ends at that backstop too, so the request can be asked
// for again. Plain C++, so tests/unit can run it without a host.
class AccessDeliveries
{
public:
    // intents_module's backstop for an accepted delivery (IntentBroker's backstopMs).
    static constexpr std::int64_t kBackstopMs = 10 * 60 * 1000;

    // Drops what intents_module has dropped by `nowMs`; their dispatches, which nobody reads.
    std::vector<std::string> expire(std::int64_t nowMs)
    {
        std::vector<std::string> gone;
        for (auto it = m_entries.begin(); it != m_entries.end();) {
            if (nowMs - it->since >= kBackstopMs) {
                gone.push_back(it->dispatch);
                it = m_entries.erase(it);
            } else {
                ++it;
            }
        }
        return gone;
    }

    bool contains(const std::string &handle) const { return find(handle) != m_entries.end(); }

    void add(const std::string &handle, const std::string &dispatch, std::int64_t nowMs)
    {
        if (!contains(handle))
            m_entries.push_back(Entry{ handle, dispatch, nowMs });
    }

    // The dispatch waiting on `handle`, no longer waiting; empty when none is.
    std::string take(const std::string &handle)
    {
        const auto it = find(handle);
        if (it == m_entries.end())
            return {};
        std::string dispatch = it->dispatch;
        m_entries.erase(it);
        return dispatch;
    }

    // Every handle waiting, oldest first: the next to show is the first.
    std::vector<std::string> handles() const
    {
        std::vector<std::string> out;
        for (const Entry &e : m_entries)
            out.push_back(e.handle);
        return out;
    }

    bool empty() const { return m_entries.empty(); }

private:
    struct Entry {
        std::string handle;
        std::string dispatch;
        std::int64_t since;
    };
    std::vector<Entry>::const_iterator find(const std::string &handle) const
    {
        for (auto it = m_entries.begin(); it != m_entries.end(); ++it)
            if (it->handle == handle)
                return it;
        return m_entries.end();
    }
    std::vector<Entry>::iterator find(const std::string &handle)
    {
        for (auto it = m_entries.begin(); it != m_entries.end(); ++it)
            if (it->handle == handle)
                return it;
        return m_entries.end();
    }

    std::vector<Entry> m_entries;
};
