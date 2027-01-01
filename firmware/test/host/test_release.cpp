#include "core/page.hpp"
#include "core/release.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

TEST_CASE("the tag of the latest release") {
    CHECK(release_tag("https://github.com/a/b/releases/tag/v1.2.3") == "v1.2.3");
    CHECK_FALSE(release_tag("https://github.com/a/b/releases"));  // none yet
    CHECK_FALSE(release_tag("https://github.com/a/b/releases/tag/hardware-2"));
    CHECK_FALSE(release_tag("https://github.com/a/b/releases/tag/v1.2"));
    CHECK_FALSE(release_tag("https://github.com/a/b/releases/tag/v1.2.3/../../x"));
    CHECK_FALSE(release_tag("https://github.com/a/b/releases/tag/v1.2.99999999999"));
    CHECK_FALSE(release_tag("https://github.com/a/b/releases/tag/"));
    CHECK_FALSE(release_tag(""));
}

TEST_CASE("only a newer release is offered") {
    CHECK(newer_release("v1.2.3", "v1.2.2"));
    CHECK(newer_release("v1.10.0", "v1.9.9"));
    CHECK(newer_release("v2.0.0", "v1.9.9-4-gabcdef0-dirty"));
    CHECK_FALSE(newer_release("v1.2.3", "v1.2.3"));
    CHECK_FALSE(newer_release("v1.2.3", "v1.2.3-4-gabcdef0"));  // built after it
    CHECK_FALSE(newer_release("v1.2.3", "v1.3.0"));
    CHECK(newer_release("v1.2.3", "abcdef0"));
    CHECK_FALSE(newer_release("nonsense", "abcdef0"));
}

TEST_CASE("the page sees the release") {
    PageStatus status{.version = "1"};
    status.release = {.step = ReleaseStatus::Step::kInstalling, .tag = "v1.2.3", .percent = 40};
    CHECK(to_json(status).contains(R"("release":{"step":"installing","tag":"v1.2.3","percent":40,"error":""})"));
}
