#pragma once

#include <filesystem>

namespace jill {

// The file of the running program, or nothing if the system does not tell. To be read at startup: once
// an update has renamed the file, Linux gives the new name.
std::filesystem::path current_executable();

// Starts the program again with the same arguments. On Windows, the caller then has to end; elsewhere,
// the call only returns if it failed.
bool relaunch(const std::filesystem::path& executable, int argc, char** argv);

} // namespace jill
