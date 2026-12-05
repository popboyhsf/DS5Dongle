#include "config_device.h"
#include "osd_format.h"
#include "tray_language.h"
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <iostream>

void check(bool value, const char* what) { if (!value) throw std::runtime_error(what); }

void check_battery() {
    unsigned char packet[64]{1};
    for (auto test : {std::pair<int, const char*>{0x00, "DualSense 0%"},
                      {0x06, "DualSense 60%"}, {0x19, "DualSense 90% (charging)"},
                      {0x2f, "DualSense 100% (full)"}, {0x0b, "DualSense: battery unknown"},
                      {0x30, "DualSense: battery unknown"}, {0xa0, "DualSense: voltage fault"},
                      {0xb0, "DualSense: temperature fault"}, {0xf0, "DualSense: charging error"}}) {
        packet[53] = static_cast<unsigned char>(test.first);
        check(battery_text(packet, 64) == test.second, "battery byte");
    }
    check(battery_text(packet, 63).empty(), "short packet");
    packet[0] = 0x31;
    check(battery_text(packet, 64).empty(), "foreign report");
}

void check_overlay(DWORD version) {
    std::wstring name = L"Local\\DS5BatteryTest-" + std::to_wstring(GetCurrentProcessId());
    const DWORD stride = version < 0x20007 ? 512 : 4608;
    const DWORD bytes = 64 + 3 * stride;
    HANDLE file = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, bytes, name.c_str());
    check(file != nullptr, "create mapping");
    auto view = static_cast<char*>(MapViewOfFile(file, FILE_MAP_ALL_ACCESS, 0, 0, bytes));
    check(view != nullptr, "map fixture");
    auto h = reinterpret_cast<DWORD*>(view);
    h[0] = 0x52545353; h[1] = version; h[5] = stride; h[6] = 64; h[7] = 3;
    auto first = view + 64 + stride;
    auto second = first + stride;
    strcpy_s(first + 256, 256, "Other");
    auto write = [&](const char* s) { return update_overlay(s, name.c_str()); };
    check(write("test 60%") == Overlay::ready && h[8] == 1, "claim slot");
    auto dest = second + (version >= 0x20007 ? 512 : 0);
    check(strcmp(dest, "test 60%") == 0 && view[64 + 256] == 0, "correct text field");
    check(write("test 60%") == Overlay::ready && h[8] == 1, "unchanged frame");
    first[256] = 0; // An earlier slot becomes free; keep our existing one.
    if (version >= 0x2000e) {
        h[9] = 1;
        check(write("new") == Overlay::busy && h[8] == 1 && h[9] == 1, "busy writer");
        h[9] = 2;
    }
    check(write("new") == Overlay::ready && strcmp(dest, "new") == 0 && !first[256], "reuse slot");
    check(write(nullptr) == Overlay::ready && !second[256] && !*dest && h[8] == 3, "release");
    if (version >= 0x2000e) check(h[9] == 2, "preserve other lock bits");
    strcpy_s(first + 256, 256, "Other");
    strcpy_s(second + 256, 256, "Other2");
    check(write("test") == Overlay::full && h[8] == 3, "no free slot");
    check(write(nullptr) == Overlay::ready && strcmp(first + 256, "Other") == 0, "foreign owner");
    h[7] = 0xffffffff;
    check(write("test") == Overlay::incompatible, "invalid bounds");
    UnmapViewOfFile(view);
    CloseHandle(file);
    check(write("test") == Overlay::offline, "server stopped");
}

// Exercise SET_REPORT ordering and read-back without writing the user's controller.
class TestConfigDevice : public ConfigDevice {
public:
    Area area = Area::general;
    Bytes current;
    std::vector<std::pair<BYTE,Bytes>> writes;
    bool ignore_write = false;
    Bytes read(BYTE id, size_t size) override {
        check(id == static_cast<BYTE>(area) && size == current.size(), "unexpected feature read");
        return current;
    }
private:
    void send(BYTE id, const Bytes& body) override {
        writes.emplace_back(id,body);
        if (ignore_write) return;
        if (area == Area::general && id == 0xf6 && body.size()==25 && body[0]==1)
            current.assign(body.begin()+1,body.end());
        else if (id == static_cast<BYTE>(area)) current=body;
    }
};

