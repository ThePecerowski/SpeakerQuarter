#pragma once
#include <windows.h>

class AudioEngine;

// Ana yönetim sayfası penceresi
class MainWindow
{
public:
    // AudioEngine referansını ayarlar (pencere oluşturulmadan önce çağrılmalı)
    static void SetEngine(AudioEngine* engine);

    // Pencere kontrollerini oluşturur (WM_CREATE içinde çağrılır)
    static void OnCreate(HWND hwnd);

    // Kontrol olaylarını işler (WM_COMMAND, WM_HSCROLL, WM_NOTIFY vb.)
    static LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    // Cihaz listesini yeniler
    static void RefreshDeviceList(HWND hwnd);

    // Uygulama ses oturumu listesini yeniler
    static void RefreshSessionList(HWND hwnd);

    // Pencere yeniden boyutlandırıldığında kontrolları yeniden yerleştirir
    static void OnResize(HWND hwnd, int cx, int cy);

private:
    static void SwitchPage(HWND hwnd, int page);   // 0=Yönetim, 1=Bilgi
    static void OnDeviceSelected(HWND hwnd, int idx);
    static void OnSessionSelected(HWND hwnd, int idx);
    static void UpdateStatus();
};
