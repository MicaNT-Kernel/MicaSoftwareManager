#include <micamgr/package.hpp>
#include <sstream>
#include <charconv>
#include <limits>
#include <cctype>

namespace micamgr {

int PackageHelper::compareVersions(std::string_view v1, std::string_view v2) {
    size_t i = 0, j = 0;
    constexpr uint64_t kMaxBeforeMul = (std::numeric_limits<uint64_t>::max() - 9ULL) / 10ULL;

    // Skip optional leading 'v' / 'V'
    if (!v1.empty() && (v1[0] == 'v' || v1[0] == 'V')) ++i;
    if (!v2.empty() && (v2[0] == 'v' || v2[0] == 'V')) ++j;

    while (i < v1.size() || j < v2.size()) {
        uint64_t n1 = 0, n2 = 0;
        bool hasDigits1 = false, hasDigits2 = false;
        while (i < v1.size() && v1[i] >= '0' && v1[i] <= '9') {
            hasDigits1 = true;
            uint64_t digit = static_cast<uint64_t>(v1[i] - '0');
            n1 = (n1 <= kMaxBeforeMul) ? (n1 * 10ULL + digit) : std::numeric_limits<uint64_t>::max();
            ++i;
        }
        while (j < v2.size() && v2[j] >= '0' && v2[j] <= '9') {
            hasDigits2 = true;
            uint64_t digit = static_cast<uint64_t>(v2[j] - '0');
            n2 = (n2 <= kMaxBeforeMul) ? (n2 * 10ULL + digit) : std::numeric_limits<uint64_t>::max();
            ++j;
        }
        if (hasDigits1 || hasDigits2) {
            if (n1 < n2) return -1;
            if (n1 > n2) return 1;
        }

        // Advance past any separator or non-digit token deterministically (no infinite loop on e.g. "1.0-rc1")
        auto isSep = [](char c) { return c == '.' || c == '-' || c == '+' || c == '_'; };
        if (i < v1.size() && isSep(v1[i])) {
            ++i;
        }
        if (j < v2.size() && isSep(v2[j])) {
            ++j;
        }

        // Compare any non-digit, non-separator suffix segment lexicographically (case-insensitive)
        size_t s1 = i;
        while (i < v1.size() && !(v1[i] >= '0' && v1[i] <= '9') && !isSep(v1[i])) ++i;
        size_t s2 = j;
        while (j < v2.size() && !(v2[j] >= '0' && v2[j] <= '9') && !isSep(v2[j])) ++j;

        std::string_view tok1 = v1.substr(s1, i - s1);
        std::string_view tok2 = v2.substr(s2, j - s2);
        if (!tok1.empty() || !tok2.empty()) {
            // Release (empty suffix) sorts after pre-release suffix (e.g. 1.0.0 > 1.0.0-rc1)
            if (tok1.empty() && !tok2.empty()) return 1;
            if (!tok1.empty() && tok2.empty()) return -1;
            size_t minLen = std::min(tok1.size(), tok2.size());
            for (size_t k = 0; k < minLen; ++k) {
                unsigned char c1 = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(tok1[k])));
                unsigned char c2 = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(tok2[k])));
                if (c1 < c2) return -1;
                if (c1 > c2) return 1;
            }
            if (tok1.size() < tok2.size()) return -1;
            if (tok1.size() > tok2.size()) return 1;
        }
    }
    return 0;
}

