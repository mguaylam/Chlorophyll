#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace chlorophyll {

// A value kept in memory that nobody clears at start: it survives deep sleep and crashes, but holds noise
// after the 12 V was disconnected, or if a crash came in the middle of a change. The seal tells the two apart.
template <typename T>
class Sealed {
    static_assert(std::is_trivially_copyable_v<T>);

public:
    // To be called first at each start. False: the content was lost, and is now T{}.
    bool open() {
        if (seal_ == seal_of_value()) return true;
        clear();
        return false;
    }

    void clear() {
        value_ = T{};
        seal();
    }

    // To be called after each change.
    void seal() { seal_ = seal_of_value(); }

    T& value() { return value_; }

private:
    // FNV-1a. The size takes part, but a new layout of the same size would pass: an update must clear it.
    std::uint32_t seal_of_value() const {
        unsigned char bytes[sizeof(T)];
        std::memcpy(bytes, &value_, sizeof(T));
        std::uint32_t hash = 2166136261u ^ static_cast<std::uint32_t>(sizeof(T));
        for (const unsigned char byte : bytes) hash = (hash ^ byte) * 16777619u;
        return hash;
    }

    T value_;
    std::uint32_t seal_;
};

}  // namespace chlorophyll
