#include "NoteChange.h"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <random>
#include <sstream>

std::string utcTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const auto time = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &time);
#else
    gmtime_r(&time, &tm);
#endif
    const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()).count() % 1000;
    std::ostringstream out;
    out << std::put_time(&tm, "%Y-%m-%dT%H:%M:%S")
        << '.' << std::setw(3) << std::setfill('0') << millis << 'Z';
    return out.str();
}

static std::string makeId() {
    static thread_local std::mt19937_64 rng(std::random_device{}());
    std::uniform_int_distribution<unsigned long long> dist;
    std::ostringstream out;
    out << std::hex << dist(rng) << dist(rng);
    return out.str();
}

NoteChange NoteChange::create(const std::string& noteId, const std::string& content) {
    const auto now = utcTimestamp();
    return {makeId(), noteId, content, now, now, "PENDING"};
}
