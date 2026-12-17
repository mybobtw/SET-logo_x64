// SET-logo_x64: 將 Windows「帳戶 > 您的資訊」頭像統一設為指定圖檔（全機統一鎖定）。
// MSVC x64 / C++17 / Win32 + GDI+。
#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <algorithm>
using std::min;
using std::max;
#include <gdiplus.h>
#include <shlwapi.h>
#include <string>
#include <vector>
#include <memory>
#include <map>
#include <filesystem>
#include <cstdio>
#include "version.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shlwapi.lib")

namespace G = Gdiplus;
namespace fs = std::filesystem;

#define W2(x) L##x
#define W1(x) W2(x)
#define APP_VER W1(VER_STR)

// ---------- 常數 ----------
enum { IDC_SRC = 101, IDC_BROWSE, IDC_LOG, IDC_INFO, IDC_A_TEXT, IDC_A_APPLY, IDC_A_UNLOCK, IDC_SAVE };
static const int IDI_APP = 100, IDR_SEAL = 101;  // 與 app.rc 對應

static const wchar_t* kPicDir = L"C:\\ProgramData\\Microsoft\\User Account Pictures";
static const wchar_t* kPolicyKey = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Policies\\Explorer";

// 顏色：標籤=藍字、按鈕=橙/紫/紅
static const COLORREF cBg = RGB(240, 244, 250), cLabel = RGB(0, 84, 166);

// ---------- 全域 ----------
static HINSTANCE g_inst;
static HWND g_wnd, g_src, g_log, g_info;
static HFONT g_font;
static HBRUSH g_bgBrush;
static HICON g_icon, g_iconSm;
static G::Bitmap *g_img, *g_seal;
static std::wstring g_exeDir, g_exe, g_cfgPath, g_logPath, g_srcPath;
static std::map<std::wstring, std::wstring> g_kv;
static HANDLE g_con;  // CLI 模式的主控台輸出
static bool g_cli, g_quiet;

// ---------- 紀錄 ----------
static std::string ToUtf8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string u(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), u.data(), n, nullptr, nullptr);
    return u;
}
static void Log(const std::wstring& m) {
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t ts[40];
    swprintf(ts, 40, L"%04d-%02d-%02d %02d:%02d:%02d  ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    std::wstring line = ts + m + L"\r\n";
    if (g_con && !g_quiet) { DWORD n; WriteConsoleW(g_con, line.c_str(), (DWORD)line.size(), &n, nullptr); }
    if (FILE* f = _wfopen(g_logPath.c_str(), L"ab")) { std::string u = ToUtf8(line); fwrite(u.data(), 1, u.size(), f); fclose(f); }
    if (g_log) {
        SendMessageW(g_log, EM_SETSEL, (WPARAM)-1, -1);
        SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)line.c_str());
    }
}

