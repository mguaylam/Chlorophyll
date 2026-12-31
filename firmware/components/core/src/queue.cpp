#include "core/queue.hpp"

#include "command_json.hpp"
#include "core/rules.hpp"

#include <algorithm>
#include <utility>

namespace chlorophyll {
namespace {

auto due_at(std::optional<WallTime> now) {
    return [now](const Command& command) {
        if (!now) return !command.not_before;
        return !command.not_before || *command.not_before <= *now || command.expires_at > *now + kHorizon;
    };
}

}  // namespace

CommandQueue::Added CommandQueue::add(Command command) {
    if (started_ == command || std::ranges::contains(waiting_, command) ||
        std::ranges::contains(finished_, command, &Finished::command)) {
        return Added::kKnown;
    }
    const auto planned = std::ranges::count_if(waiting_, [](const Command& c) { return c.not_before.has_value(); });
    if (waiting_.size() >= kCapacity || (command.not_before && static_cast<std::size_t>(planned) >= kMaxPlanned)) return Added::kFull;
    waiting_.push_back(std::move(command));
    return Added::kNew;
}

std::optional<Command> CommandQueue::start_next(std::optional<WallTime> now) {
    const auto next = std::ranges::find_if(waiting_, due_at(now));
    if (next == waiting_.end()) return std::nullopt;
    started_ = std::move(*next);
    waiting_.erase(next);
    return started_;
}

bool CommandQueue::has_due(std::optional<WallTime> now) const { return std::ranges::any_of(waiting_, due_at(now)); }

void CommandQueue::finish_started(std::string result) {
    if (!started_) return;
    if (finished_.size() == kRemembered) {
        const auto known = std::ranges::find_if(finished_, [](const Finished& f) { return f.result.empty(); });
        finished_.erase(known == finished_.end() ? finished_.begin() : known);
    }
    finished_.push_back({*std::exchange(started_, std::nullopt), std::move(result)});
}

void CommandQueue::delivered(std::string_view result) {
    const auto found = std::ranges::find(finished_, result, &Finished::result);
    if (found != finished_.end()) found->result.clear();
}

std::optional<WallTime> CommandQueue::next_planned() const {
    std::optional<WallTime> first;
    for (const Command& command : waiting_) {
        if (command.not_before && (!first || *command.not_before < *first)) first = command.not_before;
    }
    return first;
}

std::string CommandQueue::to_json() const {
    JsonDocument document;
    const auto waiting = document["waiting"].to<JsonArray>();
    for (const Command& command : waiting_) command_to_json(command, waiting.add<JsonObject>());
    if (started_) command_to_json(*started_, document["started"].to<JsonObject>());
    const auto finished = document["finished"].to<JsonArray>();
    for (const Finished& entry : finished_) {
        const auto json = finished.add<JsonObject>();
        command_to_json(entry.command, json);
        if (!entry.result.empty()) json["result"] = entry.result;
    }
    std::string text;
    serializeJson(document, text);
    return text;
}

CommandQueue CommandQueue::from_json(std::string_view json) {
    CommandQueue queue;
    JsonDocument document;
    if (deserializeJson(document, json)) return queue;
    for (const JsonObjectConst item : document["waiting"].as<JsonArrayConst>()) {
        auto command = command_from_json(item);
        if (command && queue.waiting_.size() < kCapacity) queue.waiting_.push_back(*std::move(command));
    }
    if (auto command = command_from_json(document["started"])) queue.started_ = *std::move(command);
    for (const JsonObjectConst item : document["finished"].as<JsonArrayConst>()) {
        auto command = command_from_json(item);
        if (command && queue.finished_.size() < kRemembered) {
            queue.finished_.push_back({*std::move(command), item["result"] | ""});
        }
    }
    return queue;
}

}  // namespace chlorophyll
