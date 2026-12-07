#pragma once

#include <optional>
#include <string>

// Pure helpers for SLICE-3 latency measurement (QA-3).
// Kept free of network/database dependencies so tests can cover them directly.

struct SyncAck {
    bool success = false;
    std::string status;
    std::string changeId;
    std::string serverReceivedAt;
};

// Extracts a JSON string field value for a top-level key such as "status".
// Returns empty optional when the key is missing or malformed.
std::optional<std::string> extractJsonStringField(const std::string& json,
                                                  const std::string& field);

// Parses a successful INT-3 sync acknowledgement body.
// Accepts SYNCED and ALREADY_SYNCED responses that include server_received_at.
bool parseSyncAcknowledgement(const std::string& responseBody,
                              const std::string& expectedChangeId,
                              SyncAck& out);

// Parses UTC timestamps like 2026-01-01T10:15:00.000Z into Unix epoch milliseconds.
std::optional<long long> utcTimestampToEpochMs(const std::string& utcTimestamp);

// Latency = DB_Receive_Time - Client_Reconnect_Time (may be negative if clocks drift).
std::optional<long long> syncLatencyMs(const std::string& clientReconnectUtc,
                                       const std::string& dbReceiveUtc);

// Round-trip cross-check = Client_Ack_Time - Client_Reconnect_Time.
std::optional<long long> roundTripMs(const std::string& clientReconnectUtc,
                                     const std::string& clientAckUtc);

bool meetsQa3Budget(long long latencyMs, long long budgetMs = 10000);