// ---------- 設定檔 (XML) ----------
static std::wstring XmlEsc(const std::wstring& s) {
    std::wstring o;
    for (wchar_t c : s) switch (c) { case L'&': o += L"&amp;"; break; case L'<': o += L"&lt;"; break; case L'>': o += L"&gt;"; break; default: o += c; }
    return o;
}
static std::wstring XmlUnesc(std::wstring s) {
    for (auto& p : { std::pair<const wchar_t*, wchar_t>{ L"&lt;", L'<' }, { L"&gt;", L'>' }, { L"&amp;", L'&' } })
        for (size_t i; (i = s.find(p.first)) != std::wstring::npos;) s.replace(i, wcslen(p.first), 1, p.second);
    return s;
}
static std::wstring CfgGet(const std::wstring& k, const std::wstring& def) { auto i = g_kv.find(k); return i == g_kv.end() ? def : i->second; }
static void CfgPut(const std::wstring& k, const std::wstring& v) {
    g_kv[k] = v;
    std::wstring x = L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n<Config>\r\n";
    for (auto& e : g_kv) x += L"  <" + e.first + L">" + XmlEsc(e.second) + L"</" + e.first + L">\r\n";
    x += L"</Config>\r\n";
    if (FILE* f = _wfopen(g_cfgPath.c_str(), L"wb")) { std::string u = ToUtf8(x); fwrite(u.data(), 1, u.size(), f); fclose(f); }
}
static void LoadCfg() {
    g_kv.clear();
    FILE* f = _wfopen(g_cfgPath.c_str(), L"rb");
    if (!f) return;
    std::string u; char b[4096]; size_t r;
    while ((r = fread(b, 1, sizeof b, f)) > 0) u.append(b, r);
    fclose(f);
    int n = MultiByteToWideChar(CP_UTF8, 0, u.c_str(), (int)u.size(), nullptr, 0);
    std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, u.c_str(), (int)u.size(), w.data(), n);
    size_t p = w.find(L"<Config>");
    while (p != std::wstring::npos && (p = w.find(L"<", p + 1)) != std::wstring::npos) {  // 逐一解析 <Key>value</Key>
        size_t e = w.find(L">", p); if (e == std::wstring::npos) break;
        std::wstring k = w.substr(p + 1, e - p - 1);
        if (k.empty() || k[0] == L'/') break;
        size_t c = w.find(L"</" + k + L">", e); if (c == std::wstring::npos) break;
        g_kv[k] = XmlUnesc(w.substr(e + 1, c - e - 1));
        p = c;
    }
}

// ---------- 小工具 ----------
static DWORD Run(const std::wstring& cmd) {
    STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{};
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    std::wstring c = cmd;
    if (!CreateProcessW(nullptr, c.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return (DWORD)-1;
    WaitForSingleObject(pi.hProcess, 120000);
    DWORD ec = 1; GetExitCodeProcess(pi.hProcess, &ec);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return ec;
}
static bool IsAdmin() {
    BOOL b = FALSE; PSID sid = nullptr; SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &sid)) {
        CheckTokenMembership(nullptr, sid, &b); FreeSid(sid);
    }
    return b;
}
static bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

// ---------- 圖檔處理 (GDI+) ----------
static bool LoadSource(const std::wstring& p) {
    if (!Exists(p)) { Log(L"找不到圖檔：" + p); return false; }
    G::Bitmap t(p.c_str());
    if (t.GetLastStatus() != G::Ok) { Log(L"無法載入圖檔：" + p); return false; }
    G::Bitmap* c = t.Clone(0, 0, (INT)t.GetWidth(), (INT)t.GetHeight(), PixelFormat32bppARGB);  // 複製後釋放檔案鎖定
    if (!c) { Log(L"圖檔轉換失敗：" + p); return false; }
    delete g_img; g_img = c; g_srcPath = p;
    return true;
}
static bool GetEnc(const wchar_t* mime, CLSID* out) {
    UINT n = 0, sz = 0; G::GetImageEncodersSize(&n, &sz);
    if (!sz) return false;
    std::vector<BYTE> b(sz); auto* p = (G::ImageCodecInfo*)b.data();
    G::GetImageEncoders(n, sz, p);
    for (UINT i = 0; i < n; i++) if (!wcscmp(p[i].MimeType, mime)) { *out = p[i].Clsid; return true; }
    return false;
}
// 置中裁切成正方形後高品質縮放；BMP 填白底，PNG 保留透明。
static bool SaveScaled(const std::wstring& path, int sz, bool bmp) {
    CLSID c;
    if (!g_img || !GetEnc(bmp ? L"image/bmp" : L"image/png", &c)) return false;
    G::Bitmap bm(sz, sz, bmp ? PixelFormat24bppRGB : PixelFormat32bppARGB);
    {
        G::Graphics g(&bm);
        g.SetInterpolationMode(G::InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(G::PixelOffsetModeHighQuality);
        g.SetSmoothingMode(G::SmoothingModeHighQuality);
        g.Clear(bmp ? G::Color(255, 255, 255, 255) : G::Color(0, 0, 0, 0));
        float w = (float)g_img->GetWidth(), h = (float)g_img->GetHeight(), s = std::min(w, h);
        G::ImageAttributes ia; ia.SetWrapMode(G::WrapModeTileFlipXY);
        g.DrawImage(g_img, G::RectF(0, 0, (float)sz, (float)sz), (w - s) / 2, (h - s) / 2, s, s, G::UnitPixel, &ia);
    }
    return bm.Save(path.c_str(), &c, nullptr) == G::Ok;
}

// ---------- 套用狀態 ----------
// 以檔案雜湊 (FNV-1a 64) 判斷：來源圖檔未變、user.png 仍是上次寫入的內容、UseDefaultTile = 1。
static std::wstring FileHash(const std::wstring& path) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return L"";
    unsigned long long h = 1469598103934665603ULL; unsigned char b[8192]; size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ULL; }
    fclose(f);
    wchar_t s[20]; swprintf(s, 20, L"%016llx", h);
    return s;
}
static DWORD GetUseDefaultTile() {
    DWORD v = 0, sz = sizeof v;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, kPolicyKey, L"UseDefaultTile", RRF_RT_REG_DWORD | RRF_SUBKEY_WOW6464KEY, nullptr, &v, &sz)) return 0;
    return v;
}
static bool IsApplied() {
    std::wstring a = CfgGet(L"AppliedSource", L""), u = CfgGet(L"AppliedUserPng", L"");
    return !a.empty() && !u.empty() && FileHash(g_srcPath) == a && FileHash(std::wstring(kPicDir) + L"\\user.png") == u && GetUseDefaultTile() == 1;
}
static std::wstring StatusText() {
    if (IsApplied()) return L"已套用（" + CfgGet(L"AppliedAt", L"") + L"）";
    if (!CfgGet(L"AppliedAt", L"").empty()) return L"曾套用，但來源圖檔或系統狀態已變更，需重新套用";
    return L"尚未套用";
}

