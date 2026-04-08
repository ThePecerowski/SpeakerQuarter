#include "Config.h"
#include <windows.h>
#include <shlobj.h>
#include <fstream>
#include <sstream>
#include <algorithm>

Config::Config() = default;

// ─── Yol ──────────────────────────────────────────────────────────────────────
std::wstring Config::GetConfigPath() const
{
    wchar_t appDataPath[MAX_PATH] = {};
    SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appDataPath);
    return std::wstring(appDataPath) + L"\\SpeakerQuarter\\config.json";
}

// ─── Encoding Helpers ─────────────────────────────────────────────────────────
static std::string ToUtf8(const std::wstring& ws)
{
    if (ws.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string r(sz - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, &r[0], sz, nullptr, nullptr);
    return r;
}

static std::wstring FromUtf8(const std::string& s)
{
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring r(sz - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &r[0], sz);
    return r;
}

// ─── JSON Ayrıştırma Yardımcıları (narrow) ───────────────────────────────────
static std::string ExtractString(const std::string& obj, const char* key)
{
    std::string needle = std::string("\"") + key + "\": \"";
    auto pos = obj.find(needle);
    if (pos == std::string::npos) return {};
    pos += needle.size();
    auto end = obj.find('"', pos);
    return (end != std::string::npos) ? obj.substr(pos, end - pos) : std::string{};
}

static float ExtractFloat(const std::string& obj, const char* key, float def = 1.0f)
{
    std::string needle = std::string("\"") + key + "\": ";
    auto pos = obj.find(needle);
    if (pos == std::string::npos) return def;
    pos += needle.size();
    try { return std::stof(obj.substr(pos)); } catch (...) { return def; }
}

static int ExtractInt(const std::string& obj, const char* key, int def = 0)
{
    std::string needle = std::string("\"") + key + "\": ";
    auto pos = obj.find(needle);
    if (pos == std::string::npos) return def;
    pos += needle.size();
    try { return std::stoi(obj.substr(pos)); } catch (...) { return def; }
}

static bool ExtractBool(const std::string& obj, const char* key, bool def = false)
{
    std::string needle = std::string("\"") + key + "\": ";
    auto pos = obj.find(needle);
    if (pos == std::string::npos) return def;
    pos += needle.size();
    if (obj.substr(pos, 4) == "true")  return true;
    if (obj.substr(pos, 5) == "false") return false;
    return def;
}

// ─── Load ─────────────────────────────────────────────────────────────────────
bool Config::Load()
{
    std::ifstream f(ToUtf8(GetConfigPath()));
    if (!f) return true; // Dosya yok → varsayılanlarla devam et

    std::string content((std::istreambuf_iterator<char>(f)),
                         std::istreambuf_iterator<char>());

    masterVolume = ExtractFloat(content, "masterVolume", 1.0f);
    windowX      = ExtractInt  (content, "windowX",      0);
    windowY      = ExtractInt  (content, "windowY",      0);
    windowWidth  = ExtractInt  (content, "windowWidth",  900);
    windowHeight = ExtractInt  (content, "windowHeight", 580);

    // Devices dizisini ayrıştır
    auto arrStart = content.find("\"devices\": [");
    if (arrStart != std::string::npos)
    {
        auto brk = content.find('[', arrStart);
        auto brEnd = content.find(']', brk);
        if (brk != std::string::npos && brEnd != std::string::npos)
        {
            std::string arr = content.substr(brk + 1, brEnd - brk - 1);
            size_t p = 0;
            while (p < arr.size())
            {
                auto ob = arr.find('{', p);
                if (ob == std::string::npos) break;
                auto cb = arr.find('}', ob);
                if (cb == std::string::npos) break;

                std::string obj = arr.substr(ob + 1, cb - ob - 1);
                DeviceConfig dc;
                dc.endpointId = FromUtf8(ExtractString(obj, "endpointId"));
                dc.volume     = std::clamp(ExtractFloat(obj, "volume", 1.0f), 0.0f, 1.0f);
                dc.isBlocked  = ExtractBool(obj, "isBlocked", false);

                if (!dc.endpointId.empty())
                    m_deviceConfigs.push_back(std::move(dc));

                p = cb + 1;
            }
        }
    }

    return true;
}

// ─── Save ─────────────────────────────────────────────────────────────────────
bool Config::Save() const
{
    // Klasörü oluştur (varsa sorun yok)
    wchar_t appDataPath[MAX_PATH] = {};
    SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appDataPath);
    std::wstring dir = std::wstring(appDataPath) + L"\\SpeakerQuarter";
    CreateDirectoryW(dir.c_str(), nullptr);

    std::ofstream f(ToUtf8(GetConfigPath()));
    if (!f) return false;

    f << "{\n";
    f << "  \"masterVolume\": " << masterVolume << ",\n";
    f << "  \"windowX\": "      << windowX      << ",\n";
    f << "  \"windowY\": "      << windowY      << ",\n";
    f << "  \"windowWidth\": "  << windowWidth  << ",\n";
    f << "  \"windowHeight\": " << windowHeight << ",\n";
    f << "  \"devices\": [\n";

    for (size_t i = 0; i < m_deviceConfigs.size(); ++i)
    {
        const auto& dc = m_deviceConfigs[i];
        f << "    {\"endpointId\": \"" << ToUtf8(dc.endpointId) << "\", "
          << "\"volume\": " << dc.volume << ", "
          << "\"isBlocked\": " << (dc.isBlocked ? "true" : "false") << "}";
        if (i + 1 < m_deviceConfigs.size()) f << ",";
        f << "\n";
    }

    f << "  ]\n}\n";
    return f.good();
}

// ─── Yardımcı Erişimciler ──────────────────────────────────────────────────────
DeviceConfig* Config::GetDeviceConfig(const std::wstring& endpointId)
{
    for (auto& dc : m_deviceConfigs)
        if (dc.endpointId == endpointId)
            return &dc;

    DeviceConfig dc;
    dc.endpointId = endpointId;
    m_deviceConfigs.push_back(dc);
    return &m_deviceConfigs.back();
}

void Config::SetDeviceVolume(const std::wstring& endpointId, float volume)
{
    auto* dc   = GetDeviceConfig(endpointId);
    dc->volume = std::clamp(volume, 0.0f, 1.0f);
}

void Config::BlockDevice(const std::wstring& endpointId, bool block)
{
    auto* dc       = GetDeviceConfig(endpointId);
    dc->isBlocked  = block;
}

std::vector<std::wstring> Config::GetBlockedEndpoints() const
{
    std::vector<std::wstring> result;
    for (const auto& dc : m_deviceConfigs)
        if (dc.isBlocked) result.push_back(dc.endpointId);
    return result;
}

