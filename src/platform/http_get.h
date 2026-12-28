#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace jill {

// HTTPS with what the system provides: WinHTTP on Windows, elsewhere libcurl, loaded when first needed
// so that the game neither links nor ships it. Without it, every request fails. Both calls block.

// The body of a successful answer; nothing on any failure, or over 1 MB.
std::optional<std::string> http_get(const std::string& url, int timeout_ms = 8000);

// For larger files. progress gets the bytes written so far, and returns false to stop. On any failure,
// including a size other than expected_size when that is not 0, the file is removed.
bool http_download(const std::string& url, const std::filesystem::path& file, std::uint64_t expected_size,
                   const std::function<bool(std::uint64_t)>& progress, int timeout_ms = 15000);

} // namespace jill