static std::string escapeJson(std::string_view str) {
    std::string out;
    out.reserve(str.size() + 8);
    for (char c : str) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

static std::string unescapeJson(std::string_view str) {
    std::string out;
    out.reserve(str.size());
    for (size_t i = 0; i < str.size(); ++i) {
        if (str[i] == '\\' && i + 1 < str.size()) {
            char next = str[++i];
            if (next == '"') out.push_back('"');
            else if (next == '\\') out.push_back('\\');
            else if (next == 'n') out.push_back('\n');
            else if (next == 'r') out.push_back('\r');
            else if (next == 't') out.push_back('\t');
            else if (next == '/') out.push_back('/');
            else out.push_back(next);
        } else {
            out.push_back(str[i]);
        }
    }
    return out;
}

static size_t findJsonStringEnd(std::string_view json, size_t openQuotePos) {
    bool escaped = false;
    for (size_t i = openQuotePos + 1; i < json.size(); ++i) {
        if (escaped) {
            escaped = false;
        } else if (json[i] == '\\') {
            escaped = true;
        } else if (json[i] == '"') {
            return i;
        }
    }
    return std::string_view::npos;
}

static std::string extractField(std::string_view json, std::string_view field) {
    std::string needle = "\"" + std::string(field) + "\"";
    size_t searchPos = 0;
    while (searchPos < json.size()) {
        auto pos = json.find(needle, searchPos);
        if (pos == std::string_view::npos) return {};
        size_t afterKey = json.find_first_not_of(" \t\r\n", pos + needle.size());
        if (afterKey == std::string_view::npos || json[afterKey] != ':') {
            searchPos = pos + needle.size();
            continue;
        }
        size_t valPos = json.find_first_not_of(" \t\r\n", afterKey + 1);
        if (valPos == std::string_view::npos) return {};

        if (json[valPos] == '"') {
            auto end = findJsonStringEnd(json, valPos);
            if (end == std::string_view::npos) return {};
            return unescapeJson(json.substr(valPos + 1, end - valPos - 1));
        } else {
            auto end = json.find_first_of(",}\r\n \t]", valPos);
            if (end == std::string_view::npos) end = json.size();
            return std::string(json.substr(valPos, end - valPos));
        }
    }
    return {};
}

std::string PackageHelper::toJson(const PackageManifest& pkg) {
    std::ostringstream ss;
    ss << "    {\n";
    ss << "      \"id\": \"" << escapeJson(pkg.id) << "\",\n";
    ss << "      \"name\": \"" << escapeJson(pkg.name) << "\",\n";
    ss << "      \"version\": \"" << escapeJson(pkg.version) << "\",\n";
    ss << "      \"installed_version\": \"" << escapeJson(pkg.installedVersion) << "\",\n";
    ss << "      \"vendor\": \"" << escapeJson(pkg.vendor) << "\",\n";
    ss << "      \"license\": \"" << escapeJson(pkg.license) << "\",\n";
    ss << "      \"homepage\": \"" << escapeJson(pkg.homepage) << "\",\n";
    ss << "      \"download_url\": \"" << escapeJson(pkg.downloadUrl) << "\",\n";
    ss << "      \"sha256\": \"" << escapeJson(pkg.sha256) << "\",\n";
    ss << "      \"architecture\": \"" << escapeJson(pkg.architecture) << "\",\n";
    ss << "      \"category\": \"" << pkg.categoryToString() << "\",\n";
    ss << "      \"source\": \"" << pkg.sourceToString() << "\",\n";
    ss << "      \"description\": \"" << escapeJson(pkg.description) << "\",\n";
    ss << "      \"icon_glyph\": \"" << escapeJson(pkg.iconGlyph) << "\",\n";
    ss << "      \"icon_id\": \"" << escapeJson(pkg.iconId) << "\",\n";
    ss << "      \"is_pinned\": " << (pkg.isPinned ? "true" : "false") << ",\n";
    ss << "      \"state\": " << static_cast<int>(pkg.state) << "\n";
    ss << "    }";
    return ss.str();
}

std::optional<PackageManifest> PackageHelper::fromJson(std::string_view json) {
    PackageManifest pkg;
    pkg.id = extractField(json, "id");
    if (pkg.id.empty()) return std::nullopt;

    pkg.name = extractField(json, "name");
    pkg.version = extractField(json, "version");
    pkg.installedVersion = extractField(json, "installed_version");
    pkg.vendor = extractField(json, "vendor");
    pkg.license = extractField(json, "license");
    pkg.homepage = extractField(json, "homepage");
    pkg.downloadUrl = extractField(json, "download_url");
    pkg.sha256 = extractField(json, "sha256");
    pkg.architecture = extractField(json, "architecture");
    pkg.description = extractField(json, "description");
    pkg.iconGlyph = extractField(json, "icon_glyph");
    pkg.iconId = extractField(json, "icon_id");

    std::string pinStr = extractField(json, "is_pinned");
    if (pinStr == "true" || pinStr == "1") {
        pkg.isPinned = true;
    }

    std::string catStr = extractField(json, "category");
    if (catStr == "Featured") pkg.category = PackageCategory::Featured;
    else if (catStr == "Productivity") pkg.category = PackageCategory::Productivity;
    else if (catStr == "Developer") pkg.category = PackageCategory::Developer;
    else if (catStr == "Media") pkg.category = PackageCategory::Media;
    else if (catStr == "Utilities") pkg.category = PackageCategory::Utilities;
    else if (catStr == "Games") pkg.category = PackageCategory::Games;
    else if (catStr == "Android & WSA") pkg.category = PackageCategory::AndroidWsa;
    else if (catStr == "System & Runtime") pkg.category = PackageCategory::System;
    else pkg.category = PackageCategory::Utilities;

    std::string srcStr = extractField(json, "source");
    if (srcStr == "WinGet") pkg.source = PackageSource::WinGet;
    else if (srcStr.find("Android") != std::string::npos) pkg.source = PackageSource::AospWsa;
    else if (srcStr.find("MicaNT") != std::string::npos) pkg.source = PackageSource::MicaNative;
    else if (srcStr == "Portable") pkg.source = PackageSource::PortableZip;
    else pkg.source = PackageSource::Unknown;

    std::string stateStr = extractField(json, "state");
    if (!stateStr.empty()) {
        try {
            int rawState = std::stoi(stateStr);
            if (rawState >= static_cast<int>(InstallState::NotInstalled) &&
                rawState <= static_cast<int>(InstallState::Error)) {
                pkg.state = static_cast<InstallState>(rawState);
            }
        } catch (...) {}
    }

    return pkg;
}

std::string PackageHelper::toManifestListJson(const std::vector<PackageManifest>& packages) {
    std::ostringstream ss;
    ss << "{\n";
    ss << "  \"hub\": \"Mica Software Manager\",\n";
    ss << "  \"version\": \"1.0.0\",\n";
    ss << "  \"count\": " << packages.size() << ",\n";
    ss << "  \"packages\": [\n";
    for (size_t i = 0; i < packages.size(); ++i) {
        ss << toJson(packages[i]);
        if (i + 1 < packages.size()) ss << ",";
        ss << "\n";
    }
    ss << "  ]\n";
    ss << "}\n";
    return ss.str();
}

std::vector<PackageManifest> PackageHelper::fromManifestListJson(std::string_view json) {
    std::vector<PackageManifest> list;
    auto pos = json.find("\"packages\"");
    if (pos == std::string_view::npos) return list;
    pos = json.find('[', pos);
    if (pos == std::string_view::npos) return list;
    ++pos;

    bool inString = false;
    bool escaped = false;
    int braceDepth = 0;
    size_t objStart = std::string_view::npos;

    for (size_t i = pos; i < json.size(); ++i) {
        char c = json[i];
        if (inString) {
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                inString = false;
            }
            continue;
        }

        if (c == '"') {
            inString = true;
        } else if (c == ']' && braceDepth == 0) {
            break;
        } else if (c == '{') {
            if (braceDepth == 0) {
                objStart = i;
            }
            ++braceDepth;
        } else if (c == '}') {
            if (braceDepth > 0) {
                --braceDepth;
                if (braceDepth == 0 && objStart != std::string_view::npos) {
                    std::string_view block = json.substr(objStart, i - objStart + 1);
                    auto optPkg = fromJson(block);
                    if (optPkg) {
                        list.push_back(std::move(*optPkg));
                    }
                    objStart = std::string_view::npos;
                }
            }
        }
    }
    return list;
}

