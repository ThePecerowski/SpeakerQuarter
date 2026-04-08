#pragma once
#include <memory>
#include <vector>
#include <map>
#include <string>
#include "AudioCapture.h"
#include "AudioRenderer.h"
#include "DeviceManager.h"
#include "SessionManager.h"
#include "../utils/Config.h"

// AudioEngine — Ses Motoru Koordinatörü
//
// Görevleri:
// 1. DeviceManager aracılığıyla cihazları listeler.
// 2. AudioCapture ile sistem sesini yakalar.
// 3. Her seçili cihaz için bir AudioRenderer başlatıp SharedBuffer'a bağlar.
// 4. Cihaz değişikliklerinde (takma/çıkarma) renderer'ları günceller.
// 5. Cihaz ve genel ses seviyelerini yönetir.
class AudioEngine
{
public:
    AudioEngine();
    ~AudioEngine();

    // Motoru başlatır: cihazları listeler, capture başlatır, renderer'ları kurar.
    bool Start();

    // Her şeyi durdurur.
    void Stop();

    bool IsRunning() const { return m_running; }

    // DeviceManager erişimi (UI'nin cihaz listesini çekmesi için)
    DeviceManager& GetDeviceManager() { return m_deviceManager; }

    // Belirli bir cihaza ses gönderilsin mi (UI'den çağrılır)
    void SelectDevice(const std::wstring& endpointId, bool selected);

    // Belirli bir cihazı engelle / engeli kaldır
    void BlockDevice(const std::wstring& endpointId);
    void UnblockDevice(const std::wstring& endpointId);

    // Cihaz ses seviyesi [0.0 - 1.0]
    void  SetDeviceVolume(const std::wstring& endpointId, float volume);
    float GetDeviceVolume(const std::wstring& endpointId) const;

    // Genel (master) ses seviyesi [0.0 - 1.0] — tüm renderer'lara uygulanır
    void  SetMasterVolume(float volume);
    float GetMasterVolume() const { return m_masterVolume; }

    // Config erişimi (UI ve ana pencere için)
    Config& GetConfig() { return m_config; }

    // SessionManager erişimi (UI'nin uygulama listesini çekmesi için)
    SessionManager& GetSessionManager() { return m_sessionManager; }

    // Capture hata mesajı
    const std::wstring& GetLastError() const { return m_lastError; }

    // UI güncelleme callback'leri — SyncRenderers callback'ini ezmeden UI'yı bilgilendirir
    using OnUIChangedCallback = std::function<void()>;
    void SetOnUIDevicesChanged(OnUIChangedCallback cb)  { m_onUIDeviceChanged  = std::move(cb); }
    void SetOnUISessionsChanged(OnUIChangedCallback cb) { m_onUISessionChanged = std::move(cb); }

private:
    DeviceManager  m_deviceManager;
    AudioCapture   m_capture;
    SessionManager m_sessionManager;
    Config         m_config;
    float          m_masterVolume = 1.0f;
    bool           m_running      = false;
    std::wstring   m_lastError;

    OnUIChangedCallback m_onUIDeviceChanged;
    OnUIChangedCallback m_onUISessionChanged;

    // endpointId → AudioRenderer
    std::map<std::wstring, std::unique_ptr<AudioRenderer>> m_renderers;

    // Cihaz başına ses seviyesi (renderer başlamadan önce ayarlansa da saklanır)
    std::map<std::wstring, float> m_deviceVolumes;

    // Seçili cihazlar için renderer başlatır, seçilmeyenler/engelliler durdurur.
    void SyncRenderers();

    // Tek renderer başlat
    bool StartRenderer(const std::wstring& endpointId);

    // Tek renderer durdur ve sil
    void StopRenderer(const std::wstring& endpointId);

    void SetError(const wchar_t* msg) { m_lastError = msg; }
};
