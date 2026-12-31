#include "core/queue.hpp"

#include "command_json.hpp"

#include <algorithm>
#include <utility>

namespace chlorophyll {
namespace {

auto due_at(WallTime now) {
    return [now](const Command& command) { return !command.not_before || *command.not_before <= now; };
}

std::optional<Command> take(std::vector<Command>& commands, auto matches) {
    const auto found = std::ranges::find_if(commands, matches);
    if (found == commands.end()) return std::nullopt;
    Command command = std::move(*found);
    commands.erase(found);
    return command;
}

void write(JsonArray array, const std::vector<Command>& commands) {
    for (const Command& command : commands) command_to_json(command, array.add<JsonObject>());
}

std::vector<Command> read(JsonArrayConst array, std::size_t limit) {
    std::vector<Command> commands;
    for (const JsonObjectConst item : array) {
        if (auto command = command_from_json(item); command && commands.size() < limit) {
            commands.push_back(*std::move(command));
        }
    }
    return commands;
}

}  // namespace

CommandQueue::Added CommandQueue::add(Command command) {
    if (started_ == command || std::ranges::contains(waiting_, command) || std::ranges::contains(finished_, command)) {
        return Added::kKnown;
    }
    const auto planned = std::ranges::count_if(waiting_, [](const Command& c) { return c.not_before.has_value(); });
    if (waiting_.size() >= kCapacity || (command.not_before && static_cast<std::size_t>(planned) >= kMaxPlanned)) return Added::kFull;
    waiting_.push_back(std::move(command));
    return Added::kNew;
}

std::optional<Command> CommandQueue::start_next(WallTime now) {
    started_ = take(waiting_, due_at(now));
    return started_;
}

std::optional<Command> CommandQueue::take_started() {
    if (!started_) return std::nullopt;
    if (finished_.size() == kRemembered) finished_.erase(finished_.begin());
    finished_.push_back(*started_);
    return std::exchange(started_, std::nullopt);
}

std::optional<Command> CommandQueue::take_beyond(WallTime limit) {
    return take(waiting_, [limit](const Command& command) { return command.expires_at > limit; });
}

bool CommandQueue::has_due(WallTime now) const { return std::ranges::any_of(waiting_, due_at(now)); }

std::optional<WallTime> CommandQueue::next_planned() const {
    std::optional<WallTime> first;
    for (const Command& command : waiting_) {
        if (command.not_before && (!first || *command.not_before < *first)) first = command.not_before;
    }
    return first;
}

std::string CommandQueue::to_json() const {
    JsonDocument document;
    write(document["waiting"].to<JsonArray>(), waiting_);
    if (started_) command_to_json(*started_, document["started"].to<JsonObject>());
    write(document["finished"].to<JsonArray>(), finished_);
    std::string text;
    serializeJson(document, text);
    return text;
}

CommandQueue CommandQueue::from_json(std::string_view json) {
    CommandQueue queue;
    JsonDocument document;
    if (deserializeJson(document, json)) return queue;
    queue.waiting_ = read(document["waiting"], kCapacity);
    if (auto command = command_from_json(document["started"])) queue.started_ = *std::move(command);
    queue.finished_ = read(document["finished"], kRemembered);
    return queue;
}

}  // namespace chlorophyll
