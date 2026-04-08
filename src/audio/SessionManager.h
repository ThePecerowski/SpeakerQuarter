#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <string>
#include <vector>
#include <map>
#include <functional>

// Çalışan uygulama ses oturumu bilgisi
struct AudioSession
{
    std::wstring  sessionId;    // IAudioSessionControl2'den alınan benzersiz ID
    std::wstring  displayName;  // Uygulama adı (gerçek ad bulunamazsa exe adı)
    std::wstring  iconPath;     // İkon dosyası yolu (varsa)
    DWORD         processId;    // PID (0 = sistem/global oturum)
    float         volume;       // Oturumun mevcut ses seviyesi [0.0 - 1.0]
    bool          isMuted;      // Mute durumu
};

// IAudioSessionManager2 üzerinden uygulama ses oturumlarını yönetir.
// Yaklaşım A: Genel loopback capture + uygulama bazlı Windows ses seviyesi ayarı.
// (Per-session routing Windows'ta desteklenmediğinden uygulama sesi Windows üzerinden ayarlanır.)
class SessionManager : public IAudioSessionNotification
{
public:
    using OnSessionsChangedCallback = std::function<void(const std::vector<AudioSession>&)>;

    SessionManager();
    ~SessionManager();

    // Varsayılan render cihazı üzerinden SessionManager'ı başlatır ve oturumları listeler.
    bool Init();

    // Oturum listesini Windows'tan yeniler.
    bool RefreshSessions();

    const std::vector<AudioSession>& GetSessions() const { return m_sessions; }

    // Belirli bir oturumun ses seviyesini Windows üzerinden ayarlar [0.0 - 1.0]
    bool SetSessionVolume(const std::wstring& sessionId, float volume);

    // Belirli bir oturumu mute / unmute yapar
    bool SetSessionMute(const std::wstring& sessionId, bool mute);

    // Oturum listesi değiştiğinde UI'yı haberdar eder
    void SetOnSessionsChanged(OnSessionsChangedCallback cb) { m_onChanged = std::move(cb); }

    // IAudioSessionNotification — yeni oturum açıldığında çağrılır
    HRESULT STDMETHODCALLTYPE OnSessionCreated(IAudioSessionControl* pNewSession) override;

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override;
    ULONG   STDMETHODCALLTYPE AddRef()  override { return InterlockedIncrement(&m_ref); }
    ULONG   STDMETHODCALLTYPE Release() override;

private:
    IMMDeviceEnumerator*      m_pEnumerator     = nullptr;
    IMMDevice*                m_pDevice         = nullptr;
    IAudioSessionManager2*    m_pSessionManager = nullptr;
    std::vector<AudioSession> m_sessions;
    OnSessionsChangedCallback m_onChanged;
    LONG                      m_ref = 1;

    // sessionId → IAudioSessionControl2* (ses seviyesi ayarlamak için saklanır)
    std::map<std::wstring, IAudioSessionControl2*> m_sessionControls;

    void ClearSessionControls();
    void NotifyChanged();
    std::wstring GetProcessName(DWORD pid) const;
    std::wstring GetProcessIconPath(DWORD pid) const;
};

