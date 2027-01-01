#include "core/release.hpp"

#include <array>
#include <charconv>

namespace chlorophyll {
namespace {

using Version = std::array<unsigned, 3>;

// Reads "v1.2.3" and gives what follows it in `rest`.
std::optional<Version> read_version(std::string_view text, std::string_view& rest) {
    if (!text.starts_with('v')) return std::nullopt;
    text.remove_prefix(1);
    Version version{};
    for (std::size_t i = 0; i < version.size(); ++i) {
        if (i > 0) {
            if (!text.starts_with('.')) return std::nullopt;
            text.remove_prefix(1);
        }
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), version[i]);
        if (error != std::errc{}) return std::nullopt;
        text.remove_prefix(end - text.data());
    }
    rest = text;
    return version;
}

}  // namespace

std::optional<std::string> release_tag(std::string_view address) {
    constexpr std::string_view kBefore = "/releases/tag/";
    const auto at = address.find(kBefore);
    if (at == address.npos) return std::nullopt;
    const std::string_view tag = address.substr(at + kBefore.size());
    std::string_view rest;
    if (!read_version(tag, rest) || !rest.empty()) return std::nullopt;
    return std::string(tag);
}

bool newer_release(std::string_view tag, std::string_view running) {
    std::string_view rest;
    const auto offered = read_version(tag, rest);
    if (!offered) return false;
    const auto current = read_version(running, rest);
    return !current || *offered > *current;
}

std::string_view name_of(ReleaseStatus::Step step) {
    using Step = ReleaseStatus::Step;
    switch (step) {
        case Step::kIdle: return "idle";
        case Step::kLooking: return "looking";
        case Step::kUpToDate: return "up_to_date";
        case Step::kFound: return "found";
        case Step::kInstalling: return "installing";
        case Step::kInstalled: return "installed";
        case Step::kFailed: return "failed";
    }
    return "";
}

}  // namespace chlorophyll
