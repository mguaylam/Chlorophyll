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
    static constexpr std::size_t kRemembered = 8;

    struct Finished {
        Command command;
        std::string result;  // last message about it, empty once the broker has it
    };

    enum class Added { kNew, kKnown, kFull };

    // kKnown: already waiting, or just finished. QoS 1 may deliver a command twice.
    Added add(Command command);

    // Marks the first command to handle now as started: its time has come, or it is too far ahead and
    // has to be refused. A planned command does not hold back the ones after it, and waits while the
    // time is unknown. To be called only when none is started.
    std::optional<Command> start_next(std::optional<WallTime> now);
    bool has_due(std::optional<WallTime> now) const;

    // After a restart, this one was interrupted: it must not run again, or a command that causes the
    // restart would do so forever.
    const std::optional<Command>& started() const { return started_; }

    // Ends the started command, and keeps its result until delivered().
    void finish_started(std::string result);
    void delivered(std::string_view result);
    const std::vector<Finished>& finished() const { return finished_; }  // the last ones, oldest first

    std::optional<WallTime> next_planned() const;
    bool empty() const { return waiting_.empty(); }
    std::size_t size() const { return waiting_.size(); }

    std::string to_json() const;
    static CommandQueue from_json(std::string_view json);  // skips what it cannot read

private:
    std::vector<Command> waiting_;
    std::optional<Command> started_;
    std::vector<Finished> finished_;
};

}  // namespace chlorophyll
