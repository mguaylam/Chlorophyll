#pragma once

#include "core/release.hpp"

#include <atomic>
#include <mutex>

namespace chlorophyll {

// Updates from the releases of the project on GitHub, through the Wi-Fi network in use. Only when the owner asks. Each
// request runs in a task of its own, so the page can follow it.
class ReleaseUpdate {
public:
    // False: already at work, or nothing found to install.
    bool look();
    bool install();

    ReleaseStatus status();
    bool working() const { return working_; }
    bool installing() const { return installing_; }
    bool installed() const { return installed_; }  // at the next start

private:
    bool start(void (ReleaseUpdate::*work)());
    void look_now();
    void install_now();
    void set(ReleaseStatus::Step step, std::string_view error = "");

    std::mutex mutex_;
    ReleaseStatus status_;
    void (ReleaseUpdate::*work_)() = nullptr;
    std::atomic<bool> working_ = false;
    std::atomic<bool> installing_ = false;
    std::atomic<bool> installed_ = false;
};

}  // namespace chlorophyll
