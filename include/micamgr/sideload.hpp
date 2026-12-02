#ifndef MICAMGR_SIDELOAD_HPP
#define MICAMGR_SIDELOAD_HPP

#include <micamgr/types.hpp>
#include <cstdint>
#include <span>
#include <string>
#include <filesystem>

namespace micamgr {

struct PeHeaderInfo {
    bool valid{false};
    bool isPe32Plus{false};
    uint16_t machine{0};
    uint16_t sectionCount{0};
    uint32_t peOffset{0};
    std::string architecture{"unknown"};
    std::string errorMessage{};
};

class SideloadInspector {
public:
    /// Computes the SHA-256 hash of a file on disk.
    static std::string computeSha256(const std::filesystem::path& filePath);

    /// Strictly validates PE32 / PE32+ DOS, NT/COFF, Optional, and Section Table headers against wraparound, OOB, and overlaps.
    static PeHeaderInfo parsePeHeaders(std::span<const uint8_t> image, uint64_t totalFileSize = 0);

    /// Inspects and classifies a local installer file (.exe, .msix, .apk, .zip).
    static SideloadInspectResult inspectFile(const std::filesystem::path& filePath);

    /// Executes the sideload installation for an inspected file.
    static bool executeSideload(const std::filesystem::path& filePath, const SideloadInspectResult& inspection, std::string& outLog);
};

} // namespace micamgr

#endif // MICAMGR_SIDELOAD_HPP