void check_configuration() {
    TestConfigDevice dev;
    for(auto area : {Area::general,Area::remaps,Area::shortcuts}) {
        dev.area=area;
        auto baseline=default_settings(area);
        check(baseline.size()==area_size(area), "v0.8 feature length");
        dev.current=baseline;
        auto draft=baseline;
        if(area==Area::general) draft[10]=3;
        else if(area==Area::remaps) draft[8]=9;
        else {draft[0]=20; draft[1]=253; draft[4]=4;}
        dev.writes.clear();
        dev.update(area,baseline,draft);
        check(dev.current==draft && dev.writes.size()==1,"apply feature and verify");
        dev.update(area,baseline,draft);
        check(dev.writes.size()==1,"retry without duplicate write");
        dev.current[0]^=1;
        bool conflict=false;
        try {dev.update(area,baseline,draft);} catch(const ConfigError&) {conflict=true;}
        check(conflict && dev.writes.size()==1,"detect concurrent configuration");
        dev.current=baseline; dev.ignore_write=true;
        bool mismatch=false;
        try {dev.update(area,baseline,draft);} catch(const ConfigError&) {mismatch=true;}
        check(mismatch && dev.writes.size()==2,"detect stale device read-back");
        dev.ignore_write=false;
    }
    dev.writes.clear();
    for(BYTE code : std::array<BYTE,3>{2,3,5}) dev.command(code);
    check(dev.writes == std::vector<std::pair<BYTE,Bytes>>{{0xf6,{2}},{0xf6,{3}},{0xf6,{5,1}}},
          "flash, reconnect and learning commands");
}


void check_display_template() {
    Sample charging{"DualSense 90% (charging)", ControllerState::connected, 0x19};
    check(format_osd(charging,L"D{电量}C")==L"D90%C", "percent placeholder");
    check(format_osd(charging,L"{数值}/{电量} {状态} {数值}")==L"90/90% charging 90", "repeated placeholders");
    check(format_osd(charging,L"")==L"DualSense 90% (charging)", "default format");
    check(format_osd({},L"static").empty(), "disconnect clears custom text");
    check(format_osd({"full",ControllerState::connected,0x2f},L"{电量} {状态}")==L"100% full","full battery");
    check(format_osd({"error",ControllerState::connected,0xf0},L"{电量} {状态}")==L"? charging error","fault battery");
    for (const auto* pattern : {L"{电量} [{状态}]", L"{power} [{status}]",
                                L"{заряд} [{статус}]", L"{batterie} [{état}]"}) {
        check(format_osd(charging,pattern)==L"90% [charging]", "same status for every placeholder language");
        check(format_osd({"full",ControllerState::connected,0x2f},pattern)==L"100% [full]", "full, all aliases");
        check(format_osd({"fault",ControllerState::connected,0xf0},pattern)==L"? [charging error]", "fault, all aliases");
    }
    check(format_osd(charging,L"D{power}C {value}/{значение}/{valeur} {other}")
          ==L"D90%C 90/90/90 {other}", "numeric aliases and literal text");

    check(from_utf8(to_utf8(L"手柄{电量}"))==L"手柄{电量}", "UTF-8 template");
}


void check_tray_language() {
    check(!parse_tray_language("de"), "unsupported tray language");
    for (auto item : {std::pair<const char*, const wchar_t*>{"zh", L"充电中"}, {"en", L"charging"},
                      {"ru", L"заряжается"}, {"fr", L"en charge"}}) {
        auto lang = parse_tray_language(item.first);
        check(lang.has_value(), "supported tray language");
        const auto connected = ControllerState::connected;
        check(controller_status(*lang, connected, 0x19) == L"DualSense 90% (" + std::wstring(item.second) + L")",
              "localized charging status");
        check(controller_status(*lang, connected, 0x2f).find(L"100%") != std::wstring::npos, "full tray battery");
        check(controller_status(*lang, connected, 0x0b).find(L'%') == std::wstring::npos, "unknown tray battery");
        check(controller_status(*lang, connected, 0xa0) != controller_status(*lang, connected, 0xb0),
              "distinct tray fault messages");
        check(controller_status(*lang, ControllerState::disconnected, -1) !=
              controller_status(*lang, ControllerState::unavailable, -1), "distinct HID diagnostics");
        check(std::wstring(overlay_status(*lang, Overlay::ready)) != overlay_status(*lang, Overlay::offline),
              "distinct RTSS connection states");
    }
}

int main(int argc, char** argv) {
    if (argc == 2 && strcmp(argv[1], "--probe") == 0) {
        Controller device(true);
        auto sample = device.sample();
        std::cout << (sample.osd.empty() ? "No fresh dongle report" : sample.osd) << '\n';
        return sample.osd.empty() ? 2 : 0;
    }
    try {
        check_tray_language();
        check_display_template();
        check_configuration();
        check_battery();
        for (DWORD version : {0x20000u, 0x20007u, 0x2000eu, 0x20015u}) check_overlay(version);
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    std::cout << "Configuration, battery and RTSS shared memory checks passed\n";
}
