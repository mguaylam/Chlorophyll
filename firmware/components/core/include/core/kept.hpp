#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <type_traits>

namespace chlorophyll {

// A value in memory that nobody clears at start: it survives deep sleep and crashes, but holds noise after the
// 12 V was disconnected. Two copies, written in turn: a crash in the middle of a change leaves the other one.
template <typename T>
class Kept {
    static_assert(std::is_trivially_copyable_v<T>);

public:
    // owner: a number of the firmware version. Another version cannot read the value: its layout may have changed.
    // The last value stored, or nothing if the 12 V was disconnected.
    std::optional<T> load(std::uint32_t owner = 0) const {
        const Copy* last = nullptr;
        for (const Copy& copy : copies_) {
            if (copy.seal != seal_of(copy, owner)) continue;
            if (!last || static_cast<std::int32_t>(copy.turn - last->turn) > 0) last = &copy;
        }
        return last ? std::optional(last->value) : std::nullopt;
    }

    void store(const T& value, std::uint32_t owner = 0) {
        const bool first_is_last = copies_[0].seal == seal_of(copies_[0], owner) &&
                                   (copies_[1].seal != seal_of(copies_[1], owner) ||
                                    static_cast<std::int32_t>(copies_[0].turn - copies_[1].turn) > 0);
        const Copy& last = copies_[first_is_last ? 0 : 1];
        Copy& copy = copies_[first_is_last ? 1 : 0];
        copy.seal = ~copy.seal;  // not valid while it changes
        copy.turn = last.turn + 1;
        copy.value = value;
        copy.seal = seal_of(copy, owner);
    }

private:
    struct Copy {
        T value;
        std::uint32_t turn;
        std::uint32_t seal;
    };

    // FNV-1a
    static std::uint32_t seal_of(const Copy& copy, std::uint32_t owner) {
        unsigned char bytes[sizeof(T) + sizeof(copy.turn)];
        std::memcpy(bytes, &copy.value, sizeof(T));
        std::memcpy(bytes + sizeof(T), &copy.turn, sizeof(copy.turn));
        std::uint32_t hash = 2166136261u ^ static_cast<std::uint32_t>(sizeof(T)) ^ owner;
        for (const unsigned char byte : bytes) hash = (hash ^ byte) * 16777619u;
        return hash;
    }

    std::array<Copy, 2> copies_;
};

}  // namespace chlorophyll
