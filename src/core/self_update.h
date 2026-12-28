#pragma once

#include "core/archive.h"
#include "core/release.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

namespace jill {

// Installs a newer release over the running program.
//
// A release holds one archive per system, "jill-of-the-jungle-X.Y.Z-windows-x64.zip" or
// "...-linux-x64.tar.gz", with a folder of the same name inside, and SHA256SUMS (see ci.yml and
// release.yml). That of the handhelds, "...-portmaster-aarch64.zip", has the layout of PortMaster:
// the launcher is beside the folder, belongs elsewhere on the console and is not installed. In a
// thread of its own:
//   1. the archive is downloaded to <install>/.update/ and compared with its SHA-256;
//   2. its files, except data/ and conf/ which belong to the player, are unpacked there;
//   3. each one replaces the installed file, renamed "<name>.old": Windows can rename a running
//      program, not overwrite it. Any failure puts everything back;
//   4. the ".old" files are listed in <install>/.update-backup.txt, for clean_after_update to delete
//      them once the new version runs.
// The checksum comes from the same place as the archive: it reveals a broken download, not a release
// that was tampered with.

inline constexpr const char* kChecksumsAsset = "SHA256SUMS";

// The end of the name of the archive made for this system; null where there is none.
const char* platform_archive_suffix();
ArchiveFormat archive_format_of(std::string_view archive_name);

std::optional<ReleaseAsset> pick_archive(const ReleaseInfo& release, std::string_view suffix);
std::optional<ReleaseAsset> pick_checksums(const ReleaseInfo& release);
bool is_trusted_download_url(std::string_view url);

// What sums, written by sha256sum, gives for a file, in lower case.
std::optional<std::string> checksum_of(std::string_view sums, std::string_view name);

// Where a file of the archive goes, relative to the installation; nothing for what is not installed:
// data/, conf/, files beside the folder, hidden files and any path that could lead elsewhere.
std::optional<std::string> install_path(std::string_view archive_path);

bool install_dir_writable(const std::filesystem::path& install_dir);

// Removes what an update left. Returns how many files are still in use.
int clean_after_update(const std::filesystem::path& install_dir);

enum class UpdatePhase { kIdle, kDownloading, kInstalling, kDone, kFailed };
enum class UpdateFailure { kNone, kNoPackage, kDownload, kChecksum, kInstall };

struct UpdateStatus {
    UpdatePhase phase = UpdatePhase::kIdle;
    std::uint64_t done = 0; // bytes, while downloading
    std::uint64_t total = 0;
    UpdateFailure failure = UpdateFailure::kNone;
    std::string detail; // for the log
};

// The network, given by the platform (platform/http_get.h).
struct UpdateHooks {
    std::function<std::optional<std::string>(const std::string& url)> fetch;
    // progress gets the bytes written so far, and returns false to stop.
    std::function<bool(const std::string& url, const std::filesystem::path& file, std::uint64_t expected_size,
                       const std::function<bool(std::uint64_t)>& progress)>
        download;
};

class SelfUpdater {
public:
    // exe_name is the running program, which the one of the archive replaces even if it was renamed.
    SelfUpdater(UpdateHooks hooks, std::filesystem::path install_dir, std::string exe_name, std::string suffix);
    ~SelfUpdater(); // gives up a download, but lets an installation end
    SelfUpdater(const SelfUpdater&) = delete;
    SelfUpdater& operator=(const SelfUpdater&) = delete;

    bool can_install(const ReleaseInfo& release) const;
    // Does nothing while running or once done; can be called again after a failure.
    void start(const ReleaseInfo& release, bool synchronous = false); // synchronous: without a thread, for tests
    void cancel(); // only stops a download
    UpdateStatus status() const;

private:
    struct State;
    static void run(const std::shared_ptr<State>& state, const UpdateHooks& hooks, const std::filesystem::path& install_dir,
                    const std::string& exe_name, const std::string& suffix, const ReleaseInfo& release);

    UpdateHooks hooks_;
    std::filesystem::path install_dir_;
    std::string exe_name_;
    std::string suffix_;
    std::shared_ptr<State> state_;
    std::thread thread_;
};

} // namespace jill
