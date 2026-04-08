#include "AudioEngine.h"
#include <algorithm>

AudioEngine::AudioEngine()
{
    // Cihaz listesi değiştiğinde (plug & play) renderer'ları güncelle VE UI'yı bilgilendir
    m_deviceManager.SetOnDevicesChanged([this](const std::vector<AudioDevice>& /*devices*/)
    {
        if (m_running) SyncRenderers();
        if (m_onUIDeviceChanged) m_onUIDeviceChanged();
    });
}

AudioEngine::~AudioEngine()
{
    Stop();
}

// ─────────────────────────────────────────────
// Start
// ─────────────────────────────────────────────

bool AudioEngine::Start()
{
    if (m_running) return true;

    // Config'den ayarları yükle — cihazları listele den önce
    m_config.Load();
    m_masterVolume = m_config.masterVolume;

    // Cihaz listesini yükle
    if (!m_deviceManager.RefreshDevices())
    {
        SetError(L"Cihaz listesi alınamadı.");
        return false;
    }

    // Capture başlat
    if (!m_capture.Start())
    {
        m_lastError = m_capture.GetLastError();
        return false;
    }

    m_running = true;

    // Config'den engellenen cihazları uygula
    for (const auto& endpointId : m_config.GetBlockedEndpoints())
        m_deviceManager.BlockDevice(endpointId);

    // Config'den cihaz ses seviyelerini uygula
    for (const auto& dc : m_config.GetAllDeviceConfigs())
        m_deviceVolumes[dc.endpointId] = dc.volume;

    // SessionManager'ı başlat (hata olursa devam et — ses yine de çalışır)
    m_sessionManager.Init();

    // SessionManager değişikliklerini UI'ya bildir
    m_sessionManager.SetOnSessionsChanged([this](const std::vector<AudioSession>&)
    {
        if (m_onUISessionChanged) m_onUISessionChanged();
    });

    // Seçili cihazlar için renderer'ları kur
    SyncRenderers();

    return true;
}

// ─────────────────────────────────────────────
// Stop
// ─────────────────────────────────────────────

void AudioEngine::Stop()
{
    m_config.Save();
    m_running = false;

    // Tüm renderer'ları durdur
    for (auto& [id, renderer] : m_renderers)
        renderer->Stop();
    m_renderers.clear();

    m_capture.Stop();
}

// ─────────────────────────────────────────────
// Renderer Senkronizasyonu
// ─────────────────────────────────────────────

void AudioEngine::SyncRenderers()
{
    if (!m_capture.IsRunning()) return;

    const auto& allDevices = m_deviceManager.GetAllDevices();

    // Artık seçilmemiş veya engellenmiş cihazların renderer'larını durdur
    std::vector<std::wstring> toStop;
    for (auto& [id, renderer] : m_renderers)
    {
        const AudioDevice* dev = m_deviceManager.FindDevice(id);
        bool shouldRun = dev && dev->isActive && !dev->isBlocked && dev->isSelected;
        if (!shouldRun) toStop.push_back(id);
    }
    for (const auto& id : toStop) StopRenderer(id);

    // Seçili ve aktif cihazların renderer'larını başlat (yoksa)
    // Capture cihazını atla — aynı cihaza render etmek echo döngüsü yaratır
    const std::wstring& captureEndpoint = m_capture.GetCapturedEndpointId();
    for (const auto& dev : allDevices)
    {
        if (!dev.isActive || dev.isBlocked || !dev.isSelected) continue;
        if (m_renderers.count(dev.endpointId)) continue; // Zaten çalışıyor
        if (!captureEndpoint.empty() && dev.endpointId == captureEndpoint) continue; // Echo önleme
        StartRenderer(dev.endpointId);
    }
}

bool AudioEngine::StartRenderer(const std::wstring& endpointId)
{
    SharedBuffer* buf     = m_capture.GetSharedBuffer();
    const WAVEFORMATEX* fmt = m_capture.GetFormat();
    if (!buf || !fmt) return false;

    auto renderer = std::make_unique<AudioRenderer>(endpointId);

    // Kayıtlı ses seviyesini uygula
    float vol = m_masterVolume;
    auto it = m_deviceVolumes.find(endpointId);
    if (it != m_deviceVolumes.end()) vol *= it->second;
    renderer->SetVolume(vol);

    if (!renderer->Start(buf, fmt))
    {
        // Başlatma hatası — sessizce atla (cihaz meşgul olabilir)
        return false;
    }

    m_renderers[endpointId] = std::move(renderer);
    return true;
}

void AudioEngine::StopRenderer(const std::wstring& endpointId)
{
    auto it = m_renderers.find(endpointId);
    if (it == m_renderers.end()) return;
    it->second->Stop();
    m_renderers.erase(it);
}

// ─────────────────────────────────────────────
// Kullanıcı Kontrolleri
// ─────────────────────────────────────────────

void AudioEngine::SelectDevice(const std::wstring& endpointId, bool selected)
{
    m_deviceManager.SelectDevice(endpointId, selected);
    if (m_running) SyncRenderers();
}

void AudioEngine::BlockDevice(const std::wstring& endpointId)
{
    m_deviceManager.BlockDevice(endpointId);
    m_config.BlockDevice(endpointId, true);
    m_config.Save();
    if (m_running) StopRenderer(endpointId);
}

void AudioEngine::UnblockDevice(const std::wstring& endpointId)
{
    m_deviceManager.UnblockDevice(endpointId);
    m_config.BlockDevice(endpointId, false);
    m_config.Save();
    if (m_running) SyncRenderers();
}

void AudioEngine::SetDeviceVolume(const std::wstring& endpointId, float volume)
{
    volume = std::clamp(volume, 0.0f, 1.0f);
    m_deviceVolumes[endpointId] = volume;
    m_config.SetDeviceVolume(endpointId, volume);
    m_config.Save();

    // Çalışan renderer'a anlık uygula
    auto it = m_renderers.find(endpointId);
    if (it != m_renderers.end())
        it->second->SetVolume(volume * m_masterVolume);
}

float AudioEngine::GetDeviceVolume(const std::wstring& endpointId) const
{
    auto it = m_deviceVolumes.find(endpointId);
    return (it != m_deviceVolumes.end()) ? it->second : 1.0f;
}

void AudioEngine::SetMasterVolume(float volume)
{
    volume = std::clamp(volume, 0.0f, 1.0f);
    m_masterVolume             = volume;
    m_config.masterVolume      = volume;
    m_config.Save();

    // Tüm renderer'lara uygula
    for (auto& [id, renderer] : m_renderers)
    {
        float devVol = GetDeviceVolume(id);
        renderer->SetVolume(devVol * m_masterVolume);
    }
}
