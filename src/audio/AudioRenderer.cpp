#include "AudioRenderer.h"
#include <mmdeviceapi.h>
#include <cstring>
#include <cmath>
#include <vector>

static constexpr REFERENCE_TIME BUFFER_DURATION_HNS = 3000000; // 300ms

AudioRenderer::AudioRenderer(const std::wstring& endpointId)
    : m_endpointId(endpointId)
{
}

AudioRenderer::~AudioRenderer()
{
    Stop();
}

// ─────────────────────────────────────────────
// Start — WASAPI Render Başlatma
// ─────────────────────────────────────────────

bool AudioRenderer::Start(SharedBuffer* sharedBuffer, const WAVEFORMATEX* sourceFormat)
{
    if (m_running.load()) return true;
    if (!sharedBuffer || !sourceFormat)
    {
        SetError(L"Geçersiz sharedBuffer veya sourceFormat.");
        return false;
    }

    m_sharedBuffer = sharedBuffer;
    m_srcFrameSize = sourceFormat->nBlockAlign;

    // Durdurma event'i
    m_hStop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!m_hStop) { SetError(L"Stop event oluşturulamadı."); return false; }

    // 1. IMMDeviceEnumerator
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                  __uuidof(IMMDeviceEnumerator),
                                  reinterpret_cast<void**>(&m_pEnumerator));
    if (FAILED(hr)) { SetError(L"IMMDeviceEnumerator oluşturulamadı."); Cleanup(); return false; }

    // 2. Endpoint ID'den cihazı al
    hr = m_pEnumerator->GetDevice(m_endpointId.c_str(), &m_pDevice);
    if (FAILED(hr)) { SetError(L"Cihaz bulunamadı (endpoint ID geçersiz olabilir)."); Cleanup(); return false; }

    // 3. IAudioClient aktif et
    hr = m_pDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                             reinterpret_cast<void**>(&m_pAudioClient));
    if (FAILED(hr)) { SetError(L"IAudioClient aktif edilemedi."); Cleanup(); return false; }

    // 4. Render cihazının mix formatını al
    hr = m_pAudioClient->GetMixFormat(&m_pwfx);
    if (FAILED(hr)) { SetError(L"Mix formatı alınamadı."); Cleanup(); return false; }

    m_renderFrameSize = m_pwfx->nBlockAlign;

    // 5. IAudioClient'ı shared modda başlat (render)
    hr = m_pAudioClient->Initialize(
        AUDCLNT_SHAREMODE_SHARED,
        0, // flag yok — standard render
        BUFFER_DURATION_HNS,
        0,
        m_pwfx,
        nullptr);
    if (FAILED(hr)) { SetError(L"IAudioClient Initialize başarısız."); Cleanup(); return false; }

    // 6. IAudioRenderClient al
    hr = m_pAudioClient->GetService(__uuidof(IAudioRenderClient),
                                    reinterpret_cast<void**>(&m_pRenderClient));
    if (FAILED(hr)) { SetError(L"IAudioRenderClient alınamadı."); Cleanup(); return false; }

    // 7. SharedBuffer'a reader olarak kayıt ol
    m_readerId = m_sharedBuffer->RegisterReader();
    if (m_readerId == UINT32_MAX)
    {
        SetError(L"SharedBuffer reader slotu dolu (MAX_READERS aşıldı).");
        Cleanup();
        return false;
    }

    // 8. Stream'i başlat
    hr = m_pAudioClient->Start();
    if (FAILED(hr)) { SetError(L"IAudioClient Start başarısız."); Cleanup(); return false; }

    // 9. Render thread'i başlat
    m_running.store(true);
    m_hThread = CreateThread(nullptr, 0, RenderThread, this, 0, nullptr);
    if (!m_hThread)
    {
        m_running.store(false);
        SetError(L"Render thread oluşturulamadı.");
        Cleanup();
        return false;
    }

    return true;
}

// ─────────────────────────────────────────────
// Stop
// ─────────────────────────────────────────────

void AudioRenderer::Stop()
{
    if (!m_running.load() && !m_hThread) return;

    m_running.store(false);
    if (m_hStop) SetEvent(m_hStop);

    if (m_hThread)
    {
        WaitForSingleObject(m_hThread, 5000);
        CloseHandle(m_hThread);
        m_hThread = nullptr;
    }

    if (m_pAudioClient) m_pAudioClient->Stop();

    if (m_sharedBuffer && m_readerId != UINT32_MAX)
    {
        m_sharedBuffer->UnregisterReader(m_readerId);
        m_readerId = UINT32_MAX;
    }

    Cleanup();
}

