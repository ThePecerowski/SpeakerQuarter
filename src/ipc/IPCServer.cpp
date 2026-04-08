#include "IPCServer.h"
#include "../audio/AudioEngine.h"

#include <sstream>
#include <vector>
#include <string>

// --------------------------------------------------------------------------
// Yardimci: std::wstring -> UTF-8 std::string
// --------------------------------------------------------------------------
std::string IPCServer::WideToUtf8(const std::wstring& ws)
{
    if (ws.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string result(needed - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, &result[0], needed, nullptr, nullptr);
    return result;
}

// --------------------------------------------------------------------------
// Yardimci: JSON string icerisindeki ozel karakterleri escape eder
// --------------------------------------------------------------------------
std::string IPCServer::JsonEscapeStr(const std::string& s)
{
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s)
    {
        switch (c)
        {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n";  break;
        case '\r': out += "\\r";  break;
        case '\t': out += "\\t";  break;
        default:
            if (c < 0x20)
            {
                char buf[8];
                snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            }
            else
            {
                out += static_cast<char>(c);
            }
            break;
        }
    }
    return out;
}

std::string IPCServer::OkResponse(const std::string& body)
{
    return std::string("{\"ok\":true,") + body + "}";
}

std::string IPCServer::ErrResponse(const std::string& msg)
{
    return std::string("{\"ok\":false,\"error\":\"") + JsonEscapeStr(msg) + "\"}";
}

// --------------------------------------------------------------------------
// Kurucu / Yikici
// --------------------------------------------------------------------------
IPCServer::IPCServer()
{
    m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
}

IPCServer::~IPCServer()
{
    Stop();
    if (m_stopEvent) { CloseHandle(m_stopEvent); m_stopEvent = nullptr; }
}

// --------------------------------------------------------------------------
// Serveri baslatir: arkaplan thread'ini olusturur
// --------------------------------------------------------------------------
bool IPCServer::Start()
{
    if (m_running) return true;
    ResetEvent(m_stopEvent);
    m_running = true;
    m_thread  = std::thread(&IPCServer::ServerThread, this);
    return true;
}

