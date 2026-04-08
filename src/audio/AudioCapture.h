#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <memory>
#include <string>
#include "SharedBuffer.h"

// WASAPI Loopback Capture
// Sistemin varsayılan ses çıkış cihazından ses akışını yakalar.
// Yakalanan veri SharedBuffer'a yazılır; render thread'leri oradan okur.
class AudioCapture
{
public:
    AudioCapture();
    ~AudioCapture();

    // Capture'ı başlatır.
    // Başarılıysa true döner, shared buffer hazır hale gelir.
    bool Start();

    // Capture'ı durdurur ve tüm COM nesnelerini serbest bırakır.
    void Stop();

    bool IsRunning() const { return m_running; }

    // Ses format bilgisi — Start() başarıyla çağrıldıktan sonra geçerli
    // Sahiplik AudioCapture'dadır, dışarıdan release etme
    const WAVEFORMATEX* GetFormat() const { return m_pwfx; }

    // Paylaşımlı ring buffer — render thread'leri buradan okur
    // Start() çağrılmadan önce nullptr döner
    SharedBuffer* GetSharedBuffer() const { return m_sharedBuffer.get(); }

    // Hata mesajı — Start() false döndüğünde nedeni açıklar
    const std::wstring& GetLastError() const { return m_lastError; }

    // Loopback capture yapılan endpoint ID'si — echo engeli için SyncRenderers'ta atlanır
    const std::wstring& GetCapturedEndpointId() const { return m_capturedEndpointId; }

private:
    IMMDeviceEnumerator*  m_pEnumerator    = nullptr;
    IMMDevice*            m_pDevice        = nullptr;
    IAudioClient*         m_pAudioClient   = nullptr;
    IAudioCaptureClient*  m_pCaptureClient = nullptr;
    WAVEFORMATEX*         m_pwfx           = nullptr;

    std::unique_ptr<SharedBuffer> m_sharedBuffer;

    volatile bool m_running  = false;
    HANDLE        m_hThread  = nullptr;
    HANDLE        m_hStop    = nullptr; // Event: durdurma sinyali

    std::wstring  m_lastError;
    std::wstring  m_capturedEndpointId; // Loopback alınan cihaz (echo önleme)

    static DWORD WINAPI CaptureThread(LPVOID pParam);
    void CaptureLoop();

    void Cleanup();
    void SetError(const wchar_t* msg) { m_lastError = msg; }
};

