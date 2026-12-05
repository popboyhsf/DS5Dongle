#include "web_cache.h"
#include <shlobj.h>
#include <wininet.h>
#include <wincrypt.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>

namespace fs = std::filesystem;
namespace {
constexpr size_t max_bytes = 4 * 1024 * 1024;
const std::vector<WebAsset> assets = {
#include "upstream_assets.inc"
};
std::mutex cache_mutex;
std::map<std::string, std::string> ready;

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

using InternetHandle = std::unique_ptr<void, decltype(&InternetCloseHandle)>;
bool fetch(const WebAsset& asset, const fs::path& dest, std::string& bytes) {
    InternetHandle client(InternetOpenW(L"DS5DongleBattery/1.0", INTERNET_OPEN_TYPE_PRECONFIG,
                                       nullptr, nullptr, 0), InternetCloseHandle);
    if (!client) return false;
    DWORD timeout = 12000;
    for (DWORD option : {INTERNET_OPTION_CONNECT_TIMEOUT, INTERNET_OPTION_RECEIVE_TIMEOUT})
        InternetSetOptionW(client.get(), option, &timeout, sizeof(timeout));
    std::string url = std::string("https://ds5-0.8.awalol.eu.org") + asset.path;
    InternetHandle request(InternetOpenUrlA(client.get(), url.c_str(), nullptr, 0,
        INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_COOKIES | INTERNET_FLAG_NO_AUTH, 0), InternetCloseHandle);
    DWORD status = 0, size = sizeof(status);
    if (!request || !HttpQueryInfoW(request.get(), HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER,
                                    &status, &size, nullptr) || status != 200) return false;
    bytes.clear();
    std::array<char, 16384> buffer;
    for (;;) {
        DWORD count = 0;
        if (!InternetReadFile(request.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &count)) return false;
        if (!count) break;
        if (bytes.size() + count > max_bytes) return false;
        bytes.append(buffer.data(), count);
    }
    if (!verified(bytes, asset.sha256)) return false;
    std::error_code ec;
    fs::create_directories(dest.parent_path(), ec);
    if (ec) return false;
    auto temp = dest;
    temp += L".download";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), bytes.size());
    out.close();
    return out && MoveFileExW(temp.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
}

const std::vector<WebAsset>& upstream_assets() { return assets; }

bool cached_web_content(const WebAsset& asset, std::string& content) {
    std::lock_guard<std::mutex> guard(cache_mutex);
    if (ready.empty()) {
        const auto dir = cache_dir();
        if (dir.empty()) return false;
        std::map<std::string, std::string> pending;
        for (const auto& item : assets) {
            const auto dest = dir / (item.path + 1);
            auto& bytes = pending[item.path];
            if (!read_cached(item, dest, bytes) && !fetch(item, dest, bytes)) return false;
        }
        ready.swap(pending);
    }
    content = ready.at(asset.path);
    return true;
}

HICON cached_web_icon() {
    const auto dir = cache_dir();
    if (dir.empty()) return nullptr;
    for (const auto& item : assets) {
        if (std::string_view(item.path) != "/pwa-192x192.png") continue;
        std::string png;
        if (!read_cached(item, dir / (item.path + 1), png)) break;
        return CreateIconFromResourceEx(reinterpret_cast<PBYTE>(png.data()), static_cast<DWORD>(png.size()),
            TRUE, 0x00030000, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    }
    return nullptr;
}
