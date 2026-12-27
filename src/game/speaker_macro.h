#pragma once

#include "audio/device.h"
#include "core/exe_image.h"

#include <cstddef>
#include <span>
#include <vector>

namespace jill {

// Expands a PC speaker program of the VCL file, as soundadd and sampadd did: a list of (note,
// duration) pairs, each played plainly or through one of the 40 frequency shapes of the executable.
std::vector<SpeakerStep> expand_speaker_macro(const ExeImage& exe, std::span<const std::byte> macro);

} // namespace jill
