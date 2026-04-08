#pragma once
#include <string>
#include <vector>
#include <map>

// Cihaz bazlı ses ayarı
struct DeviceConfig
{
    std::wstring endpointId;
    float        volume      = 1.0f;  // [0.0 - 1.0]
    bool         isBlocked   = false;
};

// Uygulama-Cihaz ses matrisi girişi
struct SessionDeviceConfig
{
    std::wstring deviceEndpointId;
    float        volume = 1.0f;
};

// Kullanıcı ayarlarını okur/yazar.
// Ayar dosyası: %AppData%\SpeakerQuarter\config.json
class Config
{
public:
    Config();

    // Ayarları dosyadan yükler (dosya yoksa varsayılanları kullan)
    bool Load();

    // Ayarları dosyaya kaydeder
    bool Save() const;

    // Cihaz ayarları
    DeviceConfig*              GetDeviceConfig(const std::wstring& endpointId);
    void                       SetDeviceVolume(const std::wstring& endpointId, float volume);
    void                       BlockDevice(const std::wstring& endpointId, bool block);
    std::vector<std::wstring>  GetBlockedEndpoints() const;
    const std::vector<DeviceConfig>& GetAllDeviceConfigs() const { return m_deviceConfigs; }

    // Genel ses seviyesi
    float masterVolume = 1.0f;

    // Pencere boyutu/konumu
    int windowX      = 0;
    int windowY      = 0;
    int windowWidth  = 900;
    int windowHeight = 600;

private:
    std::vector<DeviceConfig> m_deviceConfigs;
    std::wstring GetConfigPath() const;
};