// ---------- 模式 A ----------
static bool SetUseDefaultTile(DWORD v) {
    HKEY k; if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kPolicyKey, 0, nullptr, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, nullptr, &k, nullptr)) return false;
    LONG r = RegSetValueExW(k, L"UseDefaultTile", 0, REG_DWORD, (const BYTE*)&v, sizeof v);
    RegCloseKey(k); return r == 0;
}
static bool ApplyA(bool force) {
    if (!LoadSource(g_srcPath)) return false;
    if (!force && IsApplied()) { Log(L"已套用且狀態一致，略過（加 --force 可強制重新套用）"); return true; }
    Log(L"開始：取得資料夾擁有權並授予 Administrators 完全控制權");
    std::wstring d = kPicDir;
    DWORD r1 = Run(L"takeown /f \"" + d + L"\" /r /d Y");
    DWORD r2 = Run(L"icacls \"" + d + L"\" /grant *S-1-5-32-544:(OI)(CI)F /t /c /q");
    Log(L"takeown 結束碼 " + std::to_wstring(r1) + L"；icacls 結束碼 " + std::to_wstring(r2));
    struct F { const wchar_t* n; int s; bool bmp; };
    static const F fl[] = { {L"user.bmp",448,true},{L"user.png",448,false},{L"user-192.png",192,false},{L"user-48.png",48,false},
                            {L"user-40.png",40,false},{L"user-32.png",32,false},{L"guest.bmp",448,true},{L"guest.png",448,false} };
    bool ok = true;
    for (auto& f : fl) {
        bool r = SaveScaled(d + L"\\" + f.n, f.s, f.bmp);
        Log(std::wstring(r ? L"已寫入 " : L"寫入失敗 ") + f.n);
        ok &= r;
    }
    bool rg = SetUseDefaultTile(1);
    Log(rg ? L"已設定 UseDefaultTile = 1" : L"設定 UseDefaultTile 失敗");
    if (ok && rg) {
        SYSTEMTIME t; GetLocalTime(&t); wchar_t ts[32];
        swprintf(ts, 32, L"%04d-%02d-%02d %02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        CfgPut(L"AppliedSource", FileHash(g_srcPath)); CfgPut(L"AppliedUserPng", FileHash(d + L"\\user.png"));
        CfgPut(L"AppliedAt", ts); CfgPut(L"AppliedVersion", APP_VER);
    }
    Log(ok && rg ? L"執行完成" : L"執行完成，但有錯誤，請檢視上方訊息");
    return ok && rg;
}
static bool UnlockA() {
    bool r = SetUseDefaultTile(0);
    if (r) for (auto k : { L"AppliedSource", L"AppliedUserPng", L"AppliedAt", L"AppliedVersion" }) CfgPut(k, L"");
    Log(r ? L"已解除鎖定：UseDefaultTile = 0" : L"解除鎖定失敗（請確認管理員權限）");
    return r;
}

// ---------- 環境檢查 ----------
static void CheckEnv() {
    std::wstring m;
    if (!IsAdmin()) m += L"• 目前不是系統管理員權限。\n  修復：powershell -Command \"Start-Process '" + g_exe + L"' -Verb RunAs\"\n";
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
    for (const wchar_t* t : { L"takeown.exe", L"icacls.exe" })
        if (!Exists(std::wstring(sys) + L"\\" + t)) m += std::wstring(L"• 缺少系統工具 ") + t + L"\n  修復：sfc /scannow\n";
    if (!m.empty()) {
        Log(L"環境檢查發現問題");
        MessageBoxW(g_wnd, (L"環境檢查發現下列問題：\n\n" + m).c_str(), L"環境檢查", MB_ICONWARNING | MB_OK);
    } else Log(L"環境檢查通過（管理員權限、GDI+、來源圖檔、系統工具）");
}

// ---------- 介面 ----------
static HWND Mk(const wchar_t* cls, const wchar_t* txt, DWORD st, int x, int y, int w, int h, int id, DWORD ex = 0) {
    HWND c = CreateWindowExW(ex, cls, txt, WS_CHILD | WS_VISIBLE | st, x, y, w, h, g_wnd, (HMENU)(INT_PTR)id, g_inst, nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
    return c;
}
static void UpdateInfo() {
    wchar_t b[500];
    swprintf(b, 500, L"圖檔尺寸：%u × %u 像素\n轉存 BMP：透明背景自動填白\n轉存 PNG：保留透明通道\n權限：%s\n版本：%s\n套用狀態：%s",
        g_img ? g_img->GetWidth() : 0, g_img ? g_img->GetHeight() : 0, IsAdmin() ? L"系統管理員" : L"非系統管理員", APP_VER, StatusText().c_str());
    SetWindowTextW(g_info, b);
}
static void Browse() {
    wchar_t f[MAX_PATH] = {};
    OPENFILENAMEW o{ sizeof o }; o.hwndOwner = g_wnd; o.lpstrFile = f; o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"圖片檔案\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0所有檔案\0*.*\0";
    o.lpstrTitle = L"選擇頭像來源圖檔"; o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&o) && LoadSource(f)) {
        SetWindowTextW(g_src, f); UpdateInfo(); InvalidateRect(g_wnd, nullptr, FALSE);
        Log(L"已選擇圖檔：" + std::wstring(f));
    }
}
static COLORREF BtnColor(int id) { return id == IDC_BROWSE ? RGB(111, 66, 193) : id == IDC_A_UNLOCK ? RGB(192, 57, 43) : id == IDC_SAVE ? RGB(39, 150, 90) : RGB(230, 126, 34); }
static void DrawBtn(DRAWITEMSTRUCT* d) {
    COLORREF c = BtnColor((int)d->CtlID);
    if (d->itemState & ODS_SELECTED) c = RGB(GetRValue(c) * 8 / 10, GetGValue(c) * 8 / 10, GetBValue(c) * 8 / 10);
    HBRUSH br = CreateSolidBrush(c); FillRect(d->hDC, &d->rcItem, br); DeleteObject(br);
    wchar_t txt[128]; GetWindowTextW(d->hwndItem, txt, 128);
    SelectObject(d->hDC, g_font); SetBkMode(d->hDC, TRANSPARENT); SetTextColor(d->hDC, RGB(255, 255, 255));
    DrawTextW(d->hDC, txt, -1, &d->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
static void Paint() {
    PAINTSTRUCT ps; HDC dc = BeginPaint(g_wnd, &ps);
    {
        G::Graphics g(dc);
        g.SetInterpolationMode(G::InterpolationModeHighQualityBicubic);
        G::SolidBrush bg(G::Color(255, 225, 225, 225)); g.FillRectangle(&bg, 12, 50, 128, 128);
        if (g_img) {
            float w = (float)g_img->GetWidth(), h = (float)g_img->GetHeight(), s = std::min(128.f / w, 128.f / h);
            g.DrawImage(g_img, 12 + (128 - w * s) / 2, 50 + (128 - h * s) / 2, w * s, h * s);
        }
        if (g_seal) g.DrawImage(g_seal, 676, 52, 88, 88);
        G::Pen pen(G::Color(255, 0, 128, 128), 1); g.DrawRectangle(&pen, 12, 50, 128, 128);
    }
    EndPaint(g_wnd, &ps);
}

static void Build() {
    g_bgBrush = CreateSolidBrush(cBg);
    g_font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft JhengHei UI");
    Mk(L"STATIC", L"來源圖檔：", 0, 12, 16, 90, 24, 0);
    g_src = Mk(L"EDIT", g_srcPath.c_str(), ES_AUTOHSCROLL | WS_TABSTOP, 100, 12, 520, 28, IDC_SRC, WS_EX_CLIENTEDGE);
    Mk(L"BUTTON", L"瀏覽…", BS_OWNERDRAW | WS_TABSTOP, 630, 10, 138, 32, IDC_BROWSE);
    g_info = Mk(L"STATIC", L"", 0, 156, 52, 500, 120, IDC_INFO);
    Mk(L"STATIC", L"全機統一鎖定：將來源圖檔縮放後覆寫 C:\\ProgramData\\Microsoft\\User Account Pictures\\ 內的 user / guest 預設頭像（共 8 個檔案），並將 UseDefaultTile 設為 1，全機統一使用此圖。覆寫前會自動取得資料夾擁有權並授予 Administrators 完全控制權。", 0, 12, 196, 756, 70, IDC_A_TEXT);
    Mk(L"BUTTON", L"套用（全機統一鎖定）", BS_OWNERDRAW | WS_TABSTOP, 12, 276, 220, 38, IDC_A_APPLY);
    Mk(L"BUTTON", L"解除鎖定", BS_OWNERDRAW | WS_TABSTOP, 248, 276, 160, 38, IDC_A_UNLOCK);
    Mk(L"BUTTON", L"儲存設定", BS_OWNERDRAW | WS_TABSTOP, 424, 276, 160, 38, IDC_SAVE);
    Mk(L"STATIC", L"執行狀態與訊息：", 0, 12, 330, 200, 24, 0);
    g_log = Mk(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, 12, 356, 756, 232, IDC_LOG, WS_EX_CLIENTEDGE);
    SendMessageW(g_log, EM_SETLIMITTEXT, 1 << 20, 0);
    UpdateInfo();
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CREATE: g_wnd = h; Build(); return 0;
    case WM_PAINT: Paint(); return 0;
    case WM_DRAWITEM: DrawBtn((DRAWITEMSTRUCT*)lp); return TRUE;
    case WM_CTLCOLORSTATIC:
        if (GetDlgCtrlID((HWND)lp) == IDC_LOG) break;
        SetTextColor((HDC)wp, cLabel); SetBkColor((HDC)wp, cBg);
        return (LRESULT)g_bgBrush;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (HIWORD(wp) != BN_CLICKED) break;
        HCURSOR old = SetCursor(LoadCursor(nullptr, IDC_WAIT));
        wchar_t b[1024];
        switch (id) {
        case IDC_BROWSE: Browse(); break;
        case IDC_A_APPLY: GetWindowTextW(g_src, b, 1024); g_srcPath = b; ApplyA(true); UpdateInfo(); InvalidateRect(h, nullptr, FALSE); break;
        case IDC_A_UNLOCK: UnlockA(); UpdateInfo(); break;
        case IDC_SAVE: GetWindowTextW(g_src, b, 1024); g_srcPath = b; CfgPut(L"Source", g_srcPath); Log(L"設定已儲存至 " + g_cfgPath); break;
        }
        SetCursor(old);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

// GUI 子系統程式不會讓 cmd 等待，輸出完成後補送 Enter，讓提示字元重新顯示。
static void PressEnter() {
    HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (in == INVALID_HANDLE_VALUE) return;
    INPUT_RECORD r[2]{};
    for (int i = 0; i < 2; i++) {
        r[i].EventType = KEY_EVENT; r[i].Event.KeyEvent.bKeyDown = (i == 0); r[i].Event.KeyEvent.wRepeatCount = 1;
        r[i].Event.KeyEvent.wVirtualKeyCode = VK_RETURN; r[i].Event.KeyEvent.wVirtualScanCode = 0x1C; r[i].Event.KeyEvent.uChar.UnicodeChar = L'\r';
    }
    DWORD n; WriteConsoleInputW(in, r, 2, &n); CloseHandle(in);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int) {
    g_inst = hi;
    // 命令列：--source <圖檔> --apply --unlock --help
    bool doApply = false, doUnlock = false, help = false, force = false, doStatus = false; std::wstring cliSrc;
    int argc = 0; LPWSTR* av = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; av && i < argc; i++) {
        std::wstring a = av[i];
        if (a == L"--apply") doApply = true;
        else if (a == L"--unlock") doUnlock = true;
        else if (a == L"--quiet" || a == L"-q") g_quiet = true;
        else if (a == L"--force" || a == L"-f") force = true;
        else if (a == L"--status") doStatus = true;
        else if (a == L"--source" && i + 1 < argc) cliSrc = av[++i];
        else help = true;
    }
    g_cli = doApply || doUnlock || doStatus || help || !cliSrc.empty();  // --quiet 單獨使用不算 CLI
    if (g_cli && AttachConsole(ATTACH_PARENT_PROCESS))
        g_con = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (g_con == INVALID_HANDLE_VALUE) g_con = nullptr;
    HANDLE mtx = g_cli ? nullptr : CreateMutexW(nullptr, TRUE, L"Local\\SET-logo_x64_Single");
    if (mtx && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND w = FindWindowW(L"SetPcLogoWnd", nullptr)) { ShowWindow(w, SW_RESTORE); SetForegroundWindow(w); }
        return 0;
    }
    ULONG_PTR tok; G::GdiplusStartupInput gi;
    if (G::GdiplusStartup(&tok, &gi, nullptr) != G::Ok) {
        MessageBoxW(nullptr, L"GDI+ 初始化失敗。\n修復：sfc /scannow", L"環境檢查", MB_ICONERROR);
        return 1;
    }
    wchar_t ex[MAX_PATH]; GetModuleFileNameW(nullptr, ex, MAX_PATH);
    g_exe = ex; g_exeDir = fs::path(g_exe).parent_path().wstring();
    g_cfgPath = g_exeDir + L"\\SET-logo_x64.xml"; g_logPath = g_exeDir + L"\\SET-logo_x64.log";
    LoadCfg();
    // 來源圖檔：「儲存設定」存的路徑 → exe 同資料夾的 WRAP-logo.png；皆不存在則留空
    for (std::wstring c : { CfgGet(L"Source", L""), g_exeDir + L"\\WRAP-logo.png" })
        if (!c.empty() && Exists(c)) { g_srcPath = c; break; }
    if (!cliSrc.empty()) g_srcPath = cliSrc;
    if (!g_srcPath.empty()) LoadSource(g_srcPath);
    if (g_cli) {  // 無視窗執行；結束碼 0=成功 1=失敗
        int rc = 0;
        if (help && g_con) {  // 純英文用法，不加時間戳記
            static const wchar_t* u =
                L"\r\nSET-logo_x64 - set the default account picture for all users\r\n\r\n"
                L"Usage: SET-logo_x64.exe [options]\r\n\r\n"
                L"Options:\r\n"
                L"  --source <file>   Set the source image (saved to the config file)\r\n"
                L"  --apply           Apply the picture to all users (skipped if already applied)\r\n"
                L"  --unlock          Unlock: set UseDefaultTile to 0\r\n"
                L"  --status          Show apply status (exit code 0 = applied, 1 = not applied)\r\n"
                L"  --force, -f       Force re-apply even if already applied\r\n"
                L"  --quiet, -q       Suppress console output (log file is still written)\r\n"
                L"  --help, /?        Show this help\r\n\r\n"
                L"Exit code: 0 = success, 1 = failure\r\n";
            DWORD n; WriteConsoleW(g_con, u, (DWORD)wcslen(u), &n, nullptr);
        }
        if (!cliSrc.empty()) { if (g_img) { CfgPut(L"Source", g_srcPath); Log(L"已儲存來源圖檔：" + g_srcPath); } else rc = 1; }
        if (!rc && doStatus && !doApply && !doUnlock) { Log(L"套用狀態：" + StatusText()); rc = IsApplied() ? 0 : 1; }
        if (!rc && doUnlock) rc = UnlockA() ? 0 : 1;
        if (!rc && doApply) rc = ApplyA(force) ? 0 : 1;
        delete g_img; G::GdiplusShutdown(tok);
        if (g_con && !GetEnvironmentVariableW(L"SETLOGO_NOENTER", nullptr, 0)) PressEnter();  // bat 內執行時略過
        return rc;
    }
    g_icon = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 32, 32, 0);
    g_iconSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 16, 16, 0);
    if (!g_icon) g_icon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!g_iconSm) g_iconSm = g_icon;
    if (HRSRC rs = FindResourceW(hi, MAKEINTRESOURCEW(IDR_SEAL), RT_RCDATA)) {  // 內嵌 seal.png 作為介面 logo
        if (void* p = LockResource(LoadResource(hi, rs)))
            if (IStream* ms = SHCreateMemStream((const BYTE*)p, SizeofResource(hi, rs))) {
                G::Bitmap tmp(ms);
                if (tmp.GetLastStatus() == G::Ok) g_seal = tmp.Clone(0, 0, (INT)tmp.GetWidth(), (INT)tmp.GetHeight(), PixelFormat32bppARGB);
                ms->Release();
            }
    }

    WNDCLASSW wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = hi; wc.lpszClassName = L"SetPcLogoWnd";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.hIcon = g_icon; wc.hbrBackground = CreateSolidBrush(cBg);
    RegisterClassW(&wc);
    RECT r{ 0, 0, 780, 600 };
    DWORD st = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    AdjustWindowRect(&r, st, FALSE);
    CreateWindowW(wc.lpszClassName, L"SET-logo_x64 帳戶頭像統一工具  版本 " APP_VER, st, CW_USEDEFAULT, CW_USEDEFAULT,
        r.right - r.left, r.bottom - r.top, nullptr, nullptr, hi, nullptr);
    if (!g_wnd) return 1;
    SendMessageW(g_wnd, WM_SETICON, ICON_BIG, (LPARAM)g_icon);
    SendMessageW(g_wnd, WM_SETICON, ICON_SMALL, (LPARAM)g_iconSm);
    ShowWindow(g_wnd, SW_SHOW);
    Log(L"程式啟動，版本 " APP_VER);
    CheckEnv();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    delete g_img; delete g_seal;
    G::GdiplusShutdown(tok);
    if (mtx) CloseHandle(mtx);
    return 0;
}
