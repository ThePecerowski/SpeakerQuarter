#include "SessionManager.h"
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <psapi.h>
#include <algorithm>

SessionManager::SessionManager() = default;

SessionManager::~SessionManager()
{
    ClearSessionControls();

    if (m_pSessionManager)
    {
        m_pSessionManager->UnregisterSessionNotification(this);
        m_pSessionManager->Release();
        m_pSessionManager = nullptr;
    }
    if (m_pDevice)     { m_pDevice->Release();     m_pDevice     = nullptr; }
    if (m_pEnumerator) { m_pEnumerator->Release(); m_pEnumerator = nullptr; }
}

// ─────────────────────────────────────────────
// Init — SessionManager Başlatma
// ─────────────────────────────────────────────

bool SessionManager::Init()
{
    // 1. IMMDeviceEnumerator
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                  __uuidof(IMMDeviceEnumerator),
                                  reinterpret_cast<void**>(&m_pEnumerator));
    if (FAILED(hr)) return false;

    // 2. Varsayılan render cihazı
    hr = m_pEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, &m_pDevice);
    if (FAILED(hr)) return false;

    // 3. IAudioSessionManager2
    hr = m_pDevice->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                             reinterpret_cast<void**>(&m_pSessionManager));
    if (FAILED(hr)) return false;

    // 4. Yeni oturum bildirimleri için kayıt ol
    m_pSessionManager->RegisterSessionNotification(this);

    // 5. İlk listeyi oluştur
    return RefreshSessions();
}

// ─────────────────────────────────────────────
// RefreshSessions
// ─────────────────────────────────────────────

bool SessionManager::RefreshSessions()
{
    if (!m_pSessionManager) return false;

    ClearSessionControls();
    m_sessions.clear();

    IAudioSessionEnumerator* pEnum = nullptr;
    HRESULT hr = m_pSessionManager->GetSessionEnumerator(&pEnum);
    if (FAILED(hr)) return false;

    int count = 0;
    pEnum->GetCount(&count);

    for (int i = 0; i < count; ++i)
    {
        IAudioSessionControl* pCtrl = nullptr;
        if (FAILED(pEnum->GetSession(i, &pCtrl))) continue;

        IAudioSessionControl2* pCtrl2 = nullptr;
        if (FAILED(pCtrl->QueryInterface(__uuidof(IAudioSessionControl2),
                                         reinterpret_cast<void**>(&pCtrl2))))
        {
            pCtrl->Release();
            continue;
        }
        pCtrl->Release();

        // Sistem oturumlarını atla
        HRESULT hrSys = pCtrl2->IsSystemSoundsSession();
        if (hrSys == S_OK) { pCtrl2->Release(); continue; }

        AudioSession sess = {};
        sess.isMuted  = false;
        sess.volume   = 1.0f;

        // Session ID
        LPWSTR pwId = nullptr;
        if (SUCCEEDED(pCtrl2->GetSessionIdentifier(&pwId)) && pwId)
        {
            sess.sessionId = pwId;
            CoTaskMemFree(pwId);
        }

        // Process ID
        pCtrl2->GetProcessId(&sess.processId);

        // Uygulama adı
        LPWSTR pwName = nullptr;
        if (SUCCEEDED(pCtrl2->GetDisplayName(&pwName)) && pwName && pwName[0] != L'\0')
        {
            sess.displayName = pwName;
            CoTaskMemFree(pwName);
        }
        else
        {
            if (pwName) CoTaskMemFree(pwName);
            sess.displayName = GetProcessName(sess.processId);
        }

        sess.iconPath = GetProcessIconPath(sess.processId);

        // Mevcut ses seviyesi
        ISimpleAudioVolume* pVol = nullptr;
        if (SUCCEEDED(pCtrl2->QueryInterface(__uuidof(ISimpleAudioVolume),
                                              reinterpret_cast<void**>(&pVol))))
        {
            pVol->GetMasterVolume(&sess.volume);
            BOOL muted = FALSE;
            pVol->GetMute(&muted);
            sess.isMuted = (muted == TRUE);
            pVol->Release();
        }

        // sessionId boşsa atla (geçersiz oturum)
        if (sess.sessionId.empty()) { pCtrl2->Release(); continue; }

        m_sessionControls[sess.sessionId] = pCtrl2; // sahipliği biz aldık
        m_sessions.push_back(std::move(sess));
    }

    pEnum->Release();
    NotifyChanged();
    return true;
}

