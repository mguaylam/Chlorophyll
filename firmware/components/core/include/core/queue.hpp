#pragma once

#include "core/command.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chlorophyll {

// Commands received and not finished, in the order received. The caller saves to_json() before it
// acknowledges a command to the broker, so that a restart loses nothing.
class CommandQueue {
public:
    static constexpr std::size_t kCapacity = 8;
    static constexpr std::size_t kMaxPlanned = 5;  // always leaves room for immediate commands
    static constexpr std::size_t kRemembered = 4;

    enum class Added { kNew, kKnown, kFull };

    // kKnown: already waiting, or just finished. QoS 1 may deliver a command twice.
    Added add(Command command);

    // Marks the first command whose time has come as started. A planned command does not hold back the
    // ones after it. To be called only when none is started.
    std::optional<Command> start_next(WallTime now);

    // Removes the started command. After a restart, it is one that was interrupted: it must not run
    // again, or a command that causes the restart would do so forever.
    std::optional<Command> take_started();

    // Removes a command that lasts beyond `limit`.
    std::optional<Command> take_beyond(WallTime limit);

    bool has_due(WallTime now) const;
    std::optional<WallTime> next_planned() const;
    bool empty() const { return waiting_.empty(); }
    std::size_t size() const { return waiting_.size(); }

    std::string to_json() const;
    static CommandQueue from_json(std::string_view json);  // skips what it cannot read

private:
    std::vector<Command> waiting_;
    std::optional<Command> started_;
    std::vector<Command> finished_;  // the last ones, oldest first
};

}  // namespace chlorophyll
