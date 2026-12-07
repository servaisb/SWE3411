#include "SyncMetrics.h"

#include <cstdlib>
#include <iostream>
#include <string>

int main() {
    int failed = 0;

    const auto latency = syncLatencyMs(
        "2026-01-01T10:00:00.000Z",
        "2026-01-01T10:00:02.500Z");
    if (!latency || *latency != 2500) {
        std::cerr << "latency fail\n";
        ++failed;
    }

    SyncAck ack;
    const std::string body =
        "{\"success\":true,\"status\":\"SYNCED\","
        "\"change_id\":\"chg-1\","
        "\"server_received_at\":\"2026-01-01T10:00:01.000Z\"}";
    if (!parseSyncAcknowledgement(body, "chg-1", ack) ||
        ack.serverReceivedAt != "2026-01-01T10:00:01.000Z") {
        std::cerr << "parse fail\n";
        ++failed;
    }

    if (!meetsQa3Budget(10000) || meetsQa3Budget(10001) || meetsQa3Budget(-1)) {
        std::cerr << "budget fail\n";
        ++failed;
    }

    std::cout << (failed ? "SMOKE FAIL\n" : "SMOKE PASS\n");
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
