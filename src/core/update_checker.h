#pragma once

#include "core/release.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

namespace jill {

// Asks GitHub, in a thread of its own, whether a newer release exists. Never started without the
// consent of the player.
class UpdateChecker {
public:
    using Fetch = std::function<std::optional<std::string>(const std::string& url)>; // the body, or nothing on failure
    enum class State { kIdle, kChecking, kUpToDate, kAvailable, kFailed };

    // Fetch may still be running after the end of the checker, which does not wait for a slow network.
    UpdateChecker(Fetch fetch, std::string_view current_version);
    ~UpdateChecker();
    UpdateChecker(const UpdateChecker&) = delete;
    UpdateChecker& operator=(const UpdateChecker&) = delete;

    bool supported() const noexcept { return version_.has_value(); } // only a release looks for updates
    void start(); // does nothing while it is already checking
    State state() const;
    std::optional<ReleaseInfo> release() const; // the newer one, if there is one

private:
    struct Shared;

    Fetch fetch_;
    std::optional<Version> version_;
    std::shared_ptr<Shared> shared_;
    std::thread thread_;
};

} // namespace jill
