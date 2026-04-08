#include "InfoWindow.h"

static HWND s_hEdit = nullptr;

static const wchar_t INFO_TEXT[] =
    L"SPEAKER QUARTER - KULLANIM KILAVUZU\r\n"
    L"======================================\r\n\r\n"
    L"NASIL KULLANILIR?\r\n"
    L"------------------\r\n"
    L"1. Bluetooth kulakliklarinizi Windows'a baglayin.\r\n"
    L"2. Yonetim sekmesinden 'Motoru Baslat' butonuna tiklayin.\r\n"
    L"3. Bagli kulakliklar listede gorunecektir.\r\n"
    L"4. Listeden bir kulaklik secin ve ses seviyesini ayarlayin.\r\n"
    L"5. Birden fazla kulaklik secebilirsiniz -- ses hepsine esanli gonderilir.\r\n"
    L"6. 'Engelle' butonu secili kulakliga ses gonderimini engeller.\r\n\r\n"
    L"KURULUM GEREKSINIMLERI\r\n"
    L"------------------------\r\n"
    L"* Windows 10 veya uzeri\r\n"
    L"* Bluetooth adaptoru (kulakliklar icin)\r\n"
    L"* Ses cikis cihazi (ses kaynagi icin)\r\n"
    L"* Calistirmak icin yonetici yetkisi gerekmez\r\n\r\n"
    L"UYGULAMA SES KONTROLU\r\n"
    L"-----------------------\r\n"
    L"* Sag panelde calisan uygulamalarin listesi gosterilir.\r\n"
    L"* Bir uygulamayi secip kaydiriciyla ses seviyesini belirleyebilirsiniz.\r\n"
    L"* Bu ayar Windows ses karistirici uzerinden uygulanir.\r\n"
    L"* 'Yenile' butonuyla liste guncellenir.\r\n\r\n"
    L"SORUN GIDERME\r\n"
    L"--------------\r\n"
    L"[X] Ses gitmiyor:\r\n"
    L"    -> Kulaklik listede 'Aktif' durumda mi kontrol edin.\r\n"
    L"    -> Motor calisiyor mu? (Motoru Baslat butonu)\r\n"
    L"    -> Kulaklik Bluetooth baglantisinizi kesin ve yeniden baglayin.\r\n\r\n"
    L"[X] Gecikme / Latency var:\r\n"
    L"    -> WASAPI loopback mimarisinden kaynaklanabilir.\r\n"
    L"    -> Kulaklik suruculerini guncelleyin.\r\n\r\n"
    L"[X] Cihaz listede gorunmuyor:\r\n"
    L"    -> Cihazin Windows 'Oynatma Aygitlari' listesinde aktif olduguna emin olun.\r\n"
    L"    -> 'Yenile' butonunu kullanin ya da motoru yeniden baslatin.\r\n\r\n"
    L"[X] Uygulama listesi bos:\r\n"
    L"    -> Ses calmayan uygulamalar gorünmeyebilir.\r\n"
    L"    -> Ses calan bir uygulama acikken 'Yenile' butonuna basin.\r\n\r\n"
    L"HAKKINDA\r\n"
    L"----------\r\n"
    L"Speaker Quarter v1.0\r\n"
    L"WASAPI (Windows Audio Session API) tabanli\r\n"
    L"Gelistirici: ParisinUygulama - 2026\r\n";

void InfoWindow::OnCreate(HWND hwnd)
{
    HINSTANCE hi = (HINSTANCE)GetWindowLongPtrW(hwnd, GWLP_HINSTANCE);

    s_hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", INFO_TEXT,
        WS_CHILD | ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL,
        5, 42, 880, 518, hwnd, nullptr, hi, nullptr);

    // Başlangıçta gizli (sayfa 0 = Yönetim açık)
    ShowWindow(s_hEdit, SW_HIDE);
}

LRESULT InfoWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void InfoWindow::SetVisible(bool visible)
{
    if (s_hEdit) ShowWindow(s_hEdit, visible ? SW_SHOW : SW_HIDE);
}

void InfoWindow::OnResize(int cx, int cy)
{
    if (s_hEdit)
        MoveWindow(s_hEdit, 5, 42, cx - 10, cy - 42 - 28, TRUE);
}

