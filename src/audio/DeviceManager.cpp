#include "DeviceManager.h"
#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>
#include <devpkey.h>
#include <algorithm>
#include <string>

// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
// Kurucu / YÄ±kÄ±cÄ±
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

DeviceManager::DeviceManager()
{
    // Enumerator kasıtlı olarak burada oluşturulmaz.
    // CoCreateInstance, CoInitializeEx'ten önce çağrılırsa başarısız olur.
    // RefreshDevices() içinde lazy-init yapılır.
}

DeviceManager::~DeviceManager()
{
    if (m_pEnumerator)
    {
        m_pEnumerator->UnregisterEndpointNotificationCallback(this);
        m_pEnumerator->Release();
        m_pEnumerator = nullptr;
    }
}

// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
// Cihaz Listeleme
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

bool DeviceManager::RefreshDevices()
{
    // Lazy init — constructor CoInitializeEx'ten önce çalışmış olabilir
    if (!m_pEnumerator)
    {
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                      __uuidof(IMMDeviceEnumerator),
                                      reinterpret_cast<void**>(&m_pEnumerator));
        if (FAILED(hr) || !m_pEnumerator) return false;
        m_pEnumerator->RegisterEndpointNotificationCallback(this);
    }

    // Mevcut engel durumlarÄ±nÄ± sakla â€” refresh sonrasÄ± geri uygula
    std::vector<std::wstring> blocked = GetBlockList();

    m_devices.clear();

    // Aktif render endpoint'lerini al
    IMMDeviceCollection* pCollection = nullptr;
    HRESULT hr = m_pEnumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &pCollection);
    if (FAILED(hr)) return false;

    UINT count = 0;
    pCollection->GetCount(&count);

    for (UINT i = 0; i < count; ++i)
    {
        IMMDevice* pDevice = nullptr;
        if (FAILED(pCollection->Item(i, &pDevice))) continue;

        AudioDevice dev = BuildDeviceInfo(pDevice);

        // Ã–nceden engellenmiÅŸse iÅŸaretle
        for (const auto& bid : blocked)
            if (dev.endpointId == bid) { dev.isBlocked = true; break; }

        m_devices.push_back(std::move(dev));
        pDevice->Release();
    }

    pCollection->Release();
    NotifyChanged();
    return true;
}

AudioDevice DeviceManager::BuildDeviceInfo(IMMDevice* pDevice) const
{
    AudioDevice dev;
    dev.isActive  = true;
    dev.isBlocked = false;
    dev.isSelected = true; // VarsayÄ±lan: seÃ§ili

    // Endpoint ID
    LPWSTR pwId = nullptr;
    if (SUCCEEDED(pDevice->GetId(&pwId)))
    {
        dev.endpointId = pwId;
        CoTaskMemFree(pwId);
    }

    dev.friendlyName = GetDeviceFriendlyName(pDevice);
    dev.macAddress   = GetDeviceMacAddress(pDevice);
    return dev;
}

// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
// Sorgu MetodlarÄ±
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

std::vector<AudioDevice> DeviceManager::GetSelectedDevices() const
{
    std::vector<AudioDevice> result;
    for (const auto& d : m_devices)
        if (d.isActive && !d.isBlocked && d.isSelected)
            result.push_back(d);
    return result;
}

const AudioDevice* DeviceManager::FindDevice(const std::wstring& endpointId) const
{
    for (const auto& d : m_devices)
        if (d.endpointId == endpointId) return &d;
    return nullptr;
}

// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
// Cihaz SeÃ§imi
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

void DeviceManager::SelectDevice(const std::wstring& endpointId, bool selected)
{
    for (auto& d : m_devices)
        if (d.endpointId == endpointId) { d.isSelected = selected; break; }
    NotifyChanged();
}

// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
// Engelleme
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

void DeviceManager::BlockDevice(const std::wstring& endpointId)
{
    for (auto& d : m_devices)
        if (d.endpointId == endpointId) { d.isBlocked = true; break; }
    NotifyChanged();
}

void DeviceManager::UnblockDevice(const std::wstring& endpointId)
{
    for (auto& d : m_devices)
        if (d.endpointId == endpointId) { d.isBlocked = false; break; }
    NotifyChanged();
}

bool DeviceManager::IsBlocked(const std::wstring& endpointId) const
{
    for (const auto& d : m_devices)
        if (d.endpointId == endpointId) return d.isBlocked;
    return false;
}

void DeviceManager::LoadBlockList(const std::vector<std::wstring>& blockedIds)
{
    for (auto& d : m_devices)
    {
        d.isBlocked = false;
        for (const auto& bid : blockedIds)
            if (d.endpointId == bid) { d.isBlocked = true; break; }
    }
}

std::vector<std::wstring> DeviceManager::GetBlockList() const
{
    std::vector<std::wstring> list;
    for (const auto& d : m_devices)
        if (d.isBlocked) list.push_back(d.endpointId);
    return list;
}

