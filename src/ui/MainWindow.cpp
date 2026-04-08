#include "MainWindow.h"
#include "InfoWindow.h"
#include <commctrl.h>
#include <string>
#include "../audio/AudioEngine.h"
#include "../audio/DeviceManager.h"
#include "../audio/SessionManager.h"

// ─── Control IDs ─────────────────────────────────────────────────────────────
enum {
    IDC_TAB_MAIN        = 101,
    IDC_TAB_INFO        = 102,
    IDC_ENGINE_BTN      = 103,
    IDC_REFRESH_BTN     = 104,
    IDC_BLOCK_BTN       = 105,
    IDC_MAC_BTN         = 106,
    IDC_LIST_DEV        = 201,
    IDC_LIST_SES        = 202,
    IDC_SL_MASTER       = 301,
    IDC_SL_DEVICE       = 302,
    IDC_SL_SESSION      = 303,
    IDC_STATUS          = 401,
    IDC_LBL_KULAKLIK    = 601,
    IDC_LBL_MASTER      = 602,
    IDC_LBL_DEVVOL      = 603,
    IDC_LBL_UYGULAMALAR = 604,
    IDC_LBL_SESVOL      = 605,
};

// ─── Static State ─────────────────────────────────────────────────────────────
static AudioEngine* s_engine      = nullptr;
static HWND         s_hWnd        = nullptr;  // Ana pencere HWND (PostMessage için)
static HWND         s_hListDev    = nullptr;
static HWND         s_hListSes    = nullptr;
static HWND         s_hSlMaster   = nullptr;
static HWND         s_hSlDevice   = nullptr;
static HWND         s_hSlSession  = nullptr;
static HWND         s_hBtnEngine  = nullptr;
static HWND         s_hBtnBlock   = nullptr;
static HWND         s_hBtnMac     = nullptr;
static HWND         s_hStatus     = nullptr;
static int          s_currentPage = 0;   // 0=Yönetim, 1=Bilgi
static int          s_selDevice   = -1;
static int          s_selSession  = -1;
static std::wstring s_selSessionId;            // Seçili oturum ID (slider için güvenli referans)
static std::wstring s_defaultEndpointId;       // Windows varsayılan render cihazı (mavi işaret için)

// Yönetim sayfasına ait kontroller (sayfa geçişinde gizlenir/gösterilir)
static HWND s_mainCtrls[32];
static int  s_mainCount = 0;

static void AddMain(HWND h) { if (s_mainCount < 32) s_mainCtrls[s_mainCount++] = h; }

// ─── Yardımcılar ──────────────────────────────────────────────────────────────
static HWND MkLabel(HWND parent, HINSTANCE hi,
                    const wchar_t* text, int x, int y, int w, int h, int id = 0)
{
    HWND lbl = CreateWindowW(L"STATIC", text,
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        x, y, w, h, parent, (HMENU)(INT_PTR)id, hi, nullptr);
    AddMain(lbl);
    return lbl;
}

static void AddListCol(HWND hList, int idx, const wchar_t* hdr, int width)
{
    LVCOLUMNW col = {};
    col.mask     = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    col.cx       = width;
    col.pszText  = const_cast<LPWSTR>(hdr);
    col.iSubItem = idx;
    ListView_InsertColumn(hList, idx, &col);
}

// ─── SetEngine ───────────────────────────────────────────────────────────────
void MainWindow::SetEngine(AudioEngine* engine)
{
    s_engine = engine;
    if (engine)
    {
        // UI güncelleme callback'lerini kaydet
        // (AudioEngine'nin dahili SyncRenderers callback'ini ezmez)
        engine->SetOnUIDevicesChanged([]()
        {
            if (s_hWnd) PostMessageW(s_hWnd, WM_APP + 2, 0, 0);
        });
        engine->SetOnUISessionsChanged([]()
        {
            if (s_hWnd) PostMessageW(s_hWnd, WM_APP + 3, 0, 0);
        });
    }
}

// ─── UpdateStatus ─────────────────────────────────────────────────────────────
void MainWindow::UpdateStatus()
{
    if (!s_hStatus) return;
    if (!s_engine)  { SetWindowTextW(s_hStatus, L"Motor hazır değil."); return; }

    const auto& devs = s_engine->GetDeviceManager().GetAllDevices();
    int active = 0;
    for (const auto& d : devs)
        if (d.isActive && d.isSelected && !d.isBlocked) ++active;

    wchar_t buf[128];
    swprintf_s(buf, L"Aktif cihaz: %d  |  Motor: %s",
               active, s_engine->IsRunning() ? L"Calisiyor" : L"Durduruldu");
    SetWindowTextW(s_hStatus, buf);
}

