#include <windows.h>
#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>

#include "audio/AudioEngine.h"
#include "ui/MainWindow.h"
#include "ui/InfoWindow.h"
#include "ipc/IPCServer.h"

static const wchar_t* APP_CLASS_NAME = L"SpeakerQuarterClass";
static const wchar_t* APP_TITLE      = L"Speaker Quarter";
static const int      WINDOW_WIDTH   = 900;
static const int      WINDOW_HEIGHT  = 580;

// Tray sabitleri
#define WM_TRAYNOTIFY (WM_APP + 1)
#define IDM_TRAY_SHOW 501
#define IDM_TRAY_EXIT 502

// Global AudioEngine — uygulama ömrü boyunca yaşar
static AudioEngine g_engine;

// Global IPC Sunucusu — CLI ile iletisim
static IPCServer g_ipcServer;

// Tray durumu
static NOTIFYICONDATAW g_nid        = {};
static bool            g_trayActive = false;

static void AddTrayIcon(HWND hwnd)
{
    if (g_trayActive) return;
    g_nid.cbSize           = sizeof(g_nid);
    g_nid.hWnd             = hwnd;
    g_nid.uID              = 1;
    g_nid.uFlags           = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYNOTIFY;
    g_nid.hIcon            = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(g_nid.szTip, L"Speaker Quarter");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
    g_trayActive = true;
}

static void RemoveTrayIcon()
{
    if (!g_trayActive) return;
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    g_trayActive = false;
}

// Pencere konumunu config'e kaydet
static void SaveWindowPos(HWND hwnd)
{
    RECT rc = {};
    GetWindowRect(hwnd, &rc);
    g_engine.GetConfig().windowX      = rc.left;
    g_engine.GetConfig().windowY      = rc.top;
    g_engine.GetConfig().windowWidth  = rc.right  - rc.left;
    g_engine.GetConfig().windowHeight = rc.bottom - rc.top;
    g_engine.GetConfig().Save();
}

