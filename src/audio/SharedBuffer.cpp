#include "SharedBuffer.h"
#include <algorithm>
#include <cassert>

SharedBuffer::SharedBuffer(UINT32 capacityFrames, UINT32 frameSize)
    : m_capacityFrames(capacityFrames)
    , m_frameSize(frameSize)
    , m_buffer(static_cast<size_t>(capacityFrames) * frameSize, 0)
{
    InitializeCriticalSection(&m_cs);
}

// ─────────────────────────────────────────────
// Reader Yönetimi
// ─────────────────────────────────────────────

UINT32 SharedBuffer::RegisterReader()
{
    EnterCriticalSection(&m_cs);
    for (UINT32 i = 0; i < MAX_READERS; ++i)
    {
        if (!m_readers[i].active)
        {
            // Yeni reader mevcut yazma pozisyonundan başlasın
            m_readers[i].readPos = m_writePos;
            m_readers[i].active  = true;
            LeaveCriticalSection(&m_cs);
            return i;
        }
    }
    LeaveCriticalSection(&m_cs);
    return UINT32_MAX; // Slot dolu
}

void SharedBuffer::UnregisterReader(UINT32 readerId)
{
    if (readerId >= MAX_READERS) return;
    EnterCriticalSection(&m_cs);
    m_readers[readerId].active = false;
    LeaveCriticalSection(&m_cs);
}

// ─────────────────────────────────────────────
// Yazma (Capture Thread)
// ─────────────────────────────────────────────

void SharedBuffer::Write(const BYTE* frames, UINT32 frameCount)
{
    if (!frames || frameCount == 0) return;

    EnterCriticalSection(&m_cs);

    for (UINT32 i = 0; i < frameCount; ++i)
    {
        UINT32 slot = m_writePos % m_capacityFrames;
        std::memcpy(m_buffer.data() + static_cast<size_t>(slot) * m_frameSize,
                    frames + static_cast<size_t>(i) * m_frameSize,
                    m_frameSize);
        m_writePos++;

        // Overrun: yazan okuyucuyu geçtiyse okuyucuyu ileri al (en az 1 frame aralık bırak)
        for (UINT32 r = 0; r < MAX_READERS; ++r)
        {
            if (!m_readers[r].active) continue;
            UINT32 available = m_writePos - m_readers[r].readPos;
            if (available > m_capacityFrames)
                m_readers[r].readPos = m_writePos - m_capacityFrames;
        }
    }

    LeaveCriticalSection(&m_cs);
}

// ─────────────────────────────────────────────
// Okuma (Render Thread'leri)
// ─────────────────────────────────────────────

UINT32 SharedBuffer::AvailableFrames(UINT32 readerId) const
{
    if (readerId >= MAX_READERS || !m_readers[readerId].active) return 0;
    UINT32 avail = m_writePos - m_readers[readerId].readPos;
    return (avail > m_capacityFrames) ? m_capacityFrames : avail;
}

UINT32 SharedBuffer::Read(UINT32 readerId, BYTE* outFrames, UINT32 requestedFrames)
{
    if (readerId >= MAX_READERS || !m_readers[readerId].active || !outFrames)
        return 0;

    EnterCriticalSection(&m_cs);

    UINT32 available = m_writePos - m_readers[readerId].readPos;
    if (available > m_capacityFrames)
    {
        // Okuyucu geride kalmış — ileri al
        m_readers[readerId].readPos = m_writePos - m_capacityFrames;
        available = m_capacityFrames;
    }

    UINT32 toRead = (requestedFrames < available) ? requestedFrames : available;

    for (UINT32 i = 0; i < toRead; ++i)
    {
        UINT32 slot = m_readers[readerId].readPos % m_capacityFrames;
        std::memcpy(outFrames + static_cast<size_t>(i) * m_frameSize,
                    m_buffer.data() + static_cast<size_t>(slot) * m_frameSize,
                    m_frameSize);
        m_readers[readerId].readPos++;
    }

    LeaveCriticalSection(&m_cs);
    return toRead;
}
