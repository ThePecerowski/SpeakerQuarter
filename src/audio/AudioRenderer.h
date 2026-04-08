#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <string>
#include <atomic>
#include "SharedBuffer.h"

// WASAPI Render
// Belirtilen ses çıkış cihazına SharedBuffer'dan okunan sesi gönderir.
// Her hedef cihaz için bir AudioRenderer nesnesi oluşturulur.
class AudioRenderer
{
public:
    // endpointId: DeviceManager'dan alınan benzersiz endpoint tanımlayıcısı
    explicit AudioRenderer(const std::wstring& endpointId);
    ~AudioRenderer();

    // Renderer'ı başlatır.
    // sharedBuffer : AudioCapture'ın ürettiği ring buffer
    // sourceFormat : Capture'ın ses formatı (uyumluluk kontrolü için)
    // Başarılıysa true döner.
    bool Start(SharedBuffer* sharedBuffer, const WAVEFORMATEX* sourceFormat);

    // Renderer'ı durdurur ve COM nesnelerini serbest bırakır.
    void Stop();

    bool IsRunning() const { return m_running.load(); }

    // Cihaz ses seviyesi çarpanı [0.0 - 1.0]
    // Render thread'inden thread-safe okunur.
    void  SetVolume(float volume);
    float GetVolume() const { return m_volume.load(); }

    const std::wstring& GetEndpointId() const { return m_endpointId; }

    // Hata mesajı — Start() false döndüğünde nedeni açıklar
    const std::wstring& GetLastError() const { return m_lastError; }

private:
    std::wstring m_endpointId;

    IMMDeviceEnumerator* m_pEnumerator   = nullptr;
    IMMDevice*           m_pDevice       = nullptr;
    IAudioClient*        m_pAudioClient  = nullptr;
    IAudioRenderClient*  m_pRenderClient = nullptr;
    WAVEFORMATEX*        m_pwfx          = nullptr; // Render cihazının mix formatı

    SharedBuffer*        m_sharedBuffer  = nullptr; // Dışarıdan verilir, sahiplik yok
    UINT32               m_readerId      = UINT32_MAX;

    UINT32               m_renderFrameSize = 0; // Render cihazının frame boyutu
    UINT32               m_srcFrameSize    = 0; // Capture frame boyutu

    std::atomic<float>   m_volume { 1.0f };
    std::atomic<bool>    m_running { false };
    HANDLE               m_hThread = nullptr;
    HANDLE               m_hStop   = nullptr;

    std::wstring         m_lastError;

    static DWORD WINAPI  RenderThread(LPVOID pParam);
    void                 RenderLoop();

    // float32 stereo ses verisine volume çarpanı uygular (in-place)
    void ApplyVolume(BYTE* data, UINT32 frameCount, UINT32 frameSize, float vol) const;

    void Cleanup();
    void SetError(const wchar_t* msg) { m_lastError = msg; }
};