// ─── SwitchPage ───────────────────────────────────────────────────────────────
void MainWindow::SwitchPage(HWND /*hwnd*/, int page)
{
    s_currentPage = page;
    for (int i = 0; i < s_mainCount; ++i)
        ShowWindow(s_mainCtrls[i], page == 0 ? SW_SHOW : SW_HIDE);
    InfoWindow::SetVisible(page == 1);
}

// ─── OnCreate ─────────────────────────────────────────────────────────────────
void MainWindow::OnCreate(HWND hwnd)
{
    s_hWnd = hwnd;
    HINSTANCE hi = (HINSTANCE)GetWindowLongPtrW(hwnd, GWLP_HINSTANCE);

    // ── Tab butonları (her zaman görünür — mainCtrls'a eklenmiyor) ─────────────
    CreateWindowW(L"BUTTON", L"Yonetim",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 110, 34, hwnd, (HMENU)(INT_PTR)IDC_TAB_MAIN, hi, nullptr);
    CreateWindowW(L"BUTTON", L"Bilgi",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        112, 0, 110, 34, hwnd, (HMENU)(INT_PTR)IDC_TAB_INFO, hi, nullptr);

    // ── Sol kolon: Cihaz Listesi ──────────────────────────────────────────────
    MkLabel(hwnd, hi, L"KULAKLLIKLAR", 5, 42, 180, 18, IDC_LBL_KULAKLIK);

    s_hListDev = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEW, L"",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        5, 62, 428, 185, hwnd, (HMENU)(INT_PTR)IDC_LIST_DEV, hi, nullptr);
    ListView_SetExtendedListViewStyle(s_hListDev,
        LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
    AddListCol(s_hListDev, 0, L"Cihaz Adi",  218);
    AddListCol(s_hListDev, 1, L"Durum",       100);
    AddListCol(s_hListDev, 2, L"Ses %",        60);
    AddMain(s_hListDev);

    // Master volume
    MkLabel(hwnd, hi, L"Master Ses Seviyesi:", 5, 254, 200, 18, IDC_LBL_MASTER);
    s_hSlMaster = CreateWindowW(TRACKBAR_CLASS, L"",
        WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
        5, 273, 428, 28, hwnd, (HMENU)(INT_PTR)IDC_SL_MASTER, hi, nullptr);
    SendMessageW(s_hSlMaster, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
    SendMessageW(s_hSlMaster, TBM_SETPOS,   TRUE, 100);
    AddMain(s_hSlMaster);

    // Seçili cihaz ses slider
    MkLabel(hwnd, hi, L"Secili Cihaz Sesi:", 5, 308, 200, 18, IDC_LBL_DEVVOL);
    s_hSlDevice = CreateWindowW(TRACKBAR_CLASS, L"",
        WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
        5, 327, 428, 28, hwnd, (HMENU)(INT_PTR)IDC_SL_DEVICE, hi, nullptr);
    SendMessageW(s_hSlDevice, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
    SendMessageW(s_hSlDevice, TBM_SETPOS,   TRUE, 100);
    AddMain(s_hSlDevice);

    // Butonlar — sol kolon
    s_hBtnBlock = CreateWindowW(L"BUTTON", L"Engelle",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        5, 363, 138, 28, hwnd, (HMENU)(INT_PTR)IDC_BLOCK_BTN, hi, nullptr);
    AddMain(s_hBtnBlock);

    s_hBtnMac = CreateWindowW(L"BUTTON", L"MAC Goster",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        149, 363, 138, 28, hwnd, (HMENU)(INT_PTR)IDC_MAC_BTN, hi, nullptr);
    AddMain(s_hBtnMac);

    s_hBtnEngine = CreateWindowW(L"BUTTON", L"Motoru Baslat",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        293, 363, 140, 28, hwnd, (HMENU)(INT_PTR)IDC_ENGINE_BTN, hi, nullptr);
    AddMain(s_hBtnEngine);

    // ── Sağ kolon: Uygulama Listesi ──────────────────────────────────────────
    MkLabel(hwnd, hi, L"UYGULAMALAR", 443, 42, 180, 18, IDC_LBL_UYGULAMALAR);

    s_hListSes = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEW, L"",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        443, 62, 447, 290, hwnd, (HMENU)(INT_PTR)IDC_LIST_SES, hi, nullptr);
    ListView_SetExtendedListViewStyle(s_hListSes,
        LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
    AddListCol(s_hListSes, 0, L"Uygulama",  280);
    AddListCol(s_hListSes, 1, L"Ses %",      80);
    AddListCol(s_hListSes, 2, L"Mute",       60);
    AddMain(s_hListSes);

    // Seçili uygulama ses slider
    MkLabel(hwnd, hi, L"Secili Uygulama Sesi:", 443, 360, 200, 18, IDC_LBL_SESVOL);
    s_hSlSession = CreateWindowW(TRACKBAR_CLASS, L"",
        WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
        443, 379, 447, 28, hwnd, (HMENU)(INT_PTR)IDC_SL_SESSION, hi, nullptr);
    SendMessageW(s_hSlSession, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
    SendMessageW(s_hSlSession, TBM_SETPOS,   TRUE, 100);
    AddMain(s_hSlSession);

    HWND hRefresh = CreateWindowW(L"BUTTON", L"Yenile",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        443, 415, 140, 28, hwnd, (HMENU)(INT_PTR)IDC_REFRESH_BTN, hi, nullptr);
    AddMain(hRefresh);

    // ── Durum çubuğu (her zaman görünür) ────────────────────────────────────
    s_hStatus = CreateWindowW(L"STATIC", L"Motor durduruldu.",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        5, 548, 885, 20, hwnd, (HMENU)(INT_PTR)IDC_STATUS, hi, nullptr);

    // InfoWindow kontrollerini oluştur (başlangıçta gizli)
    InfoWindow::OnCreate(hwnd);

    // İlk yerleşim hesabı
    RECT rc;
    GetClientRect(hwnd, &rc);
    OnResize(hwnd, rc.right, rc.bottom);
}

// ─── SafeMove yardımcısı ──────────────────────────────────────────────────────
static inline void SafeMove(HWND h, int x, int y, int w, int ht, BOOL rep)
{
    if (h) MoveWindow(h, x, y, w, ht, rep);
}

// ─── OnResize ─────────────────────────────────────────────────────────────────
void MainWindow::OnResize(HWND hwnd, int cx, int cy)
{
    // Tüm kritik kontroller hazır değilse çık (WM_SIZE, OnCreate'den önce gelebilir)
    if (!s_hListDev || !s_hListSes || !s_hSlMaster || !s_hSlDevice || !s_hSlSession
        || !s_hBtnBlock || !s_hBtnMac || !s_hBtnEngine || !s_hStatus) return;
    if (cx < 100 || cy < 200) return;

    const int PAD   = 5;
    const int SLH   = 28;   // slider yüksekliği
    const int LBLH  = 18;   // etiket yüksekliği
    const int BTNH  = 28;   // buton yüksekliği
    const int STATH = 22;   // durum çubuğu yüksekliği
    const int LISTTOP = 62; // liste başlangıç y (tab+label sonrası)

    int lx = PAD;
    int lw = cx / 2 - PAD * 2;
    int rx = cx / 2 + PAD;
    int rw = cx - rx - PAD;

    // Durum çubuğu
    int statY = cy - STATH - PAD;
    MoveWindow(s_hStatus, PAD, statY, cx - PAD * 2, STATH, TRUE);

    // ── Sol kolon (aşağıdan yukarıya) ────────────────────────────────────────
    int y = statY - PAD;

    // Butonlar: Engelle | MAC Göster | Motoru Başlat
    y -= BTNH;
    int bW = (lw - PAD * 2) / 3;
    MoveWindow(s_hBtnBlock,  lx,                y, bW,                    BTNH, TRUE);
    MoveWindow(s_hBtnMac,    lx + bW + PAD,     y, bW,                    BTNH, TRUE);
    MoveWindow(s_hBtnEngine, lx + bW*2 + PAD*2, y, lw - bW*2 - PAD*2,    BTNH, TRUE);

    // Cihaz ses slider
    y -= PAD + SLH;
    MoveWindow(s_hSlDevice, lx, y, lw, SLH, TRUE);
    y -= LBLH;
    SafeMove(GetDlgItem(hwnd, IDC_LBL_DEVVOL), lx, y, lw, LBLH, TRUE);
    y -= PAD;

    // Master ses slider
    y -= SLH;
    MoveWindow(s_hSlMaster, lx, y, lw, SLH, TRUE);
    y -= LBLH;
    SafeMove(GetDlgItem(hwnd, IDC_LBL_MASTER), lx, y, lw, LBLH, TRUE);
    y -= PAD;

    // Cihaz listesi
    int listDevH = y - LISTTOP;
    if (listDevH < 40) listDevH = 40;
    MoveWindow(s_hListDev, lx, LISTTOP, lw, listDevH, TRUE);
    SafeMove(GetDlgItem(hwnd, IDC_LBL_KULAKLIK), lx, LISTTOP - LBLH - 2, lw, LBLH, TRUE);

    // Sütun genişlikleri
    ListView_SetColumnWidth(s_hListDev, 0, lw * 55 / 100);
    ListView_SetColumnWidth(s_hListDev, 1, lw * 28 / 100);
    ListView_SetColumnWidth(s_hListDev, 2, LVSCW_AUTOSIZE_USEHEADER);

    // ── Sağ kolon (aşağıdan yukarıya) ────────────────────────────────────────
    y = statY - PAD;

    // Yenile butonu
    y -= BTNH;
    SafeMove(GetDlgItem(hwnd, IDC_REFRESH_BTN), rx, y, 140, BTNH, TRUE);

    // Oturum ses slider
    y -= PAD + SLH;
    MoveWindow(s_hSlSession, rx, y, rw, SLH, TRUE);
    y -= LBLH;
    SafeMove(GetDlgItem(hwnd, IDC_LBL_SESVOL), rx, y, rw, LBLH, TRUE);
    y -= PAD;

    // Uygulama listesi
    int listSesH = y - LISTTOP;
    if (listSesH < 40) listSesH = 40;
    MoveWindow(s_hListSes, rx, LISTTOP, rw, listSesH, TRUE);
    SafeMove(GetDlgItem(hwnd, IDC_LBL_UYGULAMALAR), rx, LISTTOP - LBLH - 2, rw, LBLH, TRUE);

    // Sütun genişlikleri
    ListView_SetColumnWidth(s_hListSes, 0, rw * 62 / 100);
    ListView_SetColumnWidth(s_hListSes, 1, rw * 22 / 100);
    ListView_SetColumnWidth(s_hListSes, 2, LVSCW_AUTOSIZE_USEHEADER);

    // InfoWindow edit kontrolü
    InfoWindow::OnResize(cx, cy);
}

// ─── RefreshDeviceList ────────────────────────────────────────────────────────
void MainWindow::RefreshDeviceList(HWND /*hwnd*/)
{
    if (!s_hListDev || !s_engine) return;

    // Windows varsayılan ses cihazını önbelleğe al (mavi işaret için)
    s_defaultEndpointId = s_engine->GetDeviceManager().GetDefaultEndpointId();

    ListView_DeleteAllItems(s_hListDev);
    s_selDevice = -1;

    const auto& devs = s_engine->GetDeviceManager().GetAllDevices();
    bool defaultFound = s_defaultEndpointId.empty(); // boşsa uyarı gerekmez
    for (int i = 0; i < (int)devs.size(); ++i)
    {
        const auto& d = devs[i];

        if (!s_defaultEndpointId.empty() && d.endpointId == s_defaultEndpointId)
            defaultFound = true;

        LVITEMW lvi = {};
        lvi.mask    = LVIF_TEXT;
        lvi.iItem   = i;
        lvi.pszText = const_cast<LPWSTR>(d.friendlyName.c_str());
        ListView_InsertItem(s_hListDev, &lvi);

        const wchar_t* status =
            d.isBlocked  ? L"Engelli" :
            d.isSelected ? (d.isActive ? L"Aktif" : L"Bekliyor") :
                           L"Pasif";
        ListView_SetItemText(s_hListDev, i, 1, const_cast<LPWSTR>(status));

        float vol = s_engine->GetDeviceVolume(d.endpointId);
        wchar_t vbuf[8];
        swprintf_s(vbuf, L"%d%%", (int)(vol * 100.0f));
        ListView_SetItemText(s_hListDev, i, 2, vbuf);
    }

    // Varsayılan cihaz listede yok → uyarı göster
    if (!defaultFound && s_engine->IsRunning())
        MessageBoxW(s_hWnd,
            L"Windows varsayilan ses cihazi listede bulunamadi!\n"
            L"Ses yonlendirmesi calismiyor olabilir.",
            L"Uyari", MB_ICONWARNING | MB_OK);

    // ListView'i yeniden boyat — NM_CUSTOMDRAW mavi isaret icin
    InvalidateRect(s_hListDev, nullptr, FALSE);
    UpdateStatus();
}

// ─── RefreshSessionList ───────────────────────────────────────────────────────
void MainWindow::RefreshSessionList(HWND /*hwnd*/)
{
    if (!s_hListSes || !s_engine) return;

    ListView_DeleteAllItems(s_hListSes);
    s_selSession = -1;

    const auto& sess = s_engine->GetSessionManager().GetSessions();
    for (int i = 0; i < (int)sess.size(); ++i)
    {
        const auto& s = sess[i];

        LVITEMW lvi = {};
        lvi.mask    = LVIF_TEXT;
        lvi.iItem   = i;
        lvi.pszText = const_cast<LPWSTR>(s.displayName.c_str());
        ListView_InsertItem(s_hListSes, &lvi);

        wchar_t vbuf[8];
        swprintf_s(vbuf, L"%d%%", (int)(s.volume * 100.0f));
        ListView_SetItemText(s_hListSes, i, 1, vbuf);
        ListView_SetItemText(s_hListSes, i, 2,
            const_cast<LPWSTR>(s.isMuted ? L"Mute" : L""));
    }
}

// ─── OnDeviceSelected ─────────────────────────────────────────────────────────
void MainWindow::OnDeviceSelected(HWND /*hwnd*/, int idx)
{
    s_selDevice = idx;
    if (!s_engine || idx < 0) return;

    const auto& devs = s_engine->GetDeviceManager().GetAllDevices();
    if (idx >= (int)devs.size()) return;

    float vol = s_engine->GetDeviceVolume(devs[idx].endpointId);
    SendMessageW(s_hSlDevice, TBM_SETPOS, TRUE, (LPARAM)(int)(vol * 100.0f));
    SetWindowTextW(s_hBtnBlock, devs[idx].isBlocked ? L"Engeli Kaldir" : L"Engelle");
}

// ─── OnSessionSelected ────────────────────────────────────────────────────────
void MainWindow::OnSessionSelected(HWND /*hwnd*/, int idx)
{
    s_selSession = idx;
    s_selSessionId.clear();
    if (!s_engine || idx < 0) return;

    const auto& sess = s_engine->GetSessionManager().GetSessions();
    if (idx >= (int)sess.size()) return;

    s_selSessionId = sess[idx].sessionId;   // Oturum ID'sini önbelleğe al
    SendMessageW(s_hSlSession, TBM_SETPOS, TRUE,
                 (LPARAM)(int)(sess[idx].volume * 100.0f));
}

// ─── HandleMessage ────────────────────────────────────────────────────────────
LRESULT MainWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    // ── Buton tıklamaları ─────────────────────────────────────────────────
    case WM_COMMAND:
    {
        int id = LOWORD(wParam);
        if (HIWORD(wParam) != BN_CLICKED) break;

        switch (id)
        {
        case IDC_TAB_MAIN:
            SwitchPage(hwnd, 0);
            break;

        case IDC_TAB_INFO:
            SwitchPage(hwnd, 1);
            break;

        case IDC_ENGINE_BTN:
            if (!s_engine) break;
            if (s_engine->IsRunning())
            {
                s_engine->Stop();
                SetWindowTextW(s_hBtnEngine, L"Motoru Baslat");
            }
            else
            {
                if (s_engine->Start())
                {
                    SetWindowTextW(s_hBtnEngine, L"Durdur");
                    RefreshDeviceList(hwnd);
                    RefreshSessionList(hwnd);
                }
                else
                {
                    MessageBoxW(hwnd, s_engine->GetLastError().c_str(),
                                L"Motor Hatasi", MB_ICONERROR | MB_OK);
                }
            }
            UpdateStatus();
            break;

        case IDC_REFRESH_BTN:
            if (!s_engine) break;
            // Session listesini yenile (motor çalışıyorsa)
            if (s_engine->IsRunning())
            {
                s_engine->GetSessionManager().RefreshSessions();
                RefreshSessionList(hwnd);
                RefreshDeviceList(hwnd);
            }
            break;

        case IDC_BLOCK_BTN:
            if (!s_engine || s_selDevice < 0) break;
            {
                const auto& devs = s_engine->GetDeviceManager().GetAllDevices();
                if (s_selDevice < (int)devs.size())
                {
                    const auto& dev = devs[s_selDevice];
                    if (dev.isBlocked)
                        s_engine->UnblockDevice(dev.endpointId);
                    else
                        s_engine->BlockDevice(dev.endpointId);
                    RefreshDeviceList(hwnd);
                }
            }
            break;

        case IDC_MAC_BTN:
            if (!s_engine || s_selDevice < 0) break;
            {
                const auto& devs = s_engine->GetDeviceManager().GetAllDevices();
                if (s_selDevice < (int)devs.size())
                {
                    const auto& dev = devs[s_selDevice];
                    if (dev.macAddress.empty())
                        MessageBoxW(hwnd, L"Bu cihaz icin MAC adresi bulunamadi.",
                                    L"MAC Adresi", MB_OK | MB_ICONINFORMATION);
                    else
                        MessageBoxW(hwnd, dev.macAddress.c_str(),
                                    L"MAC Adresi", MB_OK | MB_ICONINFORMATION);
                }
            }
            break;
        }
        break;
    }

    // ── TrackBar kaydırma ─────────────────────────────────────────────────
    case WM_HSCROLL:
    {
        HWND hSlider = (HWND)lParam;
        int  pos     = (int)SendMessageW(hSlider, TBM_GETPOS, 0, 0);
        float val    = pos / 100.0f;

        if (s_engine)
        {
            if (hSlider == s_hSlMaster)
            {
                s_engine->SetMasterVolume(val);
            }
            else if (hSlider == s_hSlDevice && s_selDevice >= 0)
            {
                const auto& devs = s_engine->GetDeviceManager().GetAllDevices();
                if (s_selDevice < (int)devs.size())
                {
                    s_engine->SetDeviceVolume(devs[s_selDevice].endpointId, val);
                    wchar_t buf[8];
                    swprintf_s(buf, L"%d%%", pos);
                    ListView_SetItemText(s_hListDev, s_selDevice, 2, buf);
                }
            }
            else if (hSlider == s_hSlSession && !s_selSessionId.empty())
            {
                s_engine->GetSessionManager().SetSessionVolume(s_selSessionId, val);
                wchar_t buf[8];
                swprintf_s(buf, L"%d%%", pos);
                if (s_selSession >= 0)
                    ListView_SetItemText(s_hListSes, s_selSession, 1, buf);
            }
        }
        return 0;
    }

    // ── ListView seçim değişikliği ────────────────────────────────────────
    case WM_NOTIFY:
    {
        NMHDR* nm = reinterpret_cast<NMHDR*>(lParam);

        // Varsayılan cihazı mavi renkle işaretle (NM_CUSTOMDRAW)
        if (nm->code == NM_CUSTOMDRAW && nm->idFrom == IDC_LIST_DEV)
        {
            NMLVCUSTOMDRAW* cd = reinterpret_cast<NMLVCUSTOMDRAW*>(lParam);
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT)
                return CDRF_NOTIFYITEMDRAW;
            if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
            {
                if (!s_defaultEndpointId.empty() && s_engine)
                {
                    const auto& devs = s_engine->GetDeviceManager().GetAllDevices();
                    int idx = (int)cd->nmcd.dwItemSpec;
                    if (idx >= 0 && idx < (int)devs.size() &&
                        devs[idx].endpointId == s_defaultEndpointId)
                    {
                        cd->clrTextBk = RGB(173, 216, 230); // açık mavi
                        cd->clrText   = RGB(0, 0, 0);
                        return CDRF_NEWFONT;
                    }
                }
            }
            return CDRF_DODEFAULT;
        }

        if (nm->code == LVN_ITEMCHANGED)
        {
            NMLISTVIEW* nlv = reinterpret_cast<NMLISTVIEW*>(lParam);
            if (nlv->uNewState & LVIS_SELECTED)
            {
                if (nm->idFrom == IDC_LIST_DEV)
                    OnDeviceSelected(hwnd, nlv->iItem);
                else if (nm->idFrom == IDC_LIST_SES)
                    OnSessionSelected(hwnd, nlv->iItem);
            }
        }
        return 0;
    }

    default:
        // Cihaz listesi değişikliği (IMMNotificationClient thread'inden PostMessage)
        if (msg == WM_APP + 2)
        {
            RefreshDeviceList(hwnd);
            UpdateStatus();
            return 0;
        }
        // Oturum listesi değişikliği
        if (msg == WM_APP + 3)
        {
            RefreshSessionList(hwnd);
            return 0;
        }
        break;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