std::wstring DeviceManager::GetDefaultEndpointId() const
{
    if (!m_pEnumerator) return L"";
    IMMDevice* pDev = nullptr;
    if (FAILED(m_pEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, &pDev)))
        return L"";
    LPWSTR pwId = nullptr;
    pDev->GetId(&pwId);
    std::wstring id = pwId ? pwId : L"";
    if (pwId) CoTaskMemFree(pwId);
    pDev->Release();
    return id;
}

// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
// YardÄ±mcÄ±: FriendlyName
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

std::wstring DeviceManager::GetDeviceFriendlyName(IMMDevice* pDevice) const
{
    IPropertyStore* pStore = nullptr;
    if (FAILED(pDevice->OpenPropertyStore(STGM_READ, &pStore)))
        return L"Bilinmeyen Cihaz";

    PROPVARIANT pv;
    PropVariantInit(&pv);
    std::wstring name = L"Bilinmeyen Cihaz";

    if (SUCCEEDED(pStore->GetValue(PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR)
        name = pv.pwszVal;

    PropVariantClear(&pv);
    pStore->Release();
    return name;
}

// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
// YardÄ±mcÄ±: Bluetooth MAC Adresi
//
// Windows, Bluetooth cihazlarÄ±n device instance ID'sini ÅŸu formatta saklar:
//   {GUID}\BTHENUM\DEV_XXXXXXXXXXXX\...
// veya
//   BTHENUM\{GUID}\...
// MAC adresi "DEV_" veya "{profile}" sonrasÄ±ndaki 12 hex karakterdir.
// Bulamazsak boÅŸ string dÃ¶neriz (kablolu cihazlar iÃ§in normaldir).
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

std::wstring DeviceManager::GetDeviceMacAddress(IMMDevice* pDevice) const
{
    IPropertyStore* pStore = nullptr;
    if (FAILED(pDevice->OpenPropertyStore(STGM_READ, &pStore))) return L"";

    // DEVPKEY_Device_InstanceId â†’ cihazÄ±n instance ID'si
    PROPVARIANT pv;
    PropVariantInit(&pv);
    std::wstring instanceId;

    // PKEY_Device_InstanceId = {b3f8fa53-0004-438e-9003-51a46e139bfc}, 4
    static const PROPERTYKEY PKEY_DeviceInstance =
        { {0xb3f8fa53, 0x0004, 0x438e, {0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc}}, 4 };

    if (SUCCEEDED(pStore->GetValue(PKEY_DeviceInstance, &pv)) && pv.vt == VT_LPWSTR)
        instanceId = pv.pwszVal;

    PropVariantClear(&pv);
    pStore->Release();

    if (instanceId.empty()) return L"";

    // BÃ¼yÃ¼k harfe Ã§evir, "DEV_" ara
    std::wstring upper = instanceId;
    for (auto& c : upper) c = towupper(c);

    auto pos = upper.find(L"DEV_");
    if (pos == std::wstring::npos) return L"";

    pos += 4; // "DEV_" sonrasÄ±
    if (pos + 12 > upper.size()) return L"";

    std::wstring raw = upper.substr(pos, 12);

    // YalnÄ±zca hex karakterler olmalÄ±
    for (wchar_t c : raw)
        if (!iswxdigit(c)) return L"";

    // XX:XX:XX:XX:XX:XX formatÄ±na Ã§evir
    std::wstring mac;
    mac.reserve(17);
    for (int i = 0; i < 12; i += 2)
    {
        if (!mac.empty()) mac += L':';
        mac += raw[i];
        mac += raw[i + 1];
    }
    return mac;
}

// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
// DeÄŸiÅŸiklik Bildirimi
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

void DeviceManager::NotifyChanged()
{
    if (m_onChanged) m_onChanged(m_devices);
}

// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
// IMMNotificationClient
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

HRESULT STDMETHODCALLTYPE DeviceManager::OnDeviceAdded(LPCWSTR /*pwstrDeviceId*/)
{
    RefreshDevices();
    return S_OK;
}

HRESULT STDMETHODCALLTYPE DeviceManager::OnDeviceRemoved(LPCWSTR pwstrDeviceId)
{
    auto it = std::find_if(m_devices.begin(), m_devices.end(),
        [&](const AudioDevice& d) { return d.endpointId == pwstrDeviceId; });
    if (it != m_devices.end()) m_devices.erase(it);
    NotifyChanged();
    return S_OK;
}

HRESULT STDMETHODCALLTYPE DeviceManager::OnDeviceStateChanged(LPCWSTR /*pwstrDeviceId*/, DWORD /*dwNewState*/)
{
    RefreshDevices();
    return S_OK;
}

// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
// IUnknown
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

HRESULT STDMETHODCALLTYPE DeviceManager::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == nullptr) return E_POINTER;
    if (riid == IID_IUnknown || riid == __uuidof(IMMNotificationClient))
    {
        *ppv = static_cast<IMMNotificationClient*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE DeviceManager::Release()
{
    LONG ref = InterlockedDecrement(&m_ref);
    // DeviceManager stack/Ã¼ye olarak yaÅŸar, delete etme
    return static_cast<ULONG>(ref < 0 ? 0 : ref);
}

