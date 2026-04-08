#pragma once
#include <windows.h>
#include <vector>
#include <cstdint>
#include <cstring>

// Thread-safe ring buffer — mutex korumalı
// Capture thread yazar, N adet render thread bağımsız okur.
//
// Her render thread kendi okuma pozisyonunu (reader index) tutar.
// Buffer dolduğunda en eski veri üzerine yazılır (overwrite).
// Gecikme öncelikli tasarım: overrun durumunda okuyucu ileri alınır.

static constexpr UINT32 MAX_READERS = 8; // Maksimum eş zamanlı render thread sayısı

class SharedBuffer
{
public:
    // capacity: toplam tutulacak ses çerçevesi (frame) sayısı
    // frameSize: bir frame'in bayt cinsinden boyutu (kanalSayısı * bitDerinliği/8)
    explicit SharedBuffer(UINT32 capacityFrames, UINT32 frameSize);
    ~SharedBuffer() = default;

    // Yazma: capture thread tarafından çağrılır
    // frames: yazılacak ses verisi, frameCount: frame sayısı
    void Write(const BYTE* frames, UINT32 frameCount);

    // Okuma: render thread tarafından çağrılır
    // readerId: 0..MAX_READERS-1 arası benzersiz kimlik
    // outFrames: okunacak frame sayısı kadar yer ayrılmış buffer
    // Dönen değer: gerçekte okunan frame sayısı
    UINT32 Read(UINT32 readerId, BYTE* outFrames, UINT32 requestedFrames);

    // Mevcut okunabilir frame sayısı (belirli bir reader için)
    UINT32 AvailableFrames(UINT32 readerId) const;

    // Reader'ı kayıt et — okumadan önce çağrılmalı
    // Dönen değer: atanan readerId (0..MAX_READERS-1), hata durumunda UINT32_MAX
    UINT32 RegisterReader();

    // Reader'ı serbest bırak
    void UnregisterReader(UINT32 readerId);

    UINT32 GetFrameSize()       const { return m_frameSize; }
    UINT32 GetCapacityFrames()  const { return m_capacityFrames; }

private:
    UINT32              m_capacityFrames;
    UINT32              m_frameSize;
    std::vector<BYTE>   m_buffer;        // kapasita * frameSize bayt

    // Yazma pozisyonu (frame indeksi, dairesel)
    volatile UINT32     m_writePos = 0;

    // Her reader için okuma pozisyonu ve aktiflik durumu
    struct ReaderSlot
    {
        volatile UINT32 readPos = 0;
        volatile bool   active  = false;
    };
    ReaderSlot m_readers[MAX_READERS] = {};

    CRITICAL_SECTION m_cs;

    // İç yardımcı: frame indeksini buffer'a bayt offsetine çevirir
    BYTE*       FramePtr(UINT32 frameIdx)
                { return m_buffer.data() + (frameIdx % m_capacityFrames) * m_frameSize; }
    const BYTE* FramePtr(UINT32 frameIdx) const
                { return m_buffer.data() + (frameIdx % m_capacityFrames) * m_frameSize; }
};
