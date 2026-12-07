// src/access_deliveries.h: the keystore.accounts.open deliveries waiting for the person.
// nix build .#checks.<system>.access-deliveries
#include "access_deliveries.h"

#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

using Handles = std::vector<std::string>;
constexpr std::int64_t kBackstop = AccessDeliveries::kBackstopMs;

int main()
{
    {
        // intents_module drops an accepted delivery at its backstop without telling the provider:
        // the entry goes then too, so the request can be asked for again.
        AccessDeliveries d;
        d.add("sma_1", "dispatch-1", 0);
        CHECK(d.expire(kBackstop - 1).empty());
        CHECK(d.contains("sma_1"));
        const auto gone = d.expire(kBackstop);
        CHECK(gone == Handles{ "dispatch-1" });
        CHECK(!d.contains("sma_1"));
        d.add("sma_1", "dispatch-2", kBackstop);
        CHECK(d.take("sma_1") == "dispatch-2");
    }
    {
        // One delivery per request: a second for it is not kept, and each is answered once.
        AccessDeliveries d;
        d.add("sma_1", "first", 0);
        d.add("sma_1", "second", 1);
        CHECK(d.take("sma_1") == "first");
        CHECK(d.take("sma_1").empty());
        CHECK(d.empty());
    }
    {
        // In the order they came, the first the next to show; expiry takes only the old.
        AccessDeliveries d;
        d.add("a", "1", 0);
        d.add("b", "2", 5);
        d.add("c", "3", 10);
        CHECK(d.handles() == (Handles{ "a", "b", "c" }));
        CHECK(d.take("b") == "2");
        CHECK(d.handles() == (Handles{ "a", "c" }));
        CHECK(d.expire(kBackstop + 5) == Handles{ "1" });
        CHECK(d.handles() == Handles{ "c" });
    }
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
