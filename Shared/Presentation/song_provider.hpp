#pragma once

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Independent song provider contract. Only content explicitly supplied by the
// church can be loaded by this offline implementation. No network transport.
namespace songs {
struct Metadata {
    std::string id, title, author, publisher, copyrightYear, songNumber;
};
struct Song {
    Metadata metadata;
    std::string lyrics; // User-supplied text, not fetched from an online service.
};
class Provider {
public:
    virtual ~Provider() = default;
    virtual std::vector<Metadata> search(std::string_view query) const = 0;
    virtual Song load(std::string_view id) const = 0;
};
inline std::string fold(std::string_view value) {
    std::string result(value);
    for (auto& c : result) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return result;
}
inline bool blank(std::string_view value) {
    return std::all_of(value.begin(), value.end(), [](unsigned char c) { return std::isspace(c); });
}
class LocalProvider final : public Provider {
    std::vector<Song> entries_;
public:
    // Caller must confirm the church is entitled to store and reproduce the text.
    void add(Song song, bool permissionConfirmed) {
        if (!permissionConfirmed) throw std::invalid_argument("Song import permission not confirmed");
        const auto& m = song.metadata;
        if (blank(m.id) || blank(m.title) || blank(song.lyrics))
            throw std::invalid_argument("Song requires ID, title and lyric text");
        if (!m.songNumber.empty() && !std::all_of(m.songNumber.begin(), m.songNumber.end(),
                [](char c) { return c >= '0' && c <= '9'; }))
            throw std::invalid_argument("Song number must contain digits only");
        if (std::any_of(entries_.begin(), entries_.end(), [&](const Song& s) { return s.metadata.id == m.id; }))
            throw std::invalid_argument("Duplicate local song ID");
        entries_.push_back(std::move(song));
    }
    std::vector<Metadata> search(std::string_view query) const override {
        const auto q = fold(query);
        std::vector<Metadata> matches;
        for (const auto& s : entries_) {
            const auto& m = s.metadata;
            if (q.empty() || fold(m.title).find(q) != std::string::npos ||
                fold(m.author).find(q) != std::string::npos || m.songNumber == query)
                matches.push_back(m);
        }
        return matches;
    }
    Song load(std::string_view id) const override {
        for (const auto& s : entries_) if (s.metadata.id == id) return s;
        throw std::out_of_range("Local song not found");
    }
};
} // namespace songs