std::string PackageHelper::toBundleJson(const OfflineBundle& bundle) {
    std::ostringstream ss;
    ss << "{\n";
    ss << "  \"bundle_name\": \"" << escapeJson(bundle.name) << "\",\n";
    ss << "  \"version\": \"" << escapeJson(bundle.version) << "\",\n";
    ss << "  \"created_date\": \"" << escapeJson(bundle.createdDate) << "\",\n";
    ss << "  \"target_os\": \"" << escapeJson(bundle.targetOs) << "\",\n";
    ss << "  \"count\": " << bundle.packages.size() << ",\n";
    ss << "  \"packages\": [\n";
    for (size_t i = 0; i < bundle.packages.size(); ++i) {
        ss << toJson(bundle.packages[i]);
        if (i + 1 < bundle.packages.size()) ss << ",";
        ss << "\n";
    }
    ss << "  ]\n";
    ss << "}\n";
    return ss.str();
}

std::optional<OfflineBundle> PackageHelper::fromBundleJson(std::string_view json) {
    OfflineBundle bundle;
    bundle.name = extractField(json, "bundle_name");
    bundle.version = extractField(json, "version");
    bundle.createdDate = extractField(json, "created_date");
    bundle.targetOs = extractField(json, "target_os");
    bundle.packages = fromManifestListJson(json);
    return bundle;
}

} // namespace micamgr
