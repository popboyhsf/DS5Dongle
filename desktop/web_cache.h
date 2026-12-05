#pragma once
#include <windows.h>
#include <string>
#include <vector>

struct WebAsset {
    const char* path;
    const char* sha256;
    const char* mime;
};

const std::vector<WebAsset>& upstream_assets();
bool cached_web_content(const WebAsset& asset, std::string& content);
HICON cached_web_icon();
