#pragma once

#include <cstddef>
#include <string>

namespace campuswall::image {

inline constexpr std::size_t kMaxImageBytes = 5 * 1024 * 1024;

/** Detect supported image type from the actual file content (magic bytes). */
std::string detectImageMime(const std::string& data);

std::string extensionForMime(const std::string& mime);

std::string randomHex(std::size_t bytes);

/** Build a random object key in the form YYYY/MM/<32 hex>.<ext>. */
std::string makeStorageKey(const std::string& extension);

}  // namespace campuswall::image
