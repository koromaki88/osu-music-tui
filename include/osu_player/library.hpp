#pragma once

#include "osu_player/track.hpp"

#include <cstddef>
#include <span>
#include <optional>
#include <string_view>
#include <vector>

namespace osu_player {

class Library {
public:
    explicit Library(std::vector<Track> tracks = {});

    [[nodiscard]] const std::vector<Track>& tracks() const noexcept;
    [[nodiscard]] std::vector<std::size_t> search(std::string_view query) const;
    // Preserve the supplied scope order; inspect only those tracks. Stale
    // out-of-range indices are omitted, as in the browser's previous filtering.
    [[nodiscard]] std::vector<std::size_t> search(std::string_view query, std::span<const std::size_t> scope) const;
    // Group matching nonempty audio hashes OR complete normalized artist/title
    // pairs (original or display fields), transitively within this scope. Keep
    // first entries in scope order, preferring the current track when present.
    [[nodiscard]] std::vector<std::size_t> unique_tracks(std::span<const std::size_t> scope,
        std::optional<std::size_t> preferred = {}) const;

private:
    std::vector<Track> tracks_;
};

}  // namespace osu_player
