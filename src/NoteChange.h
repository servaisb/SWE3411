#pragma once

#include <string>

struct NoteChange {
    std::string changeId;
    std::string noteId;
    std::string content;
    std::string createdAt;
    std::string updatedAt;
    std::string status;

    static NoteChange create(const std::string& noteId, const std::string& content);
};

std::string utcTimestamp();