// --------------------------------------------------------------------------
// Serveri durdurur
// --------------------------------------------------------------------------
void IPCServer::Stop()
{
    if (!m_running) return;
    m_running = false;
    SetEvent(m_stopEvent);

    // Bekleyen ConnectNamedPipe cagrisini kesmek icin bos bir client ac
    HANDLE hDummy = CreateFileW(PIPE_NAME, GENERIC_READ | GENERIC_WRITE,
                                0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (hDummy != INVALID_HANDLE_VALUE) CloseHandle(hDummy);

    if (m_thread.joinable()) m_thread.join();
}

// --------------------------------------------------------------------------
// Arkaplan thread: istemcileri sirali olarak kabul eder (senkron / blocking)
// --------------------------------------------------------------------------
void IPCServer::ServerThread()
{
    while (m_running)
    {
        HANDLE hPipe = CreateNamedPipeW(
            PIPE_NAME,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            1,      // max instances
            4096,   // out buffer
            4096,   // in buffer
            0,
            nullptr
        );

        if (hPipe == INVALID_HANDLE_VALUE) break;

        // Istemci baglantisini bekle (bloklayan cagri)
        // Stop() icerisinde dummy client acilarak bu cagri kisilir.
        BOOL connected = ConnectNamedPipe(hPipe, nullptr);
        DWORD err      = GetLastError();

        if (!connected && err != ERROR_PIPE_CONNECTED)
        {
            // Stop() dummy client'i — sadece temizle ve dongu
            DisconnectNamedPipe(hPipe);
            CloseHandle(hPipe);
            continue;
        }

        if (m_running) HandleClient(hPipe);

        DisconnectNamedPipe(hPipe);
        CloseHandle(hPipe);
    }
}

// --------------------------------------------------------------------------
// Tek bir istemci baglantisini isler
// --------------------------------------------------------------------------
void IPCServer::HandleClient(HANDLE hPipe)
{
    char  buf[4096] = {};
    DWORD bytesRead  = 0;

    // Bloklayan okuma: istemci veri gonderene kadar bekler
    BOOL ok = ReadFile(hPipe, buf, sizeof(buf) - 1, &bytesRead, nullptr);
    if (!ok || bytesRead == 0) return;

    buf[bytesRead] = '\0';

    // Satir sonu temizle
    std::string request(buf, bytesRead);
    while (!request.empty() && (request.back() == '\n' || request.back() == '\r'))
        request.pop_back();

    std::string response = ProcessRequest(request) + "\n";

    DWORD written = 0;
    WriteFile(hPipe, response.c_str(), static_cast<DWORD>(response.size()), &written, nullptr);
    FlushFileBuffers(hPipe);
}

// --------------------------------------------------------------------------
// Istegi parse eder ve ilgili komutu cagirip sonucu dondurur
// --------------------------------------------------------------------------
std::string IPCServer::ProcessRequest(const std::string& line)
{
    if (!m_engine) return ErrResponse("engine not ready");

    // Basit parse: {"cmd":"GET_DEVICES"} ya da {"cmd":"BAND","index":2}
    // cmd degerini manuel olarak cikar
    auto extractStr = [&](const std::string& key) -> std::string {
        std::string search = "\"" + key + "\":\"";
        auto pos = line.find(search);
        if (pos == std::string::npos) return {};
        pos += search.size();
        auto end = line.find('"', pos);
        return (end != std::string::npos) ? line.substr(pos, end - pos) : std::string{};
    };

    auto extractInt = [&](const std::string& key) -> int {
        std::string search = "\"" + key + "\":";
        auto pos = line.find(search);
        if (pos == std::string::npos) return -1;
        pos += search.size();
        try { return std::stoi(line.substr(pos)); } catch (...) { return -1; }
    };

    std::string cmd = extractStr("cmd");

    if (cmd == "GET_DEVICES")   return CmdGetDevices();
    if (cmd == "GET_STATUS")    return CmdGetStatus();
    if (cmd == "START_ENGINE")  return CmdStartEngine();
    if (cmd == "STOP_ENGINE")   return CmdStopEngine();
    if (cmd == "BAND")          return CmdBand(extractInt("index"));
    if (cmd == "UNBAN")         return CmdUnban(extractInt("index"));

    return ErrResponse("unknown command: " + cmd);
}

// --------------------------------------------------------------------------
// GET_DEVICES: Tum cihaz listesini dondurur
// --------------------------------------------------------------------------
std::string IPCServer::CmdGetDevices()
{
    DeviceManager& dm = m_engine->GetDeviceManager();

    // Cihaz listesi bosssa (motor henuz baslamadiysa) senkron olarak yukle
    if (dm.GetAllDevices().empty())
        dm.RefreshDevices();

    const auto& devices = dm.GetAllDevices();

    std::string arr;
    int index = 1;
    for (const auto& d : devices)
    {
        if (!arr.empty()) arr += ',';

        std::string name    = JsonEscapeStr(WideToUtf8(d.friendlyName));
        std::string mac     = JsonEscapeStr(WideToUtf8(d.macAddress));
        std::string blocked = d.isBlocked  ? "true" : "false";
        std::string active  = d.isActive   ? "true" : "false";
        std::string sel     = d.isSelected ? "true" : "false";

        arr += "{\"index\":" + std::to_string(index)
             + ",\"name\":\""    + name    + "\""
             + ",\"mac\":\""     + mac     + "\""
             + ",\"active\":"    + active
             + ",\"blocked\":"   + blocked
             + ",\"selected\":"  + sel
             + "}";
        ++index;
    }

    return OkResponse("\"devices\":[" + arr + "]");
}

// --------------------------------------------------------------------------
// GET_STATUS: Motor durumunu dondurur
// --------------------------------------------------------------------------
std::string IPCServer::CmdGetStatus()
{
    bool running = m_engine->IsRunning();
    return OkResponse(std::string("\"running\":") + (running ? "true" : "false"));
}

// --------------------------------------------------------------------------
// START_ENGINE / STOP_ENGINE: main thread'e mesaj iletir
// --------------------------------------------------------------------------
std::string IPCServer::CmdStartEngine()
{
    if (!m_mainHwnd) return ErrResponse("hwnd not set");
    PostMessageW(m_mainHwnd, WM_IPC_START_ENGINE, 0, 0);
    return OkResponse("\"msg\":\"start requested\"");
}

std::string IPCServer::CmdStopEngine()
{
    if (!m_mainHwnd) return ErrResponse("hwnd not set");
    PostMessageW(m_mainHwnd, WM_IPC_STOP_ENGINE, 0, 0);
    return OkResponse("\"msg\":\"stop requested\"");
}

// --------------------------------------------------------------------------
// BAND / UNBAN: main thread'e mesaj iletir (indeks wParam olarak gider)
// --------------------------------------------------------------------------
std::string IPCServer::CmdBand(int index)
{
    if (index <= 0)      return ErrResponse("gecersiz index");
    if (!m_mainHwnd)     return ErrResponse("hwnd not set");
    PostMessageW(m_mainHwnd, WM_IPC_BAND, static_cast<WPARAM>(index), 0);
    return OkResponse("\"msg\":\"ban requested\",\"index\":" + std::to_string(index));
}

std::string IPCServer::CmdUnban(int index)
{
    if (index <= 0)      return ErrResponse("gecersiz index");
    if (!m_mainHwnd)     return ErrResponse("hwnd not set");
    PostMessageW(m_mainHwnd, WM_IPC_UNBAN, static_cast<WPARAM>(index), 0);
    return OkResponse("\"msg\":\"unban requested\",\"index\":" + std::to_string(index));
}
