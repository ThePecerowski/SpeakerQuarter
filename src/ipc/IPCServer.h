#pragma once
#include <windows.h>
#include <string>
#include <thread>
#include <atomic>

class AudioEngine;

// Named Pipe IPC sunucusu.
// CLI (qtr) ile iletisim saglar.
//
// Pipe adi : \\.\pipe\SpeakerQuarterIPC
// Protokol : tek satir JSON istek -> tek satir JSON yanit (newline ile bitisik)
//
// Desteklenen komutlar:
//   GET_DEVICES    -> cihaz listesini dondurur
//   GET_STATUS     -> motor durumunu dondurur
//   START_ENGINE   -> motoru baslatir (main thread'e iletilir)
//   STOP_ENGINE    -> motoru durdurur (main thread'e iletilir)
//   BAND <index>   -> 1-bazli indekse gore cihazi engeller
//   UNBAN <index>  -> 1-bazli indekse gore engeli kaldirir

#define WM_IPC_START_ENGINE  (WM_APP + 20)
#define WM_IPC_STOP_ENGINE   (WM_APP + 21)
#define WM_IPC_BAND          (WM_APP + 22)
#define WM_IPC_UNBAN         (WM_APP + 23)

class IPCServer
{
public:
    static constexpr const wchar_t* PIPE_NAME = L"\\\\.\\pipe\\SpeakerQuarterIPC";

    IPCServer();
    ~IPCServer();

    void SetEngine(AudioEngine* engine) { m_engine = engine; }
    void SetMainHwnd(HWND hwnd)         { m_mainHwnd = hwnd; }

    bool Start();
    void Stop();

private:
    void        ServerThread();
    void        HandleClient(HANDLE hPipe);
    std::string ProcessRequest(const std::string& line);

    // Komut isleyicileri
    std::string CmdGetDevices();
    std::string CmdGetStatus();
    std::string CmdStartEngine();
    std::string CmdStopEngine();
    std::string CmdBand(int index);
    std::string CmdUnban(int index);

    // Yardimcilar
    static std::string WideToUtf8(const std::wstring& ws);
    static std::string JsonEscapeStr(const std::string& s);
    static std::string OkResponse(const std::string& body);
    static std::string ErrResponse(const std::string& msg);

    AudioEngine*      m_engine   = nullptr;
    HWND              m_mainHwnd = nullptr;
    std::thread       m_thread;
    std::atomic<bool> m_running{ false };
    HANDLE            m_stopEvent = nullptr;
};
