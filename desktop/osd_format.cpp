#include "osd_format.h"
#include <algorithm>

namespace {
// Columns correspond to percentage, numeric level and charging state.
constexpr const wchar_t* token_names[][3] = {
#include "rtss_locales.inc"
};
constexpr wchar_t key[] = L"Software\\DS5DongleBattery";
std::string encoded(const std::wstring& text, UINT page) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(page,0,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
    std::string result(size, '\0');
    WideCharToMultiByte(page,0,text.data(),int(text.size()),result.data(),size,nullptr,nullptr);
    return result;
}
void replace_all(std::wstring& s, const std::wstring& token, const std::wstring& value) {
    size_t i=0;
    while ((i=s.find(token,i))!=s.npos) {
        s.replace(i,token.size(),value);
        i+=value.size();
    }
}
}
std::wstring from_utf8(const std::string& text) {
    if (text.empty()) return {};
    int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0);
    std::wstring result(size,L'\0');
    if(size) MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),size);
    return result;
}
std::string to_utf8(const std::wstring& text) { return encoded(text,CP_UTF8); }

std::wstring format_osd(const Sample& sample, const std::wstring& pattern) {
    if (sample.osd.empty()) return {};
    if (pattern.empty()) return std::wstring(sample.osd.begin(),sample.osd.end());
    const int state=sample.power>>4, level=sample.power&15;
    const bool known=state==2 || ((state==0 || state==1) && level<=10);
    const auto number=known ? std::to_wstring(state==2 ? 100 : level*10) : L"?";
    const wchar_t* status=L"unknown";
    switch(state) {
    case 0: status=L"discharging"; break;
    case 1: status=L"charging"; break;
    case 2: status=L"full"; break;
    case 10: status=L"voltage fault"; break;
    case 11: status=L"temperature fault"; break;
    case 15: status=L"charging error"; break;
    }
    std::wstring result=pattern;
    for (const auto& names : token_names) {
        replace_all(result,names[0],known ? number+L"%" : L"?");
        replace_all(result,names[1],number);
        replace_all(result,names[2],status);
    }
    return result;
}
OsdSettings::OsdSettings() {
    wchar_t buffer[121]{};
    DWORD size=sizeof(buffer);
    if(RegGetValueW(HKEY_CURRENT_USER,key,L"DisplayTemplate",RRF_RT_REG_SZ,nullptr,buffer,&size)==ERROR_SUCCESS)
        pattern=buffer;
}
std::wstring OsdSettings::get() const {
    std::lock_guard<std::mutex> guard(lock);
    return pattern;
}
bool OsdSettings::save(const std::wstring& text) {
    if(text.size()>120 || std::any_of(text.begin(),text.end(),[](wchar_t c){return c<32 || c==127;})) return false;
    std::lock_guard<std::mutex> guard(lock);
    if(RegSetKeyValueW(HKEY_CURRENT_USER,key,L"DisplayTemplate",REG_SZ,text.c_str(),
                       DWORD((text.size()+1)*sizeof(wchar_t)))!=ERROR_SUCCESS) return false;
    pattern=text;
    return true;
}
std::string OsdSettings::render(const Sample& sample) const {
    return encoded(format_osd(sample,get()),CP_ACP);
}