// ─────────────────────────────────────────────
// Ses Kontrolü
// ─────────────────────────────────────────────

bool SessionManager::SetSessionVolume(const std::wstring& sessionId, float volume)
{
    volume = std::clamp(volume, 0.0f, 1.0f);

    auto it = m_sessionControls.find(sessionId);
    if (it == m_sessionControls.end()) return false;

    ISimpleAudioVolume* pVol = nullptr;
    if (FAILED(it->second->QueryInterface(__uuidof(ISimpleAudioVolume),
                                           reinterpret_cast<void**>(&pVol))))
        return false;

    HRESULT hr = pVol->SetMasterVolume(volume, nullptr);
    pVol->Release();

    // Yerel önbelleği güncelle
    for (auto& s : m_sessions)
        if (s.sessionId == sessionId) { s.volume = volume; break; }

    return SUCCEEDED(hr);
}

bool SessionManager::SetSessionMute(const std::wstring& sessionId, bool mute)
{
    auto it = m_sessionControls.find(sessionId);
    if (it == m_sessionControls.end()) return false;

    ISimpleAudioVolume* pVol = nullptr;
    if (FAILED(it->second->QueryInterface(__uuidof(ISimpleAudioVolume),
                                           reinterpret_cast<void**>(&pVol))))
        return false;

    HRESULT hr = pVol->SetMute(mute ? TRUE : FALSE, nullptr);
    pVol->Release();

    for (auto& s : m_sessions)
        if (s.sessionId == sessionId) { s.isMuted = mute; break; }

    return SUCCEEDED(hr);
}

// ─────────────────────────────────────────────
// IAudioSessionNotification — yeni uygulama açıldı
// ─────────────────────────────────────────────

HRESULT STDMETHODCALLTYPE SessionManager::OnSessionCreated(IAudioSessionControl* /*pNewSession*/)
{
    // Listeyi yenile; UI thread'i yoksa basit refresh yeterli
    RefreshSessions();
    return S_OK;
}

// ─────────────────────────────────────────────
// Yardımcılar
// ─────────────────────────────────────────────

void SessionManager::ClearSessionControls()
{
    for (auto& [id, ctrl] : m_sessionControls)
        ctrl->Release();
    m_sessionControls.clear();
}

void SessionManager::NotifyChanged()
{
    if (m_onChanged) m_onChanged(m_sessions);
}

std::wstring SessionManager::GetProcessName(DWORD pid) const
{
    if (pid == 0) return L"Sistem";

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return L"Bilinmeyen";

    wchar_t path[MAX_PATH] = {};
    DWORD size = MAX_PATH;
    QueryFullProcessImageNameW(hProc, 0, path, &size);
    CloseHandle(hProc);

    std::wstring full = path;
    auto pos = full.rfind(L'\\');
    return (pos != std::wstring::npos) ? full.substr(pos + 1) : full;
}

std::wstring SessionManager::GetProcessIconPath(DWORD pid) const
{
    if (pid == 0) return L"";

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return L"";

    wchar_t path[MAX_PATH] = {};
    DWORD size = MAX_PATH;
    QueryFullProcessImageNameW(hProc, 0, path, &size);
    CloseHandle(hProc);

    // Exe yolu = ikon kaynağı (UI Aşama 6'da ExtractIconEx ile kullanacak)
    return path;
}

// ─────────────────────────────────────────────
// IUnknown
// ─────────────────────────────────────────────

HRESULT STDMETHODCALLTYPE SessionManager::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == nullptr) return E_POINTER;
    if (riid == IID_IUnknown || riid == __uuidof(IAudioSessionNotification))
    {
        *ppv = static_cast<IAudioSessionNotification*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE SessionManager::Release()
{
    LONG ref = InterlockedDecrement(&m_ref);
    return static_cast<ULONG>(ref < 0 ? 0 : ref);
}



