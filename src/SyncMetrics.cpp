#include "SyncMetrics.h"

#include <cctype>
#include <cstdio>
#include <ctime>

std::optional<std::string> extractJsonStringField(const std::string& json,
                                                  const std::string& field) {
    const std::string quotedKey = "\"" + field + "\"";
    const auto keyPos = json.find(quotedKey);
    if (keyPos == std::string::npos) return std::nullopt;

    const auto colonPos = json.find(':', keyPos + quotedKey.size());
    if (colonPos == std::string::npos) return std::nullopt;

    std::size_t i = colonPos + 1;
    while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) ++i;
    if (i >= json.size() || json[i] != '"') return std::nullopt;
    ++i;

    std::string value;
    while (i < json.size()) {
        const char c = json[i++];
        if (c == '\\') {
            if (i >= json.size()) return std::nullopt;
            const char escaped = json[i++];
            switch (escaped) {
                case '"': value.push_back('"'); break;
                case '\\': value.push_back('\\'); break;
                case '/': value.push_back('/'); break;
                case 'b': value.push_back('\b'); break;
                case 'f': value.push_back('\f'); break;
                case 'n': value.push_back('\n'); break;
                case 'r': value.push_back('\r'); break;
                case 't': value.push_back('\t'); break;
                default: value.push_back(escaped); break;
            }
        } else if (c == '"') {
            return value;
        } else {
            value.push_back(c);
        }
    }
    return std::nullopt;
}

bool parseSyncAcknowledgement(const std::string& responseBody,
                              const std::string& expectedChangeId,
                              SyncAck& out) {
    out = SyncAck{};

    const bool successTrue =
        responseBody.find("\"success\": true") != std::string::npos ||
        responseBody.find("\"success\":true") != std::string::npos;
    if (!successTrue) return false;

    const auto status = extractJsonStringField(responseBody, "status");
    const auto changeId = extractJsonStringField(responseBody, "change_id");
    const auto receipt = extractJsonStringField(responseBody, "server_received_at");
    if (!status || !changeId || !receipt) return false;
    if (*changeId != expectedChangeId) return false;
    if (*status != "SYNCED" && *status != "ALREADY_SYNCED") return false;

    out.success = true;
    out.status = *status;
    out.changeId = *changeId;
    out.serverReceivedAt = *receipt;
    return true;
}

std::optional<long long> utcTimestampToEpochMs(const std::string& utcTimestamp) {
    // Expected: YYYY-MM-DDTHH:MM:SS.mmmZ
    if (utcTimestamp.size() < 20 || utcTimestamp.back() != 'Z') return std::nullopt;

    std::tm tm{};
    int millis = 0;
    const char* data = utcTimestamp.c_str();

    if (std::sscanf(data, "%d-%d-%dT%d:%d:%d.%dZ",
                    &tm.tm_year, &tm.tm_mon, &tm.tm_mday,
                    &tm.tm_hour, &tm.tm_min, &tm.tm_sec, &millis) != 7) {
        if (std::sscanf(data, "%d-%d-%dT%d:%d:%dZ",
                        &tm.tm_year, &tm.tm_mon, &tm.tm_mday,
                        &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != 6) {
            return std::nullopt;
        }
        millis = 0;
    }

    tm.tm_year -= 1900;
    tm.tm_mon -= 1;
    tm.tm_isdst = 0;

#ifdef _WIN32
    const time_t seconds = _mkgmtime(&tm);
#else
    const time_t seconds = timegm(&tm);
#endif
    if (seconds == static_cast<time_t>(-1)) return std::nullopt;
    if (millis < 0 || millis > 999) return std::nullopt;
    return static_cast<long long>(seconds) * 1000LL + millis;
}

std::optional<long long> syncLatencyMs(const std::string& clientReconnectUtc,
                                       const std::string& dbReceiveUtc) {
    const auto reconnect = utcTimestampToEpochMs(clientReconnectUtc);
    const auto receive = utcTimestampToEpochMs(dbReceiveUtc);
    if (!reconnect || !receive) return std::nullopt;
    return *receive - *reconnect;
}

std::optional<long long> roundTripMs(const std::string& clientReconnectUtc,
                                     const std::string& clientAckUtc) {
    return syncLatencyMs(clientReconnectUtc, clientAckUtc);
}

bool meetsQa3Budget(long long latencyMs, long long budgetMs) {
    return latencyMs >= 0 && latencyMs <= budgetMs;
}
