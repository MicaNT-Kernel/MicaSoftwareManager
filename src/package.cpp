#include <micamgr/package.hpp>
#include <algorithm>
#include <sstream>
#include <charconv>
#include <limits>
#include <cctype>

namespace micamgr {

namespace {

bool isAsciiAlphaNum(unsigned char c) noexcept {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

int compareSegmentStream(std::string_view v1, std::string_view v2) {
    size_t i = 0, j = 0;
    constexpr uint64_t kMaxBeforeMul = (std::numeric_limits<uint64_t>::max() - 9ULL) / 10ULL;
    auto isSep = [](char c) { return c == '.' || c == '-' || c == '_'; };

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

        if (i < v1.size() && isSep(v1[i])) ++i;
        if (j < v2.size() && isSep(v2[j])) ++j;

        size_t s1 = i;
        while (i < v1.size() && !(v1[i] >= '0' && v1[i] <= '9') && !isSep(v1[i])) ++i;
        size_t s2 = j;
        while (j < v2.size() && !(v2[j] >= '0' && v2[j] <= '9') && !isSep(v2[j])) ++j;

        std::string_view tok1 = v1.substr(s1, i - s1);
        std::string_view tok2 = v2.substr(s2, j - s2);
        if (!tok1.empty() || !tok2.empty()) {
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

void appendUtf8CodePoint(std::string& out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out += "\xEF\xBF\xBD";
    }
}

int hexNibble(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

bool isValidJsonObjectEnvelope(std::string_view json) {
    auto isWs = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    size_t start = 0;
    while (start < json.size() && isWs(json[start])) ++start;
    size_t end = json.size();
    while (end > start && isWs(json[end - 1])) --end;
    if (end - start < 2 || json[start] != '{' || json[end - 1] != '}') {
        return false;
    }

    int braceDepth = 0;
    int bracketDepth = 0;
    bool inString = false;
    bool escaped = false;
    bool rootClosed = false;

    for (size_t i = start; i < end; ++i) {
        char c = json[i];
        if (rootClosed) return false;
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
        } else if (c == '{') {
            ++braceDepth;
        } else if (c == '}') {
            if (braceDepth <= 0) return false;
            --braceDepth;
            if (braceDepth == 0 && bracketDepth == 0) rootClosed = true;
        } else if (c == '[') {
            ++bracketDepth;
        } else if (c == ']') {
            if (bracketDepth <= 0) return false;
            --bracketDepth;
        }
    }
    return !inString && !escaped && braceDepth == 0 && bracketDepth == 0 && rootClosed;
}

} // namespace

bool PackageHelper::isValidPackageId(std::string_view id) noexcept {
    if (id.empty() || id.size() > 128) return false;
    if (id.front() == '.' || id.front() == '-' || id.back() == '.') return false;
    if (id.find("..") != std::string_view::npos) return false;
    for (unsigned char c : id) {
        if (!isAsciiAlphaNum(c) && c != '.' && c != '-' && c != '_' && c != '+') {
            return false;
        }
    }
    return true;
}

int PackageHelper::compareVersions(std::string_view v1, std::string_view v2) {
    // Strip optional leading 'v' / 'V' only when followed by a digit
    if (v1.size() >= 2 && (v1[0] == 'v' || v1[0] == 'V') && v1[1] >= '0' && v1[1] <= '9') {
        v1.remove_prefix(1);
    }
    if (v2.size() >= 2 && (v2[0] == 'v' || v2[0] == 'V') && v2[1] >= '0' && v2[1] <= '9') {
        v2.remove_prefix(1);
    }

    // SemVer 2.0 Section 10: ignore +build metadata for precedence
    if (auto p = v1.find('+'); p != std::string_view::npos) v1 = v1.substr(0, p);
    if (auto p = v2.find('+'); p != std::string_view::npos) v2 = v2.substr(0, p);

    // Split core and optional -prerelease
    std::string_view core1 = v1, pre1;
    if (auto d = v1.find('-'); d != std::string_view::npos) {
        core1 = v1.substr(0, d);
        pre1 = v1.substr(d + 1);
    }
    std::string_view core2 = v2, pre2;
    if (auto d = v2.find('-'); d != std::string_view::npos) {
        core2 = v2.substr(0, d);
        pre2 = v2.substr(d + 1);
    }

    const int coreCmp = compareSegmentStream(core1, core2);
    if (coreCmp != 0) return coreCmp;

    if (pre1.empty() && pre2.empty()) return 0;
    if (pre1.empty() && !pre2.empty()) return 1;  // Release > pre-release
    if (!pre1.empty() && pre2.empty()) return -1; // Pre-release < release
    return compareSegmentStream(pre1, pre2);
}

static std::string escapeJson(std::string_view str) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(str.size() + 8);
    for (unsigned char c : str) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20u) {
                    out += "\\u00";
                    out.push_back(kHex[(c >> 4) & 0xFu]);
                    out.push_back(kHex[c & 0xFu]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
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
            else if (next == 'b') out.push_back('\b');
            else if (next == 'f') out.push_back('\f');
            else if (next == 'n') out.push_back('\n');
            else if (next == 'r') out.push_back('\r');
            else if (next == 't') out.push_back('\t');
            else if (next == '/') out.push_back('/');
            else if (next == 'u' && i + 4 < str.size()) {
                int h0 = hexNibble(str[i + 1]);
                int h1 = hexNibble(str[i + 2]);
                int h2 = hexNibble(str[i + 3]);
                int h3 = hexNibble(str[i + 4]);
                if (h0 >= 0 && h1 >= 0 && h2 >= 0 && h3 >= 0) {
                    uint32_t cp = (static_cast<uint32_t>(h0) << 12) |
                                  (static_cast<uint32_t>(h1) << 8) |
                                  (static_cast<uint32_t>(h2) << 4) |
                                  static_cast<uint32_t>(h3);
                    appendUtf8CodePoint(out, cp);
                    i += 4;
                } else {
                    out.push_back('u');
                }
            } else {
                out.push_back(next);
            }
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

// Depth-aware, string-aware top-level JSON object field extractor (immune to field spoofing inside string values or nested objects)
static std::string extractField(std::string_view json, std::string_view field) {
    auto isWs = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    size_t i = 0;
    while (i < json.size() && isWs(json[i])) ++i;
    if (i >= json.size() || json[i] != '{') return {};

    int braceDepth = 0;
    int bracketDepth = 0;
    for (; i < json.size(); ++i) {
        char c = json[i];
        if (c == '{') {
            ++braceDepth;
            continue;
        }
        if (c == '}') {
            if (braceDepth > 0) --braceDepth;
            if (braceDepth == 0) break;
            continue;
        }
        if (c == '[') {
            ++bracketDepth;
            continue;
        }
        if (c == ']') {
            if (bracketDepth > 0) --bracketDepth;
            continue;
        }
        if (c != '"') continue;

        const size_t strEnd = findJsonStringEnd(json, i);
        if (strEnd == std::string_view::npos) return {};

        if (braceDepth == 1 && bracketDepth == 0) {
            size_t afterKey = strEnd + 1;
            while (afterKey < json.size() && isWs(json[afterKey])) ++afterKey;
            if (afterKey < json.size() && json[afterKey] == ':') {
                const std::string key = unescapeJson(json.substr(i + 1, strEnd - i - 1));
                size_t valPos = afterKey + 1;
                while (valPos < json.size() && isWs(json[valPos])) ++valPos;
                if (valPos >= json.size()) return {};

                if (key == field) {
                    if (json[valPos] == '"') {
                        const size_t valEnd = findJsonStringEnd(json, valPos);
                        if (valEnd == std::string_view::npos) return {};
                        return unescapeJson(json.substr(valPos + 1, valEnd - valPos - 1));
                    }
                    auto end = json.find_first_of(",}\r\n \t]", valPos);
                    if (end == std::string_view::npos) end = json.size();
                    return std::string(json.substr(valPos, end - valPos));
                }
                // Advance past the key token; if value is a string, skip it too so its contents are never inspected as keys
                if (json[valPos] == '"') {
                    const size_t valEnd = findJsonStringEnd(json, valPos);
                    if (valEnd == std::string_view::npos) return {};
                    i = valEnd;
                    continue;
                }
            }
        }
        i = strEnd;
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
    if (!isValidJsonObjectEnvelope(json)) return std::nullopt;

    PackageManifest pkg;
    pkg.id = extractField(json, "id");
    if (!isValidPackageId(pkg.id)) return std::nullopt;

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
        int rawState = 0;
        const char* begin = stateStr.data();
        const char* end = begin + stateStr.size();
        auto [ptr, ec] = std::from_chars(begin, end, rawState);
        if (ec == std::errc{} && ptr == end &&
            rawState >= static_cast<int>(InstallState::NotInstalled) &&
            rawState <= static_cast<int>(InstallState::Error)) {
            pkg.state = static_cast<InstallState>(rawState);
        }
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
    auto isWs = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };

    // Locate top-level "packages" key safely (ignoring strings and nested objects)
    size_t pos = std::string_view::npos;
    {
        int depth = 0;
        int bracket = 0;
        for (size_t i = 0; i < json.size(); ++i) {
            char c = json[i];
            if (c == '{') { ++depth; continue; }
            if (c == '}') { if (depth > 0) --depth; continue; }
            if (c == '[') { ++bracket; continue; }
            if (c == ']') { if (bracket > 0) --bracket; continue; }
            if (c != '"') continue;
            const size_t strEnd = findJsonStringEnd(json, i);
            if (strEnd == std::string_view::npos) return list;
            if (depth == 1 && bracket == 0) {
                size_t after = strEnd + 1;
                while (after < json.size() && isWs(json[after])) ++after;
                if (after < json.size() && json[after] == ':') {
                    if (unescapeJson(json.substr(i + 1, strEnd - i - 1)) == "packages") {
                        size_t arrPos = after + 1;
                        while (arrPos < json.size() && isWs(json[arrPos])) ++arrPos;
                        if (arrPos < json.size() && json[arrPos] == '[') {
                            pos = arrPos + 1;
                            break;
                        }
                        return list;
                    }
                }
            }
            i = strEnd;
        }
    }
    if (pos == std::string_view::npos) return list;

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
    if (!isValidJsonObjectEnvelope(json)) return std::nullopt;
    OfflineBundle bundle;
    bundle.name = extractField(json, "bundle_name");
    bundle.version = extractField(json, "version");
    bundle.createdDate = extractField(json, "created_date");
    bundle.targetOs = extractField(json, "target_os");
    bundle.packages = fromManifestListJson(json);
    if (bundle.name.empty() && bundle.packages.empty()) {
        return std::nullopt;
    }
    return bundle;
}

} // namespace micamgr
