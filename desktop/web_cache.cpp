#include "web_cache.h"
#include <shlobj.h>
#include <wincrypt.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>

namespace fs = std::filesystem;
namespace {
constexpr size_t max_bytes = 4 * 1024 * 1024;
const std::vector<WebAsset> assets = {
#include "upstream_assets.inc"
};
std::mutex cache_mutex;
std::map<std::string, std::string> ready;

fs::path bundled_dir() {
    std::wstring filename(32768, L'\0');
    const DWORD count = GetModuleFileNameW(nullptr, filename.data(), static_cast<DWORD>(filename.size()));
    if (count == 0 || count >= filename.size()) return {};
    filename.resize(count);
    return fs::path(filename).parent_path() / L"web-0.8";
}

fs::path cache_dir() {
    PWSTR local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) return {};
    fs::path dir(local);
    CoTaskMemFree(local);
    return dir / "DS5DongleBattery" / "web-0.8";
}

bool verified(const std::string& content, const char* expected) {
    BYTE digest[32];
    DWORD size = sizeof(digest);
    if (!CryptHashCertificate2(L"SHA256", 0, nullptr,
        reinterpret_cast<const BYTE*>(content.data()), static_cast<DWORD>(content.size()),
        digest, &size) || size != sizeof(digest)) return false;
    constexpr char hex[] = "0123456789ABCDEF";
    for (size_t i = 0; i < size; ++i)
        if (expected[i * 2] != hex[digest[i] >> 4] || expected[i * 2 + 1] != hex[digest[i] & 15]) return false;
    return true;
}

bool read_cached(const WebAsset& asset, const fs::path& file, std::string& bytes) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const std::streamoff size = in.tellg();
    if (size <= 0 || size > static_cast<std::streamoff>(max_bytes)) return false;
    bytes.resize(static_cast<size_t>(size));
    in.seekg(0);
    return in.read(bytes.data(), size) && verified(bytes, asset.sha256);
}

}

const std::vector<WebAsset>& upstream_assets() { return assets; }

bool cached_web_content(const WebAsset& asset, std::string& content) {
    std::lock_guard<std::mutex> guard(cache_mutex);
    if (ready.empty()) {
        auto dir = bundled_dir();
        std::error_code ec;
        if (!fs::exists(dir, ec) && !ec) dir = cache_dir();
        if (dir.empty()) return false;
        std::map<std::string, std::string> pending;
        for (const auto& item : assets) {
            const auto dest = dir / (item.path + 1);
            auto& bytes = pending[item.path];
            if (!read_cached(item, dest, bytes)) return false;
        }
        ready.swap(pending);
    }
    content = ready.at(asset.path);
    return true;
}