// Pencere prosedürü
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
        MainWindow::OnCreate(hwnd);
        return 0;

    case WM_COMMAND:
        // Tray menü komutları
        if (LOWORD(wParam) == IDM_TRAY_SHOW)
        {
            ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
            RemoveTrayIcon();
            return 0;
        }
        if (LOWORD(wParam) == IDM_TRAY_EXIT)
        {
            RemoveTrayIcon();
            DestroyWindow(hwnd);
            return 0;
        }
        return MainWindow::HandleMessage(hwnd, msg, wParam, lParam);

    case WM_HSCROLL:
    case WM_NOTIFY:
        return MainWindow::HandleMessage(hwnd, msg, wParam, lParam);

    // Minimize → sistem tepsisine gönder; diğer durumlarda kontrolleri yeniden boyutlandır
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
        {
            AddTrayIcon(hwnd);
            ShowWindow(hwnd, SW_HIDE);
        }
        else
        {
            MainWindow::OnResize(hwnd, LOWORD(lParam), HIWORD(lParam));
        }
        return 0;

    case WM_GETMINMAXINFO:
    {
        MINMAXINFO* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        mmi->ptMinTrackSize.x = 640;
        mmi->ptMinTrackSize.y = 420;
        return 0;
    }

    // Kapatma → tepsiye küçült (tray'den "Çıkış" ile gerçek kapanma)
    case WM_CLOSE:
        SaveWindowPos(hwnd);
        AddTrayIcon(hwnd);
        ShowWindow(hwnd, SW_HIDE);
        return 0;

    // Tray ikon bildirimleri
    case WM_TRAYNOTIFY:
        if (lParam == WM_LBUTTONDBLCLK)
        {
            ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
            RemoveTrayIcon();
        }
        else if (lParam == WM_RBUTTONUP)
        {
            POINT pt = {};
            GetCursorPos(&pt);
            HMENU hMenu = CreatePopupMenu();
            AppendMenuW(hMenu, MF_STRING, IDM_TRAY_SHOW, L"Goster");
            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(hMenu, MF_STRING, IDM_TRAY_EXIT, L"Cikis");
            SetForegroundWindow(hwnd);
            int cmd = TrackPopupMenuEx(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                       pt.x, pt.y, hwnd, nullptr);
            DestroyMenu(hMenu);
            if (cmd == IDM_TRAY_SHOW)
            {
                ShowWindow(hwnd, SW_RESTORE);
                SetForegroundWindow(hwnd);
                RemoveTrayIcon();
            }
            else if (cmd == IDM_TRAY_EXIT)
            {
                RemoveTrayIcon();
                DestroyWindow(hwnd);
            }
        }
        return 0;

    // IPC: motoru main thread'de baslatir
    case WM_IPC_START_ENGINE:
        if (!g_engine.IsRunning()) g_engine.Start();
        return 0;

    // IPC: motoru main thread'de durdurur
    case WM_IPC_STOP_ENGINE:
        if (g_engine.IsRunning()) g_engine.Stop();
        return 0;

    // IPC: cihazi engelle (wParam = 1-bazli index)
    case WM_IPC_BAND:
    {
        int idx = static_cast<int>(wParam);
        const auto& devs = g_engine.GetDeviceManager().GetAllDevices();
        if (idx >= 1 && idx <= static_cast<int>(devs.size()))
            g_engine.BlockDevice(devs[idx - 1].endpointId);
        return 0;
    }

    // IPC: cihaz engelini kaldir (wParam = 1-bazli index)
    case WM_IPC_UNBAN:
    {
        int idx = static_cast<int>(wParam);
        const auto& devs = g_engine.GetDeviceManager().GetAllDevices();
        if (idx >= 1 && idx <= static_cast<int>(devs.size()))
            g_engine.UnblockDevice(devs[idx - 1].endpointId);
        return 0;
    }

    case WM_DESTROY:
        RemoveTrayIcon();
        g_ipcServer.Stop();
        g_engine.Stop();
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE /*hPrevInstance*/,
                    LPWSTR /*lpCmdLine*/, int nCmdShow)
{
    // Common Controls başlat (ListView, TrackBar vb. için)
    INITCOMMONCONTROLSEX icc = {};
    icc.dwSize = sizeof(icc);
    icc.dwICC  = ICC_WIN95_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    // COM başlat (COINIT_MULTITHREADED — ses thread'leri için)
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr))
    {
        MessageBoxW(nullptr, L"COM baslatılamadı.", L"Hata", MB_ICONERROR | MB_OK);
        return 1;
    }

    // Engine referansını UI'ya ilet (pencere oluşturulmadan önce)
    MainWindow::SetEngine(&g_engine);

    // Pencere sınıfını kaydet
    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(WNDCLASSEXW);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = APP_CLASS_NAME;
    wc.hIcon         = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hIconSm       = LoadIconW(nullptr, IDI_APPLICATION);

    if (!RegisterClassExW(&wc))
    {
        MessageBoxW(nullptr, L"Pencere sinifi kaydedilemedi.", L"Hata", MB_ICONERROR | MB_OK);
        CoUninitialize();
        return 1;
    }

    // Config'den önceki pencere konumunu oku (motor henüz başlamadı, doğrudan Load)
    Config cfg;
    cfg.Load();
    int posX = cfg.windowX;
    int posY = cfg.windowY;
    int winW = cfg.windowWidth  > 0 ? cfg.windowWidth  : WINDOW_WIDTH;
    int winH = cfg.windowHeight > 0 ? cfg.windowHeight : WINDOW_HEIGHT;

    // İlk açılışta (0,0) ise ekran ortasına yerleştir
    if (posX == 0 && posY == 0)
    {
        posX = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
        posY = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;
    }

    HWND hwnd = CreateWindowExW(
        0,
        APP_CLASS_NAME,
        APP_TITLE,
        WS_OVERLAPPEDWINDOW,
        posX, posY, winW, winH,
        nullptr, nullptr, hInstance, nullptr
    );

    if (!hwnd)
    {
        MessageBoxW(nullptr, L"Pencere olusturulamadı.", L"Hata", MB_ICONERROR | MB_OK);
        CoUninitialize();
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    // IPC sunucusunu baslatir (CLI baglantisi icin)
    g_ipcServer.SetEngine(&g_engine);
    g_ipcServer.SetMainHwnd(hwnd);
    g_ipcServer.Start();

    // Ana mesaj döngüsü
    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
