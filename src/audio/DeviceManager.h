#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <string>
#include <vector>
#include <functional>

// Cihaz bilgisi yapısı
struct AudioDevice
{
    std::wstring endpointId;   // Benzersiz endpoint tanımlayıcısı
    std::wstring friendlyName; // Kullanıcıya gösterilen isim
    std::wstring macAddress;   // Bluetooth cihazlar için MAC adresi (varsa, boşsa kablolu)
    bool         isActive;     // Cihaz Windows tarafından aktif/etkin mi
    bool         isBlocked;    // Kullanıcı tarafından kalıcı olarak engellendi mi
    bool         isSelected;   // Kullanıcı bu cihaza ses gönderilsin mi seçti mi
};

// MMDevice Enumeration + bildirim istemcisi
// Bağlı ses çıkış cihazlarını listeler ve değişiklikleri bildirir.
class DeviceManager : public IMMNotificationClient
{
public:
    // UI'nin cihaz listesi değiştiğinde haberdar olması için callback
    // Parametre: tüm cihaz listesi
    using OnDevicesChangedCallback = std::function<void(const std::vector<AudioDevice>&)>;

    DeviceManager();
    ~DeviceManager();

    // Cihaz listesi değişince çağrılacak fonksiyonu kaydet
    void SetOnDevicesChanged(OnDevicesChangedCallback cb) { m_onChanged = std::move(cb); }

    // Cihaz listesini yeniler (Windows'tan tüm render endpoint'lerini okur)
    bool RefreshDevices();

    // Ses motoru için: aktif, engelsiz ve seçili cihazları döner
    std::vector<AudioDevice> GetSelectedDevices() const;

    // UI için: tüm cihazları döner (engelliler ve seçimsizler dahil)
    const std::vector<AudioDevice>& GetAllDevices() const { return m_devices; }

    // Endpoint ID'ye göre tek cihaz bilgisi döner (bulunamazsa nullptr)
    const AudioDevice* FindDevice(const std::wstring& endpointId) const;

    // --- Cihaz Seçimi ---
    // Cihaza ses gönderilsin/gönderilmesin (geçici, uygulama sessionında geçerli)
    void SelectDevice(const std::wstring& endpointId, bool selected);

    // --- Cihaz Engelleme ---
    // Kalıcı engelleme: liste Config üzerinden kaydedilir
    void BlockDevice(const std::wstring& endpointId);
    void UnblockDevice(const std::wstring& endpointId);
    bool IsBlocked(const std::wstring& endpointId) const;

    // Engelli endpoint listesini dışarıdan yükle (Config entegrasyonu için)
    void LoadBlockList(const std::vector<std::wstring>& blockedIds);

    // Engelli endpoint listesini döner (Config'e kaydetmek için)
    std::vector<std::wstring> GetBlockList() const;

    // Windows varsayılan ses çıkış cihazının endpoint ID'sini döner
    std::wstring GetDefaultEndpointId() const;

    // IMMNotificationClient (plug & play — cihaz eklenince/çıkarılınca çağrılır)
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR pwstrDeviceId) override;
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR pwstrDeviceId) override;
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR pwstrDeviceId, DWORD dwNewState) override;
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

    // IUnknown (COM gereksinimi)
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override;
    ULONG   STDMETHODCALLTYPE AddRef()  override { return InterlockedIncrement(&m_ref); }
    ULONG   STDMETHODCALLTYPE Release() override;

private:
    IMMDeviceEnumerator*     m_pEnumerator = nullptr;
    std::vector<AudioDevice> m_devices;
    OnDevicesChangedCallback m_onChanged;
    LONG                     m_ref = 1;

    // Yardımcı: tek bir IMMDevice'tan AudioDevice struct'ını doldurur
    AudioDevice BuildDeviceInfo(IMMDevice* pDevice) const;

    std::wstring GetDeviceFriendlyName(IMMDevice* pDevice) const;
    // Bluetooth cihazlar için MAC adresini device instance ID'den parse eder
    std::wstring GetDeviceMacAddress(IMMDevice* pDevice) const;

    // Callback'i UI thread'inde güvenli çağırır
    void NotifyChanged();
};
