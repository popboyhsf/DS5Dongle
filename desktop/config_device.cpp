#include "config_device.h"
#include <hidsdi.h>
#include <algorithm>
#include <cstring>

namespace {
void require(bool ok, const wchar_t* action) {
    if (!ok) throw ConfigError(std::wstring(action) + L"失败（Windows " +
                               std::to_wstring(GetLastError()) + L"）。请检查连接并重新读取。");
}
}

size_t area_size(Area area) {
    switch (area) {
    case Area::general: return 24;
    case Area::remaps: return 28;
    case Area::shortcuts: return 63;
    }
    throw ConfigError(L"未知设置区域。");
}

Bytes default_settings(Area area) {
    Bytes bytes(area_size(area), 0);
    if (area == Area::general) {
        bytes = {5,0,0,128,63,100,100,2,30,0,1,48,2,0,0,0,0,0,0,0,255,0,0,0};
    } else if (area == Area::remaps) {
        for (BYTE i = 0; i < bytes.size(); ++i) bytes[i] = i;
    } else {
        for (size_t i = 0; i < bytes.size(); i += 7) bytes[i] = bytes[i+1] = 255;
    }
    return bytes;
}

void ConfigDevice::close() {
    if (connected()) CloseHandle(handle);
    handle = INVALID_HANDLE_VALUE;
}

std::wstring ConfigDevice::connect() {
    close();
    Controller finder;
    auto path = finder.find_path();
    if (path.empty()) throw ConfigError(L"未找到已连接的 DS5Dongle。请连接手柄后点击读取。");
    handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                         nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    require(connected(), L"打开适配器");
    PHIDP_PREPARSED_DATA desc{};
    require(HidD_GetPreparsedData(handle, &desc), L"读取 HID 描述");
    HIDP_CAPS caps{};
    auto code = HidP_GetCaps(desc, &caps);
    HidD_FreePreparsedData(desc);
    if (code != HIDP_STATUS_SUCCESS || caps.FeatureReportByteLength < 64)
        throw ConfigError(L"HID 配置报告长度不兼容。");
    feature_size = caps.FeatureReportByteLength;
    auto ver = read(0xf8, 63);
    auto end = std::find(ver.begin(), ver.end(), 0);
    std::wstring version(ver.begin(), end);
    if (version != L"v0.8.0" && version != L"0.8.0")
        throw ConfigError(L"当前固件 " + version + L"。此配置界面适用于 v0.8.0。");
    return (path.find(L"0df2") != std::wstring::npos || path.find(L"0DF2") != std::wstring::npos
            ? L"DualSense Edge" : L"DualSense") + std::wstring(L"   ·   ") + version;
}

Bytes ConfigDevice::read(BYTE id, size_t length) {
    Bytes packet(feature_size);
    if (length + 1 > packet.size()) throw ConfigError(L"配置报告长度错误。");
    packet[0] = id;
    require(HidD_GetFeature(handle, packet.data(), feature_size), L"读取配置报告");
    if (packet[0] != id) throw ConfigError(L"适配器返回了错误的报告编号。");
    return {packet.begin() + 1, packet.begin() + 1 + length};
}

void ConfigDevice::send(BYTE id, const Bytes& body) {
    if (body.size() + 1 > feature_size) throw ConfigError(L"写入报告超过设备长度。");
    Bytes packet(feature_size);
    packet[0] = id;
    std::copy(body.begin(), body.end(), packet.begin() + 1);
    require(HidD_SetFeature(handle, packet.data(), feature_size), L"发送配置报告");
    Sleep(50);
}

void ConfigDevice::command(BYTE code) {
    if (code == 5) send(0xf6, {5,1}); // Five-second trigger learning window
    else send(0xf6, {code});
}

void ConfigDevice::update(Area area, const Bytes& baseline, const Bytes& draft) {
    const auto id = static_cast<BYTE>(area);
    if (draft.size() != area_size(area) || baseline.size() != draft.size())
        throw ConfigError(L"配置数据不完整。");
    auto current = read(id, draft.size());
    if (current == draft) return; // Also allows retry after a lost reply.
    if (current != baseline) throw ConfigError(L"设备设置已改变，请重新读取后编辑。");
    auto body = draft;
    if (area == Area::general) {
        body.insert(body.begin(), 1);
        send(0xf6, body);
    } else send(id, body);
    if (read(id, draft.size()) != draft)
        throw ConfigError(L"设备回读值与编辑值不同。请点击读取查看设备当前值。");
}

DWORD ConfigDevice::pressed() {
    BYTE bytes[64]{};
    OVERLAPPED io{};
    io.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    require(io.hEvent != nullptr, L"创建输入事件");
    DWORD count = 0;
    HidD_FlushQueue(handle); // Sample current state rather than buffered input from before learning.
    BOOL ok = ReadFile(handle, bytes, sizeof(bytes), &count, &io);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(io.hEvent, 30) != WAIT_OBJECT_0) CancelIoEx(handle, &io);
        ok = GetOverlappedResult(handle, &io, &count, TRUE);
    }
    const DWORD error = ok ? ERROR_SUCCESS : GetLastError();
    CloseHandle(io.hEvent);
    if (error == ERROR_OPERATION_ABORTED) return 0;
    if (!ok) throw ConfigError(L"手柄输入读取失败。");
    if (count < 11 || bytes[0] != 1) return 0;
    BYTE hat = bytes[8] & 15;
    DWORD mask = hat < 8 ? (1u << hat) : 0;
    return mask | (DWORD(bytes[8] >> 4) << 8) | (DWORD(bytes[9]) << 12) |
           (DWORD(bytes[10] & 0x7f) << 20);
}
