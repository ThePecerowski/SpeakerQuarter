#include "AudioCapture.h"
#include <mmdeviceapi.h>
#include <audioclient.h>

// ~30ms buffer boyutu (100ns biriminde: 300000 hns)
static constexpr REFERENCE_TIME BUFFER_DURATION_HNS = 3000000; // 300ms — loopback için daha büyük buffer

AudioCapture::AudioCapture() = default;

AudioCapture::~AudioCapture()
{
    Stop();
}

// ─────────────────────────────────────────────
// Start — WASAPI Loopback Capture Başlatma
// ─────────────────────────────────────────────

bool AudioCapture::Start()
{
    if (m_running) return true;

    // Durdurma event'i oluştur
    m_hStop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!m_hStop) { SetError(L"Stop event oluşturulamadı."); return false; }

    // 1. IMMDeviceEnumerator
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                  __uuidof(IMMDeviceEnumerator),
                                  reinterpret_cast<void**>(&m_pEnumerator));
    if (FAILED(hr)) { SetError(L"IMMDeviceEnumerator oluşturulamadı."); Cleanup(); return false; }

    // 2. Varsayılan render (ses çıkış) cihazını al
    hr = m_pEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, &m_pDevice);
    if (FAILED(hr)) { SetError(L"Varsayılan ses çıkış cihazı alınamadı."); Cleanup(); return false; }

    // Endpoint ID'yi sakla — SyncRenderers echo döngüsü engeli için kullanır
    {
        LPWSTR pwId = nullptr;
        if (SUCCEEDED(m_pDevice->GetId(&pwId)) && pwId)
        {
            m_capturedEndpointId = pwId;
            CoTaskMemFree(pwId);
        }
    }

    // 3. IAudioClient aktif et
    hr = m_pDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                             reinterpret_cast<void**>(&m_pAudioClient));
    if (FAILED(hr)) { SetError(L"IAudioClient aktif edilemedi."); Cleanup(); return false; }

    // 4. Cihaz mix formatını al (uygulanan format)
    hr = m_pAudioClient->GetMixFormat(&m_pwfx);
    if (FAILED(hr)) { SetError(L"Mix formatı alınamadı."); Cleanup(); return false; }

    // 5. Loopback modunda başlat
    //    AUDCLNT_STREAMFLAGS_LOOPBACK: render cihazından capture yap
    //    AUDCLNT_STREAMFLAGS_EVENTCALLBACK: event-driven mod (daha düşük gecikme)
    hr = m_pAudioClient->Initialize(
        AUDCLNT_SHAREMODE_SHARED,
        AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
        BUFFER_DURATION_HNS,
        0,
        m_pwfx,
        nullptr);

    if (hr == AUDCLNT_E_WRONG_ENDPOINT_TYPE)
    {
        // Bazı sistemlerde loopback + eventcallback desteklenmez — event'siz dene
        hr = m_pAudioClient->Initialize(
            AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_LOOPBACK,
            BUFFER_DURATION_HNS,
            0,
            m_pwfx,
            nullptr);
    }

    if (FAILED(hr)) { SetError(L"IAudioClient Initialize başarısız."); Cleanup(); return false; }

    // 6. Event-driven modda buffer event'i ayarla (başarılıysa)
    //    Event-driven olmayan modda bu adım atlanır
    HANDLE hBufferEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (hBufferEvent)
    {
        HRESULT hrEvent = m_pAudioClient->SetEventHandle(hBufferEvent);
        if (FAILED(hrEvent))
        {
            CloseHandle(hBufferEvent);
            hBufferEvent = nullptr;
        }
    }

    // 7. IAudioCaptureClient al
    hr = m_pAudioClient->GetService(__uuidof(IAudioCaptureClient),
                                    reinterpret_cast<void**>(&m_pCaptureClient));
    if (FAILED(hr)) { SetError(L"IAudioCaptureClient alınamadı."); Cleanup(); return false; }

    // 8. SharedBuffer oluştur
    //    ~50ms lık buffer: sampleRate * 0.05 frame
    UINT32 framesFor50ms = static_cast<UINT32>(m_pwfx->nSamplesPerSec * 50 / 1000);
    UINT32 frameSize     = m_pwfx->nBlockAlign;
    m_sharedBuffer = std::make_unique<SharedBuffer>(framesFor50ms, frameSize);

    // 9. Stream'i başlat
    hr = m_pAudioClient->Start();
    if (FAILED(hr)) { SetError(L"IAudioClient Start başarısız."); Cleanup(); return false; }

    // 10. Capture thread'ini başlat
    m_running = true;
    m_hThread = CreateThread(nullptr, 0, CaptureThread, this, 0, nullptr);
    if (!m_hThread)
    {
        m_running = false;
        SetError(L"Capture thread oluşturulamadı.");
        Cleanup();
        return false;
    }

    return true;
}

