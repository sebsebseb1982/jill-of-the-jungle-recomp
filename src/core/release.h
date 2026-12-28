#pragma once

#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace jill {

// The releases of the port on GitHub. Nothing is asked to, nor downloaded from, any other place.
inline constexpr const char* kLatestReleaseUrl = "https://api.github.com/repos/sebsebseb1982/jill-of-the-jungle-recomp/releases/latest";
inline constexpr const char* kReleasesPage = "https://github.com/sebsebseb1982/jill-of-the-jungle-recomp/releases";
inline constexpr const char* kReleaseDownloadPrefix = "https://github.com/sebsebseb1982/jill-of-the-jungle-recomp/releases/download/";

struct Version {
    int major = 0;
    int minor = 0;
    int patch = 0;

    auto operator<=>(const Version&) const = default;
    std::string text() const; // "0.3.0"
};

// "0.3.0" or "v0.3.0"; nothing for the builds that are not releases, such as "dev-15cd307".
std::optional<Version> parse_version(std::string_view text);

struct ReleaseAsset {
    std::string name;
    std::string url;
    std::uint64_t size = 0;
};

struct ReleaseInfo {
    Version version;
    std::string url; // its page, always below kReleasesPage
    std::vector<ReleaseAsset> assets;
};

// The answer of the GitHub API about one release; nothing without a valid version.
std::optional<ReleaseInfo> parse_release(std::string_view json);

} // namespace jill
