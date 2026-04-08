#pragma once
#include <windows.h>

// Bilgilendirme sayfası — kullanim kilavuzu, kurulum, sorun giderme
class InfoWindow
{
public:
    static void OnCreate(HWND hwnd);
    static LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static void SetVisible(bool visible);
    static void OnResize(int cx, int cy);
};