// ─────────────────────────────────────────────
// Stop
// ─────────────────────────────────────────────

void AudioCapture::Stop()
{
    if (!m_running && !m_hThread) return;

    m_running = false;

    if (m_hStop) SetEvent(m_hStop); // Thread'e dur sinyali

    if (m_hThread)
    {
        WaitForSingleObject(m_hThread, 5000);
        CloseHandle(m_hThread);
        m_hThread = nullptr;
    }

    if (m_pAudioClient) m_pAudioClient->Stop();
    Cleanup();
}

void AudioCapture::Cleanup()
{
    if (m_pCaptureClient) { m_pCaptureClient->Release(); m_pCaptureClient = nullptr; }
    if (m_pAudioClient)   { m_pAudioClient->Release();   m_pAudioClient   = nullptr; }
    if (m_pDevice)        { m_pDevice->Release();         m_pDevice        = nullptr; }
    if (m_pEnumerator)    { m_pEnumerator->Release();     m_pEnumerator    = nullptr; }
    if (m_pwfx)           { CoTaskMemFree(m_pwfx);        m_pwfx           = nullptr; }
    if (m_hStop)          { CloseHandle(m_hStop);         m_hStop          = nullptr; }
}

// ─────────────────────────────────────────────
// Capture Thread
// ─────────────────────────────────────────────

DWORD WINAPI AudioCapture::CaptureThread(LPVOID pParam)
{
    auto* self = static_cast<AudioCapture*>(pParam);
    // Thread'in COM bağlamını başlat (MULTITHREADED)
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    self->CaptureLoop();
    CoUninitialize();
    return 0;
}

void AudioCapture::CaptureLoop()
{
    // Loopback capture döngüsü
    // WASAPI loopback'te ses yokken GetBuffer AUDCLNT_S_BUFFER_EMPTY döner,
    // bu durumda kısa süre bekleyip tekrar deniyoruz.
    static constexpr DWORD SLEEP_MS = 10;

    while (m_running)
    {
        // Durdurma sinyali var mı?
        if (WaitForSingleObject(m_hStop, 0) == WAIT_OBJECT_0) break;

        UINT32 packetSize = 0;
        HRESULT hr = m_pCaptureClient->GetNextPacketSize(&packetSize);
        if (FAILED(hr)) break; // Cihaz kayboldu, döngüden çık

        while (packetSize > 0 && m_running)
        {
            BYTE*  pData       = nullptr;
            UINT32 numFrames   = 0;
            DWORD  dwFlags     = 0;

            hr = m_pCaptureClient->GetBuffer(&pData, &numFrames, &dwFlags, nullptr, nullptr);
            if (FAILED(hr)) goto exit_loop;

            // AUDCLNT_BUFFERFLAGS_SILENT: sessizlik paketi — sıfır yaz
            if (dwFlags & AUDCLNT_BUFFERFLAGS_SILENT)
            {
                // Sıfır ses verisi üret (sessizlik)
                UINT32 frameSize  = m_pwfx ? m_pwfx->nBlockAlign : 4;
                UINT32 totalBytes = numFrames * frameSize;
                std::vector<BYTE> silence(totalBytes, 0);
                if (m_sharedBuffer) m_sharedBuffer->Write(silence.data(), numFrames);
            }
            else
            {
                if (m_sharedBuffer && pData)
                    m_sharedBuffer->Write(pData, numFrames);
            }

            m_pCaptureClient->ReleaseBuffer(numFrames);

            hr = m_pCaptureClient->GetNextPacketSize(&packetSize);
            if (FAILED(hr)) goto exit_loop;
        }

        Sleep(SLEEP_MS); // CPU'yu boşalt
    }

exit_loop:
    m_running = false;
}