void AudioRenderer::Cleanup()
{
    if (m_pRenderClient) { m_pRenderClient->Release(); m_pRenderClient = nullptr; }
    if (m_pAudioClient)  { m_pAudioClient->Release();  m_pAudioClient  = nullptr; }
    if (m_pDevice)       { m_pDevice->Release();        m_pDevice       = nullptr; }
    if (m_pEnumerator)   { m_pEnumerator->Release();    m_pEnumerator   = nullptr; }
    if (m_pwfx)          { CoTaskMemFree(m_pwfx);       m_pwfx          = nullptr; }
    if (m_hStop)         { CloseHandle(m_hStop);        m_hStop         = nullptr; }
}

// ─────────────────────────────────────────────
// Ses Seviyesi
// ─────────────────────────────────────────────

void AudioRenderer::SetVolume(float volume)
{
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    m_volume.store(volume);
}

// ─────────────────────────────────────────────
// Volume Uygulama — float32 IEEE formatı
// WASAPI shared mod genellikle float32 kullanır.
// int16 formatı için oranlı dönüşüm yapılır.
// ─────────────────────────────────────────────

void AudioRenderer::ApplyVolume(BYTE* data, UINT32 frameCount, UINT32 frameSize, float vol) const
{
    if (vol >= 0.9999f) return; // 1.0'da işlem yapmaya gerek yok

    // Float32 format (IEEE 754) — en yaygın WASAPI shared-mode formatı
    if (m_pwfx && m_pwfx->wBitsPerSample == 32)
    {
        UINT32 totalSamples = frameCount * m_pwfx->nChannels;
        float* samples = reinterpret_cast<float*>(data);
        for (UINT32 i = 0; i < totalSamples; ++i)
            samples[i] *= vol;
    }
    // Int16 format
    else if (m_pwfx && m_pwfx->wBitsPerSample == 16)
    {
        UINT32 totalSamples = frameCount * m_pwfx->nChannels;
        int16_t* samples = reinterpret_cast<int16_t*>(data);
        for (UINT32 i = 0; i < totalSamples; ++i)
        {
            int32_t v = static_cast<int32_t>(static_cast<float>(samples[i]) * vol);
            if (v >  32767) v =  32767;
            if (v < -32768) v = -32768;
            samples[i] = static_cast<int16_t>(v);
        }
    }
    // Diğer formatlar: işlem yapılmaz (sessizce geçilir)
    (void)frameSize;
}

// ─────────────────────────────────────────────
// Render Thread
// ─────────────────────────────────────────────

DWORD WINAPI AudioRenderer::RenderThread(LPVOID pParam)
{
    auto* self = static_cast<AudioRenderer*>(pParam);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    self->RenderLoop();
    CoUninitialize();
    return 0;
}

void AudioRenderer::RenderLoop()
{
    // Toplam render buffer boyutunu al
    UINT32 bufferFrameCount = 0;
    if (FAILED(m_pAudioClient->GetBufferSize(&bufferFrameCount))) return;

    // Geçici okuma tamponu — render cihazının frame boyutunda
    std::vector<BYTE> tmpBuf;

    while (m_running.load())
    {
        if (WaitForSingleObject(m_hStop, 0) == WAIT_OBJECT_0) break;

        // Boş render slot sayısını hesapla
        UINT32 numPadding = 0;
        HRESULT hr = m_pAudioClient->GetCurrentPadding(&numPadding);
        if (FAILED(hr)) break;

        UINT32 framesToWrite = bufferFrameCount - numPadding;
        if (framesToWrite == 0)
        {
            Sleep(5);
            continue;
        }

        // Render client'tan yazma alanı al
        BYTE* pRenderData = nullptr;
        hr = m_pRenderClient->GetBuffer(framesToWrite, &pRenderData);
        if (FAILED(hr)) break;

        DWORD flags = 0;

        // SharedBuffer'dan veri oku
        // Capture ve render frameSize aynıysa doğrudan, farklıysa silence
        if (m_sharedBuffer && m_readerId != UINT32_MAX
            && m_renderFrameSize == m_srcFrameSize)
        {
            UINT32 available = m_sharedBuffer->AvailableFrames(m_readerId);

            if (available >= framesToWrite)
            {
                tmpBuf.resize(static_cast<size_t>(framesToWrite) * m_renderFrameSize);
                m_sharedBuffer->Read(m_readerId, tmpBuf.data(), framesToWrite);

                float vol = m_volume.load();
                ApplyVolume(tmpBuf.data(), framesToWrite, m_renderFrameSize, vol);
                std::memcpy(pRenderData, tmpBuf.data(),
                            static_cast<size_t>(framesToWrite) * m_renderFrameSize);
            }
            else
            {
                // Yeterli veri yok — sessizlik (underrun koruması)
                flags = AUDCLNT_BUFFERFLAGS_SILENT;
            }
        }
        else
        {
            // Format uyuşmazlığı veya buffer yoksa sessizlik
            flags = AUDCLNT_BUFFERFLAGS_SILENT;
        }

        m_pRenderClient->ReleaseBuffer(framesToWrite, flags);

        Sleep(5); // CPU'yu boşalt (~5ms periyot)
    }

    m_running.store(false);
}

