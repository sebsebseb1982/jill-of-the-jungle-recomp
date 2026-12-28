#include "core/update_checker.h"

#include <mutex>
#include <utility>

namespace jill {

struct UpdateChecker::Shared {
    std::mutex mutex;
    State state = State::kIdle;
    std::optional<ReleaseInfo> release;
};

UpdateChecker::UpdateChecker(Fetch fetch, std::string_view current_version)
    : fetch_(std::move(fetch)), version_(parse_version(current_version)), shared_(std::make_shared<Shared>()) {}

UpdateChecker::~UpdateChecker() {
    if (!thread_.joinable()) {
        return;
    }
    if (state() == State::kChecking) {
        thread_.detach();
    } else {
        thread_.join();
    }
}

void UpdateChecker::start() {
    {
        const std::lock_guard lock(shared_->mutex);
        if (!supported() || shared_->state == State::kChecking) {
            return;
        }
        shared_->state = State::kChecking;
        shared_->release.reset();
    }
    if (thread_.joinable()) {
        thread_.join();
    }
    thread_ = std::thread([shared = shared_, fetch = fetch_, version = *version_] {
        const auto answer = fetch(kLatestReleaseUrl);
        auto latest = answer ? parse_release(*answer) : std::nullopt;
        const std::lock_guard lock(shared->mutex);
        if (!latest) {
            shared->state = State::kFailed;
        } else if (latest->version > version) {
            shared->state = State::kAvailable;
            shared->release = std::move(latest);
        } else {
            shared->state = State::kUpToDate;
        }
    });
}

UpdateChecker::State UpdateChecker::state() const {
    const std::lock_guard lock(shared_->mutex);
    return shared_->state;
}

std::optional<ReleaseInfo> UpdateChecker::release() const {
    const std::lock_guard lock(shared_->mutex);
    return shared_->release;
}

} // namespace jill
