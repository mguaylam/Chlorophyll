#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace chlorophyll {

// GitHub answers the address of the latest release with the one of its tag: ".../releases/tag/v1.2.3". Nothing if there
// is no release, or if it is not one of the firmware.
std::optional<std::string> release_tag(std::string_view address);

// Whether the release is worth an update. Running: as git describes it, "v1.2.3", "v1.2.3-4-gabcdef0" for a build made
// after it, or only "abcdef0", which is older than any release.
bool newer_release(std::string_view tag, std::string_view running);

// What the configuration page shows of it.
struct ReleaseStatus {
    enum class Step { kIdle, kLooking, kUpToDate, kFound, kInstalling, kInstalled, kFailed };
    Step step = Step::kIdle;
    std::string tag{};
    int percent = 0;
    std::string_view error = "";
};

std::string_view name_of(ReleaseStatus::Step step);

}  // namespace chlorophyll
