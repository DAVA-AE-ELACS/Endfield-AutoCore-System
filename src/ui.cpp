/*
 * 终末地集成工业辅助系统 BETA 3.0.0 —— Win32 原生界面 / 托盘 / 交互实现
 * 作者：大卫在塔卫二养鳄鱼
 * 该软件为开源项目
 *
 * 纯 Win32 + GDI 自绘（不依赖 .NET / WinForms / 任何第三方界面库）：
 *   - 左侧导航：功能（可展开 / 收起：自动拾取）→ 设置（含运行状态）→ 关于（运行日志独立窗口入口）
 *   - 三个页面：自动拾取 / 设置（含运行状态） / 关于（打开独立日志窗口）
 *   - 侧栏子菜单支持鼠标滚轮 / 滚动条上下滑动，并按 DPI 自适应缩放（Per-Monitor V2）
 *   - 提示音、日志、配置、控制器等由 app.cpp（C++）+ core_c.c（C）提供
 */
#include "ui.h"
#include "items_data.h"

#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <map>
#include <memory>
#include <vector>

namespace {

int g_dpi = 96;

void UiInitDpi()
{
    HDC dc = GetDC(nullptr);
    if (dc) {
        g_dpi = GetDeviceCaps(dc, LOGPIXELSX);
        ReleaseDC(nullptr, dc);
    }
    if (g_dpi <= 0) g_dpi = 96;
}

inline int S(int v) { return MulDiv(v, g_dpi, 96); }

RECT MkRect(int x, int y, int w, int h)
{
    RECT r;
    r.left = S(x);
    r.top = S(y);
    r.right = S(x + w);
    r.bottom = S(y + h);
    return r;
}

constexpr int kSidebarW = 262;
constexpr int kContentX = 263;

RECT ContentRect(int x, int y, int w, int h)
{
    RECT r = MkRect(x, y, w, h);
    OffsetRect(&r, S(kContentX), 0);
    return r;
}

/* ---- 配色（Windows 11 26H2 Fluent 风格，支持浅色 / 深色主题动态切换） ---- */
COLORREF kSidebarBack = RGB(243, 243, 243);
COLORREF kContentBack = RGB(249, 249, 249);
COLORREF kHoverBack = RGB(234, 234, 234);
COLORREF kPressBack = RGB(224, 224, 224);
COLORREF kSelectedBack = RGB(255, 255, 255);
COLORREF kSelectedFore = RGB(0, 95, 184);
COLORREF kTextMain = RGB(27, 27, 27);
COLORREF kTextSub = RGB(97, 97, 97);
COLORREF kDivider = RGB(237, 237, 237);
COLORREF kGreenBack = RGB(0, 95, 184);
COLORREF kGreenHover = RGB(26, 111, 192);
COLORREF kRedBack = RGB(196, 43, 28);
COLORREF kRedHover = RGB(166, 34, 22);
COLORREF kOrangeText = RGB(157, 93, 0);
COLORREF kGreenText = RGB(15, 123, 15);
COLORREF kCardBack = RGB(255, 255, 255);
COLORREF kWhite = RGB(255, 255, 255);
COLORREF kBorder = RGB(214, 214, 214);
COLORREF kCardBorder = RGB(229, 229, 229);
COLORREF kLogBg = RGB(250, 250, 250);
COLORREF kBlueBtn = RGB(0, 95, 184);
COLORREF kAccentHover = RGB(26, 111, 192);
COLORREF kAccentPress = RGB(0, 78, 153);
COLORREF kSmallHover = RGB(246, 246, 246);
COLORREF kSmallPress = RGB(232, 232, 232);
COLORREF kAccentLight = RGB(235, 243, 252);
COLORREF kAccentBorder = RGB(213, 229, 246);
COLORREF kToggleOff = RGB(240, 240, 240);
COLORREF kToggleBorder = RGB(138, 138, 138);
COLORREF kToggleKnob = RGB(90, 90, 90);
bool g_darkMode = false;

inline COLORREF Mix(COLORREF light, COLORREF dark) { return g_darkMode ? dark : light; }

void ApplyWin11Chrome(HWND hwnd, bool dark)
{
    if (!hwnd || !IsWindow(hwnd)) return;
    BOOL d = dark ? TRUE : FALSE;
    /* DWMWA_USE_IMMERSIVE_DARK_MODE = 20；Win11 圆角 = 33；标题栏颜色 = 35 / 文字颜色 = 36 */
    DwmSetWindowAttribute(hwnd, 20, &d, sizeof(d));
    int corner = 2; /* DWMWCP_ROUND —— Win11 26H2 Fluent 圆角窗口 */
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
    COLORREF cap = dark ? RGB(32, 32, 32) : RGB(243, 243, 243);
    COLORREF capText = dark ? RGB(255, 255, 255) : RGB(27, 27, 27);
    DwmSetWindowAttribute(hwnd, 35, &cap, sizeof(cap));
    DwmSetWindowAttribute(hwnd, 36, &capText, sizeof(capText));
    int backdrop = 2; /* DWMSBT_MAINWINDOW (Mica) */
    DwmSetWindowAttribute(hwnd, 38, &backdrop, sizeof(backdrop));
}

void ApplyUiTheme(bool dark)
{
    g_darkMode = dark;
    if (!dark) {
        kSidebarBack = RGB(243, 243, 243); kContentBack = RGB(249, 249, 249);
        kHoverBack = RGB(234, 234, 234); kPressBack = RGB(224, 224, 224);
        kSelectedBack = RGB(255, 255, 255); kSelectedFore = RGB(0, 95, 184);
        kTextMain = RGB(27, 27, 27); kTextSub = RGB(97, 97, 97); kDivider = RGB(237, 237, 237);
        kGreenBack = RGB(0, 95, 184); kGreenHover = RGB(26, 111, 192);
        kRedBack = RGB(196, 43, 28); kRedHover = RGB(166, 34, 22);
        kOrangeText = RGB(157, 93, 0); kGreenText = RGB(15, 123, 15);
        kCardBack = RGB(255, 255, 255); kWhite = RGB(255, 255, 255);
        kBorder = RGB(214, 214, 214); kCardBorder = RGB(229, 229, 229); kLogBg = RGB(250, 250, 250);
        kBlueBtn = RGB(0, 95, 184); kAccentHover = RGB(26, 111, 192); kAccentPress = RGB(0, 78, 153);
        kSmallHover = RGB(246, 246, 246); kSmallPress = RGB(232, 232, 232);
        kAccentLight = RGB(235, 243, 252); kAccentBorder = RGB(213, 229, 246);
        kToggleOff = RGB(240, 240, 240); kToggleBorder = RGB(138, 138, 138); kToggleKnob = RGB(90, 90, 90);
    } else {
        /* Win11 26H2 深色 Fluent：Mica 深灰底、分层卡片、柔和描边、浅蓝强调色 */
        kSidebarBack = RGB(32, 32, 32); kContentBack = RGB(38, 38, 38);
        kHoverBack = RGB(54, 54, 54); kPressBack = RGB(64, 64, 64);
        kSelectedBack = RGB(45, 45, 45); kSelectedFore = RGB(96, 205, 255);
        kTextMain = RGB(255, 255, 255); kTextSub = RGB(196, 196, 196); kDivider = RGB(58, 58, 58);
        kGreenBack = RGB(0, 120, 212); kGreenHover = RGB(42, 141, 224);
        kRedBack = RGB(196, 43, 28); kRedHover = RGB(220, 62, 46);
        kOrangeText = RGB(252, 198, 88); kGreenText = RGB(108, 203, 95);
        kCardBack = RGB(43, 43, 43); kWhite = RGB(255, 255, 255);
        kBorder = RGB(74, 74, 74); kCardBorder = RGB(61, 61, 61); kLogBg = RGB(30, 30, 30);
        kBlueBtn = RGB(0, 120, 212); kAccentHover = RGB(42, 141, 224); kAccentPress = RGB(0, 99, 177);
        kSmallHover = RGB(52, 52, 52); kSmallPress = RGB(64, 64, 64);
        kAccentLight = RGB(30, 58, 82); kAccentBorder = RGB(45, 90, 128);
        kToggleOff = RGB(58, 58, 58); kToggleBorder = RGB(140, 140, 140); kToggleKnob = RGB(200, 200, 200);
    }
}

/* ---- GDI+（只用于生成抗锯齿托盘 / 窗口图标） ---- */
ULONG_PTR g_gdiplusToken = 0;
void EnsureGdiplus()
{
    static std::once_flag once;
    std::call_once(once, [] {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&g_gdiplusToken, &input, nullptr);
    });
}

HICON CreateLetterIconGdiplus(COLORREF bg, wchar_t letter, int size, float fontPx)
{
    EnsureGdiplus();
    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!color || !bits) return nullptr;
    {
        Gdiplus::Bitmap bmp(size, size, size * 4, PixelFormat32bppARGB, (BYTE*)bits);
        Gdiplus::Graphics g(&bmp);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        int inset = (std::max)(1, size / 16);
        Gdiplus::SolidBrush brush(Gdiplus::Color(255, GetRValue(bg), GetGValue(bg), GetBValue(bg)));
        g.FillEllipse(&brush, inset, inset, size - inset * 2 - 1, size - inset * 2 - 1);
        Gdiplus::FontFamily ff(L"Segoe UI");
        Gdiplus::Font font(&ff, fontPx, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::StringFormat sf;
        sf.SetAlignment(Gdiplus::StringAlignmentCenter);
        sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        wchar_t text[2] = {letter, L'\0'};
        g.DrawString(text, 1, &font, Gdiplus::RectF(0.0f, -1.0f, (float)size, (float)size), &sf, &white);
    }
    HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
    ICONINFO ii;
    ZeroMemory(&ii, sizeof(ii));
    ii.fIcon = TRUE;
    ii.hbmColor = color;
    ii.hbmMask = mask;
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(color);
    DeleteObject(mask);
    return icon;
}

std::map<int, Gdiplus::Bitmap*>& IconBitmapCache()
{
    static std::map<int, Gdiplus::Bitmap*> cache;
    return cache;
}

Gdiplus::Bitmap* LoadResIcon(HINSTANCE hInst, int resId)
{
    auto& cache = IconBitmapCache();
    auto it = cache.find(resId);
    if (it != cache.end()) return it->second;
    Gdiplus::Bitmap* out = nullptr;
    HRSRC hrs = FindResourceW(hInst, MAKEINTRESOURCEW(resId), RT_RCDATA);
    if (hrs) {
        HGLOBAL hg = LoadResource(hInst, hrs);
        DWORD sz = SizeofResource(hInst, hrs);
        const void* data = hg ? LockResource(hg) : nullptr;
        if (data && sz > 0) {
            HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sz);
            if (mem) {
                void* dst = GlobalLock(mem);
                if (dst) {
                    memcpy(dst, data, sz);
                    GlobalUnlock(mem);
                    IStream* stream = nullptr;
                    if (SUCCEEDED(CreateStreamOnHGlobal(mem, TRUE, &stream)) && stream) {
                        EnsureGdiplus();
                        out = Gdiplus::Bitmap::FromStream(stream);
                        stream->Release();
                    }
                } else {
                    GlobalFree(mem);
                }
            }
        }
    }
    cache[resId] = out;
    return out;
}

void CopyText(wchar_t* dst, size_t cap, const std::wstring& src)
{
    if (!dst || cap == 0) return;
    size_t n = (std::min)(src.size(), cap - 1);
    memcpy(dst, src.data(), n * sizeof(wchar_t));
    dst[n] = L'\0';
}

bool FileExistsUi(const std::wstring& path)
{
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* ---- 页面 / 控件 ID ---- */
enum class Page { Pickup, Settings, About };

enum Id {
    ID_NONE = 0,
    ID_NAV_GROUP,
    ID_NAV_PICKUP,
    ID_NAV_PICKUP_EXPAND,
    ID_NAV_COLLECT,
    ID_NAV_CHEST,
    ID_NAV_SKIP,
    ID_CHK_NAV_PICKUP,
    ID_CHK_NAV_COLLECT,
    ID_CHK_NAV_CHEST,
    ID_CHK_NAV_SKIP,
    ID_CHK_AUTO_PICKUP,
    ID_CHK_AUTO_COLLECT,
    ID_CHK_AUTO_CHEST,
    ID_CHK_AUTO_SKIP,
    ID_NAV_SETTINGS,
    ID_NAV_ABOUT,
    ID_NAV_SCROLLBAR,
    ID_BTN_TOGGLE,
    ID_COMBO_HOTKEY,
    ID_COMBO_PICKUPKEY,
    ID_COMBO_LANGUAGE,
    ID_SPIN_HOLD_UP,
    ID_SPIN_HOLD_DOWN,
    ID_SPIN_INTERVAL_UP,
    ID_SPIN_INTERVAL_DOWN,
    ID_SPIN_MAX_UP,
    ID_SPIN_MAX_DOWN,
    ID_CHK_ESC,
    ID_BTN_REFRESH_MON,
    ID_COMBO_LOGFILTER,
    ID_BTN_LOG_REFRESH,
    ID_BTN_LOG_CLEAR,
    ID_CHK_LOG_AUTOSCROLL,
    ID_CHK_STARTUP,
    ID_CHK_AUTOSTART,
    ID_CHK_STARTMIN,
    ID_CHK_EXITONCLOSE,
    ID_CHK_PREVENT_SLEEP,
    ID_CHK_NOTIFY,
    ID_CHK_HOTKEYGAMEONLY,
    ID_CHK_MEMTRIM,
    ID_CHK_SOUND,
    ID_CHK_DARKMODE,
    ID_SLIDER_VOLUME,
    ID_BTN_TESTSOUND,
    ID_BTN_RESET,
    ID_CHK_DRYRUN,
    ID_SPIN_TRIM_UP,
    ID_SPIN_TRIM_DOWN,
    ID_BTN_DEV_CLEARLOG,
    ID_BTN_VERSION,
    ID_BTN_ABOUT_CONFIG,
    ID_BTN_ABOUT_LOG,
    ID_BTN_ABOUT_LOGDIR,
    ID_BTN_ABOUT_LOGWIN,
    ID_EXPLORE_HEADER = 12300,
    ID_EXPLORE_BASE = 12000,
    ID_ITEM_BASE = 10000,
    ID_GROUP_BASE = 12100,
    ID_GROUPALL_BASE = 12200,
};

constexpr int IDC_LOGEDIT = 0x3001;

enum FontIdx {
    FT_TITLE = 0,
    FT_BRAND,
    FT_BADGE,
    FT_NAV,
    FT_NAVB,
    FT_BODY,
    FT_BODYB,
    FT_USUB,
    FT_SUB85,
    FT_SECTION,
    FT_BTN,
    FT_BTNB,
    FT_APPNAME,
    FT_VERSION,
    FT_AUTHOR,
    FT_LOG,
    FT_COUNT
};

/* ---- 文案常量 ---- */
const wchar_t* const kTextEscBefore =
    L"开始前先按一次 Esc（先从协议终端 / 档案界面返回大世界；在大世界内请勿勾选）";
const wchar_t* const kTextStartup = L"开机自动启动（登录 Windows 后自动运行本程序）";
const wchar_t* const kTextAutoStart = L"启动程序后立即开始自动拾取";
const wchar_t* const kTextStartMin = L"启动时最小化到托盘，不弹出主界面（下次启动生效）";
const wchar_t* const kTextExitOnClose = L"关闭主窗口时直接退出软件（不隐藏到托盘）";
const wchar_t* const kTextPreventSleep = L"运行期间阻止系统自动休眠 / 熄屏（挂机拾取时保持不休眠）";
const wchar_t* const kTextNotify = L"状态切换托盘气泡（游戏/全屏时不弹）";
const wchar_t* const kTextHotkeyGameOnly =
    L"仅在终末地或本程序位于前台时响应全局快捷键（其他窗口里按快捷键不会误触）";
const wchar_t* const kTextMemTrim = L"空闲时自动回收内存（内存回退）";
const wchar_t* const kTextSound = L"状态切换时播放提示音（开始 / 停止 / 暂停 / 恢复各不相同）";
const wchar_t* const kTextDryRun = L"演练模式：只识别游戏窗口 / 前台，不发送任何按键（切换时会先停止当前拾取）";
const wchar_t* const kTextAutoScroll = L"自动滚动到底部";
const wchar_t* const kHotkeyNoneLabel = L"不设置";

/* ---- 文本 / 绘制辅助 ---- */
struct GdiCache {
    HFONT fonts[FT_COUNT] = {nullptr};
    std::map<COLORREF, HBRUSH> brushes;
    HBRUSH Brush(COLORREF c)
    {
        auto it = brushes.find(c);
        if (it != brushes.end()) return it->second;
        HBRUSH b = CreateSolidBrush(c);
        brushes[c] = b;
        return b;
    }
    static HFONT MakeFont(int pt10, int weight, bool mono)
    {
        LOGFONTW lf;
        ZeroMemory(&lf, sizeof(lf));
        lf.lfHeight = -MulDiv(pt10, g_dpi, 720);
        lf.lfWeight = weight;
        lf.lfCharSet = DEFAULT_CHARSET;
        lf.lfQuality = CLEARTYPE_QUALITY;
        wcscpy(lf.lfFaceName, mono ? L"Consolas" : L"Microsoft YaHei UI");
        return CreateFontIndirectW(&lf);
    }
    void CreateFonts()
    {
        fonts[FT_TITLE] = MakeFont(150, 700, false);
        fonts[FT_BRAND] = MakeFont(95, 700, false);
        fonts[FT_BADGE] = MakeFont(75, 700, false);
        fonts[FT_NAV] = MakeFont(95, 400, false);
        fonts[FT_NAVB] = MakeFont(95, 700, false);
        fonts[FT_BODY] = MakeFont(95, 400, false);
        fonts[FT_BODYB] = MakeFont(95, 700, false);
        fonts[FT_USUB] = MakeFont(90, 400, false);
        fonts[FT_SUB85] = MakeFont(85, 400, false);
        fonts[FT_SECTION] = MakeFont(105, 700, false);
        fonts[FT_BTN] = MakeFont(90, 400, false);
        fonts[FT_BTNB] = MakeFont(100, 700, false);
        fonts[FT_APPNAME] = MakeFont(145, 700, false);
        fonts[FT_VERSION] = MakeFont(100, 700, false);
        fonts[FT_AUTHOR] = MakeFont(130, 700, false);
        fonts[FT_LOG] = MakeFont(90, 400, true);
    }
    void Init() { CreateFonts(); }
    void RecreateFonts()
    {
        for (auto& f : fonts) {
            if (f) DeleteObject(f);
            f = nullptr;
        }
        CreateFonts();
    }
    void Destroy()
    {
        for (auto& f : fonts) {
            if (f) DeleteObject(f);
            f = nullptr;
        }
        for (auto& kv : brushes) DeleteObject(kv.second);
        brushes.clear();
    }
};

void FillRectC(HDC dc, const RECT& r, COLORREF c, GdiCache& g)
{
    FillRect(dc, &r, g.Brush(c));
}

void FillRoundC(HDC dc, const RECT& r, int radius, COLORREF fill, GdiCache& g)
{
    HBRUSH br = g.Brush(fill);
    HGDIOBJ oldB = SelectObject(dc, br);
    HGDIOBJ oldP = SelectObject(dc, GetStockObject(NULL_PEN));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius * 2, radius * 2);
    SelectObject(dc, oldP);
    SelectObject(dc, oldB);
}

void FillRoundBorderC(HDC dc, const RECT& r, int radius, COLORREF fill, COLORREF border, int bw, GdiCache& g)
{
    HBRUSH br = g.Brush(fill);
    HPEN pen = CreatePen(PS_SOLID, bw, border);
    HGDIOBJ oldB = SelectObject(dc, br);
    HGDIOBJ oldP = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius * 2, radius * 2);
    SelectObject(dc, oldP);
    SelectObject(dc, oldB);
    DeleteObject(pen);
}

void DrawCardC(HDC dc, const RECT& r, GdiCache& g)
{
    FillRoundBorderC(dc, r, S(8), kCardBack, kCardBorder, 1, g);
}

void DrawToggleC(HDC dc, const RECT& r, bool on, bool hover, bool enabled, GdiCache& g)
{
    COLORREF fill, border, knob;
    if (!enabled) {
        fill = Mix(RGB(243, 243, 243), RGB(58, 58, 58));
        border = Mix(RGB(200, 200, 200), RGB(80, 80, 80));
        knob = Mix(RGB(170, 170, 170), RGB(110, 110, 110));
    } else if (on) {
        fill = hover ? kAccentHover : kBlueBtn;
        border = fill;
        knob = kWhite;
    } else {
        fill = hover ? Mix(RGB(246, 246, 246), RGB(52, 52, 52)) : kToggleOff;
        border = kToggleBorder;
        knob = kToggleKnob;
    }
    int h = r.bottom - r.top;
    FillRoundBorderC(dc, r, h / 2, fill, border, 1, g);
    int pad = S(3);
    int d = h - pad * 2;
    int x = on ? (r.right - pad - d) : (r.left + pad);
    HBRUSH br = g.Brush(knob);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, x, r.top + pad, x + d, r.top + pad + d);
    SelectObject(dc, op);
    SelectObject(dc, ob);
}


/* ---- 界面语言（简体中文 / 繁體中文 BETA / English BETA） ---- */
enum class UiLang { ZhCN, ZhTW, En };
UiLang g_lang = UiLang::ZhCN;
void ApplyUiLanguage(const std::string& code)
{
    if (code == "zh-TW") g_lang = UiLang::ZhTW;
    else if (code == "en-US") g_lang = UiLang::En;
    else g_lang = UiLang::ZhCN;
}

std::wstring ToTraditional(const std::wstring& s)
{
    static std::map<wchar_t, wchar_t> m;
    static bool init = false;
    if (!init) {
        init = true;
        static const wchar_t* list =
            L"设設关關于於动動业業辅輔统統启啟与與声聲测測试試复復认認开開发發选選择擇语語换換后後标標注註记記录錄览覽独獨级級别別筛篩仅僅错錯误誤时時显顯实實滚滾较較长長间間连連点點击擊钮鈕宽寬围圍让讓从從将將还還个個么麼这這过過进進门門问問页頁项項计計图圖签簽闭閉隐隱简簡繁繁體體输輸运運营營权權确確护護节節盘盤储儲仓倉库庫单單载載转轉观觀志誌鼠鍵热熱继繼续續暂暫树樹线線条條务務态態资資费費购購买買卖賣账帳号號码碼验驗证證锁鎖夹夾标题題按按播播量量级級别別目目录錄清空刷新打打开開配配打打开開板板";
        for (const wchar_t* p = list; p[0] && p[1]; p += 2) m[p[0]] = p[1];
    }
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t c : s) {
        auto it = m.find(c);
        out.push_back(it == m.end() ? c : it->second);
    }
    return out;
}

const std::map<std::wstring, std::wstring>& EnDict()
{
    static const std::map<std::wstring, std::wstring> d = {
        {L"▾  功能", L"▾  Features"}, {L"▸  功能", L"▸  Features"},
        {L"自动拾取", L"Auto Pickup"}, {L"设置", L"Settings"}, {L"关于", L"About"},
        {L"在下方「自动拾取物品配置」中按分类勾选物品与综合探索动作，滚轮可上下滚动，勾选后立即生效。", L"Tick items and explore actions below; scroll with the mouse wheel. Changes take effect immediately."},
        {L"状态", L"Status"}, {L"开始任务", L"Start"}, {L"停止任务", L"Stop"},
        {L"快捷键", L"Hotkey"}, {L"全局快捷键（仅前台生效，可在设置里改）", L"Global hotkey (foreground only; change in Settings)"},
        {L"拾取参数", L"Pickup timing"}, {L"拾取键", L"Pickup key"},
        {L"默认 F：长按该键拾取；如果游戏内交互键改过键可在这里改", L"Default F. Long-press to pick up; change if you rebound it in game."},
        {L"每轮长按 (毫秒)", L"Hold per round (ms)"}, {L"轮次间隔 (毫秒)", L"Interval (ms)"},
        {L"轮次上限 (0=无限)", L"Round limit (0=unlimited)"},
        {L"完成设定轮数后自动停止并提示；0 表示一直循环", L"Stop after the set number of rounds; 0 loops forever"},
        {L"开始前先按一次 Esc（先从协议终端 / 档案界面返回大世界；在大世界内请勿勾选）", L"Press Esc once before starting (return to open world from terminal/archive; leave off in open world)"},
        {L"修改后立即生效，并自动写入 AutoPickup.ini。循环为：长按拾取键 → 松开 → 等待间隔 → 再长按。", L"Changes apply immediately and are saved to AutoPickup.ini. Loop: hold key → release → interval → hold again."},
        {L"自动拾取物品配置", L"Auto-pickup item config"}, {L"图标 + 勾选框，勾选后立即生效", L"Tick items to enable them immediately"},
        {L"自动拾取（长按）", L"Auto pickup (hold)"}, {L"自动采集（OCR）", L"Auto gather (OCR)"},
        {L"自动开启宝箱（OCR）", L"Auto open chests (OCR)"}, {L"自动跳过剧情（Esc）", L"Auto skip story (Esc)"},
        {L"附加关键词", L"Extra keywords"}, {L"逗号分隔；留空则只按勾选内容匹配", L"Comma separated; empty means match ticked items only"},
        {L"综合探索", L"Explore actions"}, {L"采集 / 打开 / 触碰 / 查看 / 收集（按画面文字匹配）", L"Gather / Open / Touch / View / Collect (match on-screen text)"},
        {L"全选", L"All"}, {L"采集", L"Gather"}, {L"打开", L"Open"}, {L"触碰", L"Touch"}, {L"查看", L"View"}, {L"收集", L"Collect"},
        {L"场景交互动作，请在下方「综合探索」勾选", L"Scene action: tick under Explore actions below"},
        {L"该分类通过下方「综合探索」中的「打开 / 触碰 / 查看」生效。", L"This category is controlled by Open / Touch / View in Explore actions below."},
        {L"使用提示", L"Tips"},
        {L"识别方式：用 Windows 内置中文 OCR 读取画面前景文字，命中「已勾选物品名称 / 综合探索动作 / 附加关键词」任一才触发单点拾取键 10 下（每下 30ms）。\r\n「自动采集」「自动开启宝箱」分别自动加入关键词「采集」「打开」；只勾物品名称只匹配显示该名称的提示。不勾选任何物品 / 综合探索 / 模块时 OCR 不工作。\r\n物品名称与图标来自森空岛终末地 WIKI（自然资源、珍贵材料归入「采集」，采集材料归入「收集」）；「打开 / 触碰 / 查看」属于场景交互动作，在「综合探索」中勾选。\r\n只在前台为终末地窗口时截屏 / 发键，不读内存、不注入游戏；OCR 依赖系统「中文(简体)」语言组件。全屏独占若捕获失败请改用无边框窗口。",
         L"Recognition: Windows built-in Chinese OCR reads on-screen text; a hit on any ticked item / explore action / extra keyword triggers 10 quick pickup-key taps (30 ms each).\r\nAuto gather / Auto open chests add the keywords Gather / Open. With no item or action ticked, OCR stays off.\r\nOnly captures and sends keys when Endfield is foreground; no memory reading, no injection. Fullscreen exclusive may fail; use borderless windowed."},
        {L"常规设置会立即生效并写入 AutoPickup.ini（标注「下次启动生效」的除外）。", L"Settings apply immediately and are saved to AutoPickup.ini (except items marked next launch)."},
        {L"启动与窗口", L"Startup & window"}, {L"运行与通知", L"Run & notifications"},
        {L"开机自动启动（登录 Windows 后自动运行本程序）", L"Launch at Windows login"},
        {L"启动程序后立即开始自动拾取", L"Start auto pickup when app launches"},
        {L"启动时最小化到托盘，不弹出主界面（下次启动生效）", L"Start minimized to tray (next launch)"},
        {L"关闭主窗口时直接退出软件（不隐藏到托盘）", L"Exit app when closing main window (do not hide to tray)"},
        {L"运行期间阻止系统自动休眠 / 熄屏（挂机拾取时保持不休眠）", L"Prevent sleep / display off while running"},
        {L"状态切换托盘气泡（游戏/全屏时不弹）", L"Tray balloon on state change (silent while game is fullscreen)"},
        {L"仅在终末地或本程序位于前台时响应全局快捷键（其他窗口里按快捷键不会误触）", L"Global hotkey only when Endfield or this app is foreground"},
        {L"空闲时自动回收内存（内存回退）", L"Trim memory while idle"},
        {L"状态切换时播放提示音（开始 / 停止 / 暂停 / 恢复各不相同）", L"Play cues on state change (start / stop / pause / resume)"},
        {L"提示音音量", L"Cue volume"}, {L"测试提示音", L"Test cue"},
        {L"语言 / Language", L"Language / 语言"}, {L"更改语言", L"Interface language"},
        {L"繁體中文 / English 为 BETA 测试项，切换后立即生效", L"繁體中文 / English are BETA; changes apply immediately"},
        {L"深色模式（BETA）", L"Dark mode (BETA)"},
        {L"深色模式：Win11 26H2 Fluent 风格，切换后立即生效", L"Dark mode: Win11 26H2 Fluent style, applies immediately"},
        {L"运行状态", L"Runtime status"}, {L"刷新检测", L"Refresh"}, {L"自动拾取", L"Auto pickup"},
        {L"游戏窗口", L"Game window"}, {L"窗口标题", L"Window title"}, {L"恢复默认设置", L"Restore defaults"},
        {L"开发者选项", L"Developer options"},
        {L"仅开发调试用 · 已内置在「设置」页（BETA 3.0.0 起无需连点版本号）", L"Debug only · Always available in Settings (since BETA 3.0.0)"},
        {L"演练模式：只识别窗口，不发送任何按键", L"Dry run: detect window only, send no keys"},
        {L"内存回收间隔(秒)", L"Trim interval (s)"}, {L"清空日志", L"Clear log"},
        {L"命令行 --dry-run 强制演练；--no-hotkey 测试时不注册全局快捷键。", L"CLI: --dry-run forces dry run; --no-hotkey skips global hotkey."},
        {L"演练模式：只识别窗口，不发送任何按键（切换时会先停止当前拾取）", L"Dry run: detect only, send no keys (stops current pickup when toggled)"},
        {L"自动滚动到底部", L"Auto-scroll to bottom"}, {L"不设置", L"None"},
        {L"终末地集成工业辅助系统", L"Endfield AutoCore System"}, {L"Endfield AutoCore System · ELACS", L"Endfield AutoCore System · ELACS"},
        {L"作者", L"Author"}, {L"独立开发 / 维护 · 一个喜欢在塔卫二养鳄鱼的终末地玩家，顺手做的轻量桌面小工具。", L"Independently developed and maintained by a Endfield player who keeps crocodiles on Talos-II."},
        {L"该软件为开源项目", L"Open source"}, {L"单文件 exe · 免安装", L"Single exe · portable"}, {L"C11 核心 + C++17 界面", L"C11 core + C++17 UI"},
        {L"打开配置文件", L"Open config"}, {L"打开日志文件", L"Open log file"}, {L"打开日志目录", L"Open log folder"}, {L"打开日志", L"Open log"}, {L"清空日志", L"Clear log"},
        {L"「打开日志」会在独立窗口中查看实时运行日志（级别筛选、自动滚动、打开日志文件 / 目录、清空日志）；关闭日志窗口不会退出程序，也不影响自动拾取。\r\n日志文件：", L"Open log shows live logs in a separate window (level filter, auto-scroll, open file/folder, clear). Closing the log window does not exit the app or stop pickup.\r\nLog file: "},
        {L"运行日志", L"Run log"}, {L"级别", L"Level"}, {L"立即刷新", L"Refresh"},
        {L"全部级别", L"All levels"}, {L"仅警告与错误", L"Warnings & errors"}, {L"仅错误", L"Errors only"},
        {L"（暂无符合条件的日志）", L"(No matching log entries)"},
        {L"版本：", L"Version: "}, {L"界面语言：", L"Language: "},
    };
    return d;
}

std::wstring TrText(const std::wstring& s)
{
    if (g_lang == UiLang::ZhCN) return s;
    if (g_lang == UiLang::ZhTW) return ToTraditional(s);
    const auto& d = EnDict();
    auto it = d.find(s);
    if (it != d.end()) return it->second;
    if (s.rfind(L"版本：", 0) == 0) return L"Version: " + s.substr(3);
    if (s == L"简体中文") return L"简体中文 (Simplified Chinese)";
    if (s == L"繁體中文") return L"繁體中文 (Traditional Chinese)";
    if (s == L"English") return L"English";
    if (s == L"自动采集") return L"Auto gather";
    if (s == L"自动开启探索宝箱") return L"Auto open chests";
    if (s == L"自动跳过剧情") return L"Auto skip story";
    if (s == L"已停止") return L"Stopped";
    if (s == L"最终地集成工业辅助系统 BETA 3.0.0") return L"Endfield AutoCore System BETA 3.0.0";
    return s;
}

void DrawTextC(HDC dc, const std::wstring& text, RECT r, COLORREF color, HFONT font, UINT flags)
{
    if (!font || text.empty()) return;
    std::wstring shown = TrText(text);
    HGDIOBJ oldF = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, shown.c_str(), (int)shown.size(), &r, flags | DT_NOPREFIX);
    SelectObject(dc, oldF);
}

SIZE MeasureTextC(HFONT font, const std::wstring& text)
{
    SIZE sz = {0, 0};
    if (!font || text.empty()) return sz;
    std::wstring shown = TrText(text);
    HDC dc = GetDC(nullptr);
    HGDIOBJ oldF = SelectObject(dc, font);
    RECT r = {0, 0, 0, 0};
    DrawTextW(dc, shown.c_str(), (int)shown.size(), &r, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
    sz.cx = r.right - r.left;
    sz.cy = r.bottom - r.top;
    SelectObject(dc, oldF);
    ReleaseDC(nullptr, dc);
    return sz;
}

std::wstring FormatDuration(double seconds)
{
    if (seconds < 0) seconds = 0;
    int total = (int)floor(seconds);
    int h = total / 3600;
    int m = (total % 3600) / 60;
    int s = total % 60;
    if (h > 0) return Format(L"%d:%02d:%02d", h, m, s);
    return Format(L"%02d:%02d", m, s);
}

std::wstring BuildStatusText(AutoPickupController::RunState state, int rounds, const std::wstring& reason, double elapsed)
{
    if (state == AutoPickupController::Running) {
        return Format(L"运行中 · 已完成 %d 轮 · 已运行 %s", rounds, FormatDuration(elapsed).c_str());
    }
    if (state == AutoPickupController::Paused) {
        return Format(L"已暂停：%s（已运行 %s · 第 %d 轮）", reason.c_str(), FormatDuration(elapsed).c_str(), rounds);
    }
    if (rounds > 0 || elapsed > 0.5) {
        return Format(L"已停止（上次 %d 轮 · 用时 %s）", rounds, FormatDuration(elapsed).c_str());
    }
    return L"已停止";
}

std::wstring StatusText(AutoPickupController::RunState s, int rounds, const std::wstring& reason)
{
    if (s == AutoPickupController::Running) return Format(L"运行中，第 %d 轮", rounds);
    if (s == AutoPickupController::Paused) return L"已暂停（" + reason + L"）";
    return L"已停止";
}

bool PassLogFilter(const std::wstring& line, int filter)
{
    if (filter <= 0) return true;
    bool isWarn = line.size() >= 28 && line.compare(24, 4, L"WARN") == 0;
    bool isError = line.size() >= 29 && line.compare(24, 5, L"ERROR") == 0;
    if (filter == 1) return isWarn || isError;
    return isError;
}

const wchar_t* kLogFilterItems[3] = {L"全部级别", L"仅警告与错误", L"仅错误"};
const wchar_t* kPickupKeys[8] = {L"F", L"E", L"Q", L"R", L"T", L"G", L"X", L"C"};
const wchar_t* kPickerBigKeys[12] = {L"F1", L"F2", L"F3", L"F4", L"F5", L"F6", L"F7", L"F8", L"F9", L"F10", L"F11", L"F12"};

}  // namespace

namespace {

/* ---- 独立日志窗口使用的本地绘制辅助（不做侧栏偏移） ---- */
static bool ContainsPt(const RECT& r, POINT p) { return PtInRect(&r, p) != FALSE; }

RECT LocalCheckRect(int x, int y, const wchar_t* text, HFONT font)
{
    SIZE sz = MeasureTextC(font, text);
    RECT box = MkRect(x, y + 3, 16, 16);
    RECT tr = MkRect(x + 22, y, 10, 24);
    tr.right = tr.left + sz.cx + S(4);
    RECT r = {box.left, (std::min)(box.top, tr.top), (std::max)(box.right, tr.right), (std::max)(box.bottom, tr.bottom)};
    return r;
}

void DrawCheckLocal(HDC dc, int x, int y, const wchar_t* text, bool checked, bool hover, HFONT font, GdiCache& g)
{
    RECT box = MkRect(x, y + 3, 16, 16);
    COLORREF fill = checked ? kBlueBtn : kWhite;
    COLORREF border = checked ? kBlueBtn : (hover ? kSelectedFore : Mix(RGB(148, 163, 184), RGB(124, 134, 148)));
    FillRoundBorderC(dc, box, S(3), fill, border, 1, g);
    if (checked) {
        HPEN pen = CreatePen(PS_SOLID, (std::max)(1, S(2)), kWhite);
        HGDIOBJ oldP = SelectObject(dc, pen);
        POINT pts[3];
        pts[0].x = box.left + S(4);
        pts[0].y = box.top + S(8);
        pts[1].x = box.left + S(7);
        pts[1].y = box.top + S(11);
        pts[2].x = box.left + S(12);
        pts[2].y = box.top + S(5);
        Polyline(dc, pts, 3);
        SelectObject(dc, oldP);
        DeleteObject(pen);
    }
    RECT tr = MkRect(x + 22, y, 420, 24);
    DrawTextC(dc, text, tr, kTextMain, font, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void DrawSmallBtnLocal(HDC dc, const RECT& r, const std::wstring& text, bool hover, bool pressed, GdiCache& g)
{
    COLORREF bg = Mix(RGB(253, 253, 253), RGB(43, 43, 43));
    if (pressed) bg = Mix(RGB(234, 234, 234), RGB(54, 54, 54));
    else if (hover) bg = Mix(RGB(246, 246, 246), RGB(52, 52, 52));
    FillRoundBorderC(dc, r, S(5), bg, Mix(RGB(214, 214, 214), RGB(74, 74, 74)), 1, g);
    DrawTextC(dc, text, r, kTextMain, g.fonts[FT_BTN], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

/* ================================================================== */
/* LogWindow —— 独立的运行日志窗口（从「关于」或托盘菜单打开）            */
/* ================================================================== */
class LogWindow {
public:
    LogWindow(TrayApp* owner, HINSTANCE hInst, HWND ownerHwnd);
    ~LogWindow();
    LogWindow(const LogWindow&) = delete;
    LogWindow& operator=(const LogWindow&) = delete;

    HWND Hwnd() const { return hwnd_; }
    void ShowAndActivate();
    void SyncLog();
    void DestroyNow();

private:
    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT OnMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void EnsureCreated();
    bool OnCreate(HWND hwnd);
    void OnFinalDestroy();
    void Paint();
    void LayoutChildren();
    void ApplyDpi(UINT newDpi, const RECT* suggested);
    int HitTest(POINT pt) const;
    void Activate(int id);
    int ShowComboPopup(const RECT& rect, const std::vector<std::wstring>& items, int selected);
    RECT LogBox() const;

    TrayApp* owner_;
    HINSTANCE hInst_;
    HWND ownerHwnd_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND hEdit_ = nullptr;
    HICON icon_ = nullptr;
    GdiCache gdi_;
    int cw_ = 0;
    int ch_ = 0;
    int filter_ = 0;
    bool autoScroll_ = true;
    bool tracing_ = false;
    int hoverId_ = ID_NONE;
    int pressedId_ = ID_NONE;
    std::wstring lastText_;
    bool lastValid_ = false;
};

LogWindow::LogWindow(TrayApp* owner, HINSTANCE hInst, HWND ownerHwnd)
    : owner_(owner), hInst_(hInst), ownerHwnd_(ownerHwnd)
{
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProcStatic;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"AutoPickupBeta300Log";
    RegisterClassExW(&wc);
    EnsureCreated();
}

LogWindow::~LogWindow()
{
    if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
    hwnd_ = nullptr;
    if (icon_) {
        DestroyIcon(icon_);
        icon_ = nullptr;
    }
    gdi_.Destroy();
}

void LogWindow::EnsureCreated()
{
    if (hwnd_ && IsWindow(hwnd_)) return;
    RECT wr = {0, 0, S(860), S(600)};
    AdjustWindowRectEx(&wr, WS_OVERLAPPEDWINDOW, FALSE, 0);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    RECT ref = {0, 0, 0, 0};
    if (ownerHwnd_ && IsWindow(ownerHwnd_)) GetWindowRect(ownerHwnd_, &ref);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    if (ref.right - ref.left <= 0) ref = wa;
    int x = ref.left + ((ref.right - ref.left) - w) / 2;
    int y = ref.top + ((ref.bottom - ref.top) - h) / 2;
    if (x < wa.left) x = wa.left;
    if (y < wa.top) y = wa.top;
    /* 独立顶层窗口（不设 owner）：主窗口最小化到托盘时日志窗口仍可单独显示 / 关闭 */
    hwnd_ = CreateWindowExW(0, L"AutoPickupBeta300Log", L"运行日志 — 终末地集成工业辅助系统 BETA 3.0.0", WS_OVERLAPPEDWINDOW, x, y, w,
                            h, nullptr, nullptr, hInst_, this);
    if (hwnd_) ApplyWin11Chrome(hwnd_, g_darkMode);
    if (hwnd_ && !icon_) {
        HICON ico = (HICON)LoadImageW(hInst_, MAKEINTRESOURCEW(1), IMAGE_ICON, S(32), S(32), LR_DEFAULTCOLOR);
        if (ico) {
            icon_ = ico;
            SendMessageW(hwnd_, WM_SETICON, ICON_BIG, (LPARAM)ico);
            SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, (LPARAM)ico);
        }
    }
}

bool LogWindow::OnCreate(HWND hwnd)
{
    hwnd_ = hwnd;
    gdi_.Init();
    cw_ = S(860);
    ch_ = S(600);
    hEdit_ = CreateWindowExW(0, L"EDIT", L"",
                             WS_CHILD | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_READONLY, 0,
                             0, 10, 10, hwnd_, (HMENU)(INT_PTR)IDC_LOGEDIT, hInst_, nullptr);
    if (hEdit_) {
        SendMessageW(hEdit_, WM_SETFONT, (WPARAM)gdi_.fonts[FT_LOG], TRUE);
        SendMessageW(hEdit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELONG(S(8), S(8)));
        ShowWindow(hEdit_, SW_SHOW);
    }
    SetTimer(hwnd_, 1, 1000, nullptr);
    return true;
}

void LogWindow::OnFinalDestroy()
{
    if (hwnd_) KillTimer(hwnd_, 1);
    hwnd_ = nullptr;
    hEdit_ = nullptr;
    gdi_.Destroy();
}

LRESULT CALLBACK LogWindow::WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    LogWindow* self = (LogWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        self = (LogWindow*)cs->lpCreateParams;
        if (self) SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
    }
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    LRESULT r = self->OnMessage(hwnd, msg, wp, lp);
    if (msg == WM_NCDESTROY) {
        self->OnFinalDestroy();
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    }
    return r;
}

LRESULT LogWindow::OnMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        return OnCreate(hwnd) ? 0 : -1;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        Paint();
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        cw_ = LOWORD(lp);
        ch_ = HIWORD(lp);
        LayoutChildren();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mmi = (MINMAXINFO*)lp;
        RECT r = {0, 0, S(720), S(420)};
        AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
        mmi->ptMinTrackSize.x = r.right - r.left;
        mmi->ptMinTrackSize.y = r.bottom - r.top;
        return 0;
    }
    case WM_DPICHANGED:
        ApplyDpi(HIWORD(wp), (const RECT*)lp);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            int hit = HitTest(pt);
            SetCursor(LoadCursorW(nullptr, hit != ID_NONE ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE: {
        POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
        if (!tracing_) {
            TRACKMOUSEEVENT tme;
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd_;
            tme.dwHoverTime = 0;
            TrackMouseEvent(&tme);
            tracing_ = true;
        }
        int hit = HitTest(pt);
        if (hit != hoverId_) {
            hoverId_ = hit;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        tracing_ = false;
        if (hoverId_ != ID_NONE) {
            hoverId_ = ID_NONE;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
        SetFocus(hwnd);
        int hit = HitTest(pt);
        if (hit != ID_NONE) {
            pressedId_ = hit;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
        if (pressedId_ != ID_NONE) {
            int pid = pressedId_;
            pressedId_ = ID_NONE;
            if (GetCapture() == hwnd) ReleaseCapture();
            InvalidateRect(hwnd, nullptr, FALSE);
            if (HitTest(pt) == pid) Activate(pid);
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (pressedId_ != ID_NONE) {
            pressedId_ = ID_NONE;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_TIMER:
        if (wp == 1 && IsWindowVisible(hwnd) && !IsIconic(hwnd)) SyncLog();
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        if ((HWND)lp == hEdit_) {
            HDC dc = (HDC)wp;
            SetTextColor(dc, kTextMain);
            SetBkColor(dc, kLogBg);
            return (LRESULT)gdi_.Brush(kLogBg);
        }
        break;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void LogWindow::ApplyDpi(UINT newDpi, const RECT* suggested)
{
    if (newDpi > 0 && (int)newDpi != g_dpi) {
        g_dpi = (int)newDpi;
        gdi_.RecreateFonts();
        if (hEdit_) {
            SendMessageW(hEdit_, WM_SETFONT, (WPARAM)gdi_.fonts[FT_LOG], TRUE);
            SendMessageW(hEdit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELONG(S(8), S(8)));
        }
    }
    if (suggested) {
        SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                     suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    LayoutChildren();
    InvalidateRect(hwnd_, nullptr, TRUE);
}

RECT LogWindow::LogBox() const
{
    RECT b;
    b.left = S(32);
    b.top = S(180);
    b.right = cw_ - S(32);
    b.bottom = ch_ - S(24);
    if (b.right < b.left + S(120)) b.right = b.left + S(120);
    if (b.bottom < b.top + S(60)) b.bottom = b.top + S(60);
    return b;
}

void LogWindow::LayoutChildren()
{
    if (!hwnd_ || !hEdit_) return;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    cw_ = rc.right;
    ch_ = rc.bottom;
    RECT b = LogBox();
    MoveWindow(hEdit_, b.left + S(1), b.top + S(1), (b.right - b.left) - S(2), (b.bottom - b.top) - S(2), TRUE);
}

void LogWindow::Paint()
{
    if (!hwnd_ || cw_ <= 0 || ch_ <= 0) return;
    HDC hdc = GetDC(hwnd_);
    HDC dc = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, cw_, ch_);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    RECT rc = {0, 0, cw_, ch_};
    FillRectC(dc, rc, kContentBack, gdi_);

    const int logicalW = MulDiv(cw_, 96, g_dpi > 0 ? g_dpi : 96);

    /* BETA 2.0 运行日志页样式：标题 + 说明 + 一排小按钮 + 自动滚动 + 日志框 */
    DrawTextC(dc, L"运行日志", MkRect(32, 20, 300, 36), kTextMain, gdi_.fonts[FT_TITLE],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    std::wstring sub = L"实时显示程序日志（每 1 秒刷新，最多显示最近 800 行；日志文件位于 " + Logger::Path() + L"）。";
    DrawTextC(dc, sub, MkRect(32, 60, std::max(100, logicalW - 64), 20), kTextSub, gdi_.fonts[FT_USUB],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    /* 级别 [下拉] 立即刷新 打开日志文件 打开日志目录 清空日志 */
    DrawTextC(dc, L"级别", MkRect(32, 101, 42, 28), kTextMain, gdi_.fonts[FT_BODY],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT cr = MkRect(76, 102, 150, 26);
    bool chover = (hoverId_ == ID_COMBO_LOGFILTER || pressedId_ == ID_COMBO_LOGFILTER);
    FillRoundBorderC(dc, cr, S(5), kWhite, chover ? kSelectedFore : kBorder, 1, gdi_);
    RECT ctr = cr;
    ctr.left += S(8);
    ctr.right -= S(22);
    DrawTextC(dc, kLogFilterItems[filter_ >= 0 && filter_ < 3 ? filter_ : 0], ctr, kTextMain, gdi_.fonts[FT_BODY],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    RECT car = cr;
    car.left = car.right - S(20);
    DrawTextC(dc, L"▾", car, kTextSub, gdi_.fonts[FT_BODY], DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    auto smallBtn = [&](const RECT& r, const wchar_t* label, int id) {
        DrawSmallBtnLocal(dc, r, label, hoverId_ == id, pressedId_ == id, gdi_);
    };
    smallBtn(MkRect(242, 100, 92, 30), L"立即刷新", ID_BTN_LOG_REFRESH);
    smallBtn(MkRect(342, 100, 112, 30), L"打开日志文件", ID_BTN_ABOUT_LOG);
    smallBtn(MkRect(462, 100, 112, 30), L"打开日志目录", ID_BTN_ABOUT_LOGDIR);
    smallBtn(MkRect(582, 100, 92, 30), L"清空日志", ID_BTN_LOG_CLEAR);

    DrawCheckLocal(dc, 32, 142, kTextAutoScroll, autoScroll_, hoverId_ == ID_CHK_LOG_AUTOSCROLL, gdi_.fonts[FT_BODY], gdi_);

    RECT box = LogBox();
    InflateRect(&box, S(1), S(1));
    FillRectC(dc, box, kCardBorder, gdi_);

    BitBlt(hdc, 0, 0, cw_, ch_, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(hwnd_, hdc);
}

int LogWindow::HitTest(POINT pt) const
{
    if (ContainsPt(MkRect(76, 102, 150, 26), pt)) return ID_COMBO_LOGFILTER;
    if (ContainsPt(MkRect(242, 100, 92, 30), pt)) return ID_BTN_LOG_REFRESH;
    if (ContainsPt(MkRect(342, 100, 112, 30), pt)) return ID_BTN_ABOUT_LOG;
    if (ContainsPt(MkRect(462, 100, 112, 30), pt)) return ID_BTN_ABOUT_LOGDIR;
    if (ContainsPt(MkRect(582, 100, 92, 30), pt)) return ID_BTN_LOG_CLEAR;
    if (ContainsPt(LocalCheckRect(32, 142, kTextAutoScroll, gdi_.fonts[FT_BODY]), pt)) return ID_CHK_LOG_AUTOSCROLL;
    return ID_NONE;
}

int LogWindow::ShowComboPopup(const RECT& rect, const std::vector<std::wstring>& items, int selected)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return -1;
    for (int i = 0; i < (int)items.size(); i++) {
        UINT flags = MF_STRING;
        if (i == selected) flags |= MF_CHECKED;
        AppendMenuW(menu, flags, (UINT_PTR)(i + 1), items[i].c_str());
    }
    POINT pt = {rect.left, rect.bottom};
    ClientToScreen(hwnd_, &pt);
    SetForegroundWindow(hwnd_);
    int cmd = (int)TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY, pt.x, pt.y, hwnd_, nullptr);
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (cmd <= 0) return -1;
    return cmd - 1;
}

void LogWindow::Activate(int id)
{
    switch (id) {
    case ID_COMBO_LOGFILTER: {
        std::vector<std::wstring> items;
        for (int i = 0; i < 3; i++) items.push_back(kLogFilterItems[i]);
        int idx = ShowComboPopup(MkRect(76, 102, 150, 26), items, filter_);
        if (idx >= 0) {
            filter_ = idx;
            SyncLog();
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        break;
    }
    case ID_BTN_LOG_REFRESH:
        SyncLog();
        break;
    case ID_BTN_LOG_CLEAR:
        if (owner_) owner_->ClearLogFile();
        break;
    case ID_BTN_ABOUT_LOG:
        if (owner_) owner_->OpenLogFile();
        break;
    case ID_BTN_ABOUT_LOGDIR:
        if (owner_) owner_->OpenLogDirectory();
        break;
    case ID_CHK_LOG_AUTOSCROLL:
        autoScroll_ = !autoScroll_;
        if (autoScroll_ && hEdit_) {
            int len = GetWindowTextLengthW(hEdit_);
            SendMessageW(hEdit_, EM_SETSEL, (WPARAM)len, (LPARAM)len);
            SendMessageW(hEdit_, EM_SCROLLCARET, 0, 0);
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
        break;
    default:
        break;
    }
}

void LogWindow::SyncLog()
{
    if (!hEdit_) return;
    std::vector<std::wstring> all = Logger::ReadTail(800);
    std::wstring text;
    for (const auto& line : all) {
        if (!PassLogFilter(line, filter_)) continue;
        if (!text.empty()) text += L"\r\n";
        text += line;
    }
    if (text.empty()) text = L"（暂无符合条件的日志）";
    if (lastValid_ && text == lastText_) return;
    lastValid_ = true;
    lastText_ = text;

    DWORD selStart = 0, selEnd = 0;
    SendMessageW(hEdit_, EM_GETSEL, (WPARAM)&selStart, (LPARAM)&selEnd);
    SetWindowTextW(hEdit_, text.c_str());
    if (autoScroll_) {
        int len = GetWindowTextLengthW(hEdit_);
        SendMessageW(hEdit_, EM_SETSEL, (WPARAM)len, (LPARAM)len);
        SendMessageW(hEdit_, EM_SCROLLCARET, 0, 0);
    } else {
        int len = GetWindowTextLengthW(hEdit_);
        if ((int)selStart > len) selStart = len;
        if ((int)selEnd > len) selEnd = len;
        SendMessageW(hEdit_, EM_SETSEL, (WPARAM)selStart, (LPARAM)selEnd);
    }
}

void LogWindow::ShowAndActivate()
{
    EnsureCreated();
    if (!hwnd_) return;
    if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    SyncLog();
}

void LogWindow::DestroyNow()
{
    if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
}

}  // namespace

/* ================================================================== */
/* MainWindow                                                          */
/* ================================================================== */

class MainWindow {
public:
    MainWindow(TrayApp* owner, AutoPickupController* ctrl, HINSTANCE hInst);
    ~MainWindow();

    HWND Hwnd() const { return hwnd_; }
    std::wstring Title() const;
    void SyncConfig(const Config& cfg);
    void SyncSettings(const Config& cfg, bool startupEnabled);
    void SyncState(AutoPickupController::RunState state, int rounds, const std::wstring& reason, double elapsed);
    void SyncHotkey(const std::string& effective, const std::string& configured);
    void SyncLog();
    void RefreshMonitor();
    void ShowPage(Page page);
    void ShowLogPage();
    void OpenLogWindow();
    void ShowAndActivate();
    void DestroyForExit();

private:
    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK NumericSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK KeywordSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    LRESULT OnMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    bool OnCreate(HWND hwnd);
    void OnDestroy();
    void Paint();
    void DrawSidebar(HDC dc);
    void DrawPickupPage(HDC dc);
    void DrawSettingsPage(HDC dc);
    void DrawAboutPage(HDC dc);

    void UpdateChildVisibility();
    void LayoutChildren();
    void UpdateChildEdits();
    void RefreshMonitorValues();

    int HitTest(POINT pt) const;
    void Activate(int id);
    void OnMouseMove(POINT pt);
    void OnLButtonDown(POINT pt);
    void OnLButtonUp(POINT pt);
    void UpdateVolumeFromPoint(POINT pt);
    int ShowComboPopup(const RECT& rect, const std::vector<std::wstring>& items, int selected, const std::vector<bool>& disabled = {});
    void ToggleGroup();

    /* 自动拾取物品配置 / 综合探索 布局与滚动 */
    struct PickupGeom {
        int itemCardTop = 506;
        int kwY = 616;
        int summaryY = 646;
        int groupsTop = 668;
        int groupHdrY[5] = {0};
        int groupBodyY[5] = {0};
        int groupBodyH[5] = {0};
        int groupCount[5] = {0};
        int groupsEnd = 0;
        int itemCardBottom = 0;
        int exploreY = 0;
        int exploreH = 52;
        int exploreActY = 0;
        int hintY = 0;
        int hintH = 206;
        int contentH = 0;
    };
    PickupGeom ComputePickupGeom() const;
    int PickupMaxScroll() const;
    void ClampPickupScroll();
    RECT PickupViewport() const;

    /* 侧栏子菜单（可滚动 + DPI 自适应） */
    struct NavItem {
        int id;
        int x;
        int y;
        int w;
        int h;
        std::wstring label;
        bool bold;
        bool selected;
        bool checkable = false;
        bool checked = false;
        bool sub = false;
    };
    std::vector<NavItem> BuildNavItems() const;
    int NavViewportTop() const { return 56; }
    int NavViewportHeight() const;
    int NavMaxScroll() const;
    void ClampNavScroll();
    RECT NavTrackRect() const;
    RECT NavThumbRect() const;
    bool ScrollNavTo(int logicalOffset);

    /* 复选框 / 按钮绘制与命中区域 */
    RECT CheckClickRect(int x, int y, const wchar_t* text, HFONT font) const;
    bool DrawCheckbox(HDC dc, int x, int y, const wchar_t* text, bool checked, int id, HFONT font);
    void DrawSmallButton(HDC dc, const RECT& r, const std::wstring& text, int id);
    void DrawPrimaryButton(HDC dc, const RECT& r, const std::wstring& text, bool danger, int id);
    void DrawCombo(HDC dc, const RECT& r, const std::wstring& text, int id);
    void DrawNumericBorder(HDC dc, const RECT& r, int id, int which);
    void DrawResIcon(HDC dc, int resId, int x, int y, int size);
    void DrawActionTile(HDC dc, const RECT& r, int iconRes, const std::wstring& label, bool checked, int id, bool bold = false);

    /* 数值输入 */
    enum NumField { NumHold = 0, NumInterval = 1, NumTrim = 2, NumMaxRounds = 3 };
    NumField FieldOfHwnd(HWND h) const;
    WNDPROC OrigProc(HWND h) const;
    void CommitNumeric(HWND h);
    void CommitKeywords();
    void NudgeByField(NumField field, int deltaSteps);
    void ApplyNumeric(NumField field, int value);

    TrayApp* owner_;
    AutoPickupController* ctrl_;
    HINSTANCE hInst_;
    HWND hwnd_ = nullptr;
    WNDPROC origHoldProc_ = nullptr;
    WNDPROC origIntervalProc_ = nullptr;
    WNDPROC origTrimProc_ = nullptr;
    WNDPROC origMaxProc_ = nullptr;
    WNDPROC origKeywordsProc_ = nullptr;
    HWND hEditHold_ = nullptr;
    HWND hEditInterval_ = nullptr;
    HWND hEditTrim_ = nullptr;
    HWND hEditMaxRounds_ = nullptr;
    HWND hEditKeywords_ = nullptr;
    HICON windowIcon_ = nullptr;
    LogWindow* logWin_ = nullptr;

    GdiCache gdi_;
    Page page_ = Page::Pickup;
    bool groupExpanded_ = true;
    int hoverId_ = ID_NONE;
    int pressedId_ = ID_NONE;
    bool mouseTracing_ = false;
    bool draggingVolume_ = false;
    int pendingVolume_ = 50;
    int versionClicks_ = 0;
    bool committing_ = false;
    bool allowClose_ = false;
    bool shuttingDown_ = false;

    Config cfg_;
    bool startupEnabled_ = false;
    std::string effectiveHotkey_;
    std::string configuredHotkey_;
    std::wstring hotkeyNote_;

    AutoPickupController::RunState curState_ = AutoPickupController::Stopped;
    int curRounds_ = 0;
    std::wstring curReason_;
    double curElapsed_ = 0.0;

    std::wstring monValues_[8];
    COLORREF monColors_[8] = {0};
    std::wstring monUpdated_;

    int pickupScroll_ = 0; /* 自动拾取页滚动偏移（96 DPI 逻辑像素） */
    bool itemGroupOpen_[5] = {true, false, false, false, true}; /* 物品配置 5 个分类展开状态 */
    bool exploreExpanded_ = false; /* 综合探索是否展开 */
    int navScroll_ = 0; /* 侧栏子菜单滚动偏移（96 DPI 逻辑像素） */
    bool navScrollDragging_ = false;
    int navScrollGrab_ = 0;
    int cw_ = 0;
    int ch_ = 0;
};

MainWindow::MainWindow(TrayApp* owner, AutoPickupController* ctrl, HINSTANCE hInst)
    : owner_(owner), ctrl_(ctrl), hInst_(hInst)
{
    UiInitDpi();
    cfg_ = ctrl_->CurrentConfig();
    pendingVolume_ = cfg_.soundVolume;
    ApplyUiTheme(cfg_.theme == "dark");
    ApplyUiLanguage(cfg_.language);

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProcStatic;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"AutoPickupBeta300Main";
    RegisterClassExW(&wc);
    wc.hInstance = hInst_;

    RECT wr = {0, 0, S(960), S(940)};
    DWORD style = WS_OVERLAPPEDWINDOW;
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    if (w > wa.right - wa.left) w = wa.right - wa.left;
    if (h > wa.bottom - wa.top) h = wa.bottom - wa.top;
    int x = wa.left + ((wa.right - wa.left) - w) / 2;
    int y = wa.top + ((wa.bottom - wa.top) - h) / 2;
    if (x < wa.left) x = wa.left;
    if (y < wa.top) y = wa.top;

    hwnd_ = CreateWindowExW(0, L"AutoPickupBeta300Main", L"终末地集成工业辅助系统 BETA 3.0.0", style, x, y, w, h, nullptr, nullptr,
                            hInst_, this);
    if (hwnd_) {
        ApplyWin11Chrome(hwnd_, g_darkMode);
        HICON ico = (HICON)LoadImageW(hInst_, MAKEINTRESOURCEW(1), IMAGE_ICON, S(48), S(48), LR_DEFAULTCOLOR);
        if (!ico) ico = CreateLetterIconGdiplus(kBlueBtn, L'E', 32, 16.0f);
        if (ico) {
            windowIcon_ = ico;
            SendMessageW(hwnd_, WM_SETICON, ICON_BIG, (LPARAM)ico);
            SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, (LPARAM)ico);
        }
    }
}

MainWindow::~MainWindow()
{
    if (hwnd_ && IsWindow(hwnd_)) {
        allowClose_ = true;
        DestroyWindow(hwnd_);
    }
    if (windowIcon_) {
        DestroyIcon(windowIcon_);
        windowIcon_ = nullptr;
    }
    delete logWin_;
    logWin_ = nullptr;
    gdi_.Destroy();
}

std::wstring MainWindow::Title() const
{
    if (!hwnd_) return std::wstring();
    wchar_t buf[256] = {0};
    GetWindowTextW(hwnd_, buf, 256);
    return std::wstring(buf);
}

bool MainWindow::OnCreate(HWND hwnd)
{
    hwnd_ = hwnd;
    gdi_.Init();

    auto makeEdit = [&](const wchar_t* text) -> HWND {
        HWND h = CreateWindowExW(0, L"EDIT", text, WS_CHILD | ES_NUMBER | ES_RIGHT | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd_,
                                 nullptr, hInst_, nullptr);
        if (h) SendMessageW(h, WM_SETFONT, (WPARAM)gdi_.fonts[FT_BODY], TRUE);
        return h;
    };
    hEditHold_ = makeEdit(L"1800");
    hEditInterval_ = makeEdit(L"250");
    hEditTrim_ = makeEdit(L"30");
    hEditMaxRounds_ = makeEdit(L"0");
    auto subclass = [&](HWND h, WNDPROC* origOut) {
        if (!h) return;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)this);
        *origOut = (WNDPROC)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)NumericSubclassProc);
        ShowWindow(h, SW_HIDE);
    };
    subclass(hEditHold_, &origHoldProc_);
    subclass(hEditInterval_, &origIntervalProc_);
    subclass(hEditTrim_, &origTrimProc_);
    subclass(hEditMaxRounds_, &origMaxProc_);

    hEditKeywords_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_LEFT | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd_,
                                     nullptr, hInst_, nullptr);
    if (hEditKeywords_) {
        SetWindowLongPtrW(hEditKeywords_, GWLP_USERDATA, (LONG_PTR)this);
        origKeywordsProc_ = (WNDPROC)SetWindowLongPtrW(hEditKeywords_, GWLP_WNDPROC, (LONG_PTR)KeywordSubclassProc);
        SendMessageW(hEditKeywords_, WM_SETFONT, (WPARAM)gdi_.fonts[FT_BODY], TRUE);
        SendMessageW(hEditKeywords_, EM_SETLIMITTEXT, 80, 0);
        ShowWindow(hEditKeywords_, SW_HIDE);
    }

    SetTimer(hwnd_, 1, 200, nullptr);  /* 状态同步 */
    SetTimer(hwnd_, 2, 1000, nullptr); /* 运行状态卡片刷新（设置页，低频只读窗口信息） */
    return true;
}

void MainWindow::OnDestroy()
{
    KillTimer(hwnd_, 1);
    KillTimer(hwnd_, 2);
    hEditHold_ = hEditInterval_ = hEditTrim_ = hEditMaxRounds_ = hEditKeywords_ = nullptr;
    origKeywordsProc_ = nullptr;
    if (logWin_) logWin_->DestroyNow();
}

LRESULT CALLBACK MainWindow::WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    MainWindow* self = (MainWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        self = (MainWindow*)cs->lpCreateParams;
        if (self) SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
    }
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    LRESULT r = self->OnMessage(hwnd, msg, wp, lp);
    if (msg == WM_NCDESTROY) {
        self->hwnd_ = nullptr;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    }
    return r;
}

LRESULT CALLBACK MainWindow::NumericSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    MainWindow* self = (MainWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    if (msg == WM_KEYDOWN) {
        if (wp == VK_RETURN) {
            self->CommitNumeric(hwnd);
            return 0;
        }
        if (wp == VK_UP) {
            NumField f = self->FieldOfHwnd(hwnd);
            self->NudgeByField(f, +1);
            return 0;
        }
        if (wp == VK_DOWN) {
            NumField f = self->FieldOfHwnd(hwnd);
            self->NudgeByField(f, -1);
            return 0;
        }
    } else if (msg == WM_CHAR) {
        if (wp == L'\r' || wp == L'\n') return 0;
    } else if (msg == WM_SETFOCUS) {
        if (self->hwnd_) InvalidateRect(self->hwnd_, nullptr, FALSE);
    } else if (msg == WM_KILLFOCUS) {
        self->CommitNumeric(hwnd);
        if (self->hwnd_) InvalidateRect(self->hwnd_, nullptr, FALSE);
    }
    WNDPROC orig = self->OrigProc(hwnd);
    if (orig) return CallWindowProcW(orig, hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainWindow::KeywordSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    MainWindow* self = (MainWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        self->CommitKeywords();
        return 0;
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == L'\n')) return 0;
    if (msg == WM_KILLFOCUS) {
        self->CommitKeywords();
        if (self->hwnd_) InvalidateRect(self->hwnd_, nullptr, FALSE);
    }
    if (self->origKeywordsProc_) return CallWindowProcW(self->origKeywordsProc_, hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT MainWindow::OnMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        return OnCreate(hwnd) ? 0 : -1;
    case WM_DESTROY:
        OnDestroy();
        PostQuitMessage(0);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        Paint();
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        cw_ = LOWORD(lp);
        ch_ = HIWORD(lp);
        ClampNavScroll();
        LayoutChildren();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mmi = (MINMAXINFO*)lp;
        RECT r = {0, 0, S(920), S(860)};
        AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
        mmi->ptMinTrackSize.x = r.right - r.left;
        mmi->ptMinTrackSize.y = r.bottom - r.top;
        return 0;
    }
    case WM_DPICHANGED: {
        UINT nd = HIWORD(wp);
        if (nd > 0 && (int)nd != g_dpi) {
            g_dpi = (int)nd;
            gdi_.RecreateFonts();
            auto refont = [&](HWND h) {
                if (h) SendMessageW(h, WM_SETFONT, (WPARAM)gdi_.fonts[FT_BODY], TRUE);
            };
            refont(hEditHold_);
            refont(hEditInterval_);
            refont(hEditTrim_);
            refont(hEditMaxRounds_);
            refont(hEditKeywords_);
        }
        const RECT* sr = (const RECT*)lp;
        if (sr) {
            SetWindowPos(hwnd, nullptr, sr->left, sr->top, sr->right - sr->left, sr->bottom - sr->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        ClampNavScroll();
        LayoutChildren();
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
        ScreenToClient(hwnd, &pt);
        if (pt.x < S(kSidebarW)) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            int steps = delta / WHEEL_DELTA;
            if (steps != 0) ScrollNavTo(navScroll_ - steps * 48);
            return 0;
        }
        if (page_ == Page::Pickup) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            int steps = delta / WHEEL_DELTA;
            if (steps != 0) {
                pickupScroll_ -= steps * 60;
                ClampPickupScroll();
                LayoutChildren();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }
        break;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            int hit = HitTest(pt);
            SetCursor(LoadCursorW(nullptr, hit != ID_NONE ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE:
        OnMouseMove({(short)LOWORD(lp), (short)HIWORD(lp)});
        return 0;
    case WM_MOUSELEAVE:
        mouseTracing_ = false;
        if (hoverId_ != ID_NONE) {
            hoverId_ = ID_NONE;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
        OnLButtonDown({(short)LOWORD(lp), (short)HIWORD(lp)});
        return 0;
    case WM_LBUTTONUP:
        OnLButtonUp({(short)LOWORD(lp), (short)HIWORD(lp)});
        return 0;
    case WM_CAPTURECHANGED:
        if (draggingVolume_) {
            draggingVolume_ = false;
            if (pendingVolume_ != cfg_.soundVolume && owner_) {
                int v = pendingVolume_;
                owner_->UpdateSettingsFromUi([v](Config& c) { c.soundVolume = v; });
            }
        }
        navScrollDragging_ = false;
        if (pressedId_ != ID_NONE) {
            pressedId_ = ID_NONE;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            pressedId_ = ID_NONE;
            draggingVolume_ = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_COMMAND:
        break;
    case WM_CTLCOLOREDIT:
        if ((HWND)lp == hEditHold_ || (HWND)lp == hEditInterval_ || (HWND)lp == hEditTrim_ || (HWND)lp == hEditMaxRounds_ || (HWND)lp == hEditKeywords_) {
            HDC dc = (HDC)wp;
            SetTextColor(dc, kTextMain);
            SetBkColor(dc, kWhite);
            return (LRESULT)gdi_.Brush(kWhite);
        }
        break;
    case WM_TIMER:
        if (wp == 1) {
            if (owner_) owner_->OnStateTick();
        } else if (wp == 2) {
            if (page_ == Page::Settings && IsWindowVisible(hwnd) && !IsIconic(hwnd)) RefreshMonitor();
        }
        return 0;
    case WM_HOTKEY:
        if (owner_) owner_->OnHotkeyPressed();
        return 0;
    case WM_APP + 1: /* 托盘图标回调 */
        if (owner_) owner_->OnTrayMessage((LPARAM)lp);
        return 0;
    case WM_APP + 3: /* 第二次启动转发过来的显示信号 */
        if (owner_) owner_->OnSecondInstanceLaunch();
        return 0;
    case WM_QUERYENDSESSION:
        shuttingDown_ = true;
        return TRUE;
    case WM_ENDSESSION:
        if (wp) {
            shuttingDown_ = true;
            allowClose_ = true;
        }
        return 0;
    case WM_CLOSE:
        if (allowClose_ || shuttingDown_) {
            allowClose_ = true;
            DestroyWindow(hwnd);
        } else if (cfg_.exitOnClose) {
            Logger::Info(L"关闭请求：按设置直接退出软件");
            if (owner_) owner_->ExitApp();
        } else {
            Logger::Info(L"关闭请求：窗口最小化到托盘");
            ShowWindow(hwnd, SW_HIDE);
            if (owner_) owner_->NotifyMinimizedToTray();
        }
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ------------------------------------------------------------------ */
/* 状态 / 配置同步                                                      */
/* ------------------------------------------------------------------ */

void MainWindow::SyncConfig(const Config& cfg)
{
    cfg_ = cfg;
    startupEnabled_ = Startup::IsEnabled();
    if (!draggingVolume_) pendingVolume_ = cfg_.soundVolume;
    if (!cfg_.loadedFrom.empty()) cfg_.loadedFrom = cfg.loadedFrom;
    ApplyUiTheme(cfg_.theme == "dark");
    ApplyUiLanguage(cfg_.language);
    ApplyWin11Chrome(hwnd_, g_darkMode);
    if (logWin_ && logWin_->Hwnd()) {
        ApplyWin11Chrome(logWin_->Hwnd(), g_darkMode);
        InvalidateRect(logWin_->Hwnd(), nullptr, TRUE);
    }
    UpdateChildEdits();
    UpdateChildVisibility();
    LayoutChildren();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

static bool ConfigUiEqual(const Config& a, const Config& b)
{
    return a.holdMs == b.holdMs && a.intervalMs == b.intervalMs && a.pickupKey == b.pickupKey && a.hotkey == b.hotkey &&
           a.autoStart == b.autoStart && a.escBeforeStart == b.escBeforeStart && a.sound == b.sound &&
           a.soundVolume == b.soundVolume && a.hotkeyGameOnly == b.hotkeyGameOnly && a.startMinimized == b.startMinimized &&
           a.notify == b.notify && a.memoryTrim == b.memoryTrim && a.trimIntervalSec == b.trimIntervalSec &&
           a.exitOnClose == b.exitOnClose && a.maxRounds == b.maxRounds && a.preventSleep == b.preventSleep &&
           a.autoPickup == b.autoPickup && a.autoCollect == b.autoCollect && a.autoChest == b.autoChest &&
           a.autoSkipStory == b.autoSkipStory && a.ocrKeywords == b.ocrKeywords && a.itemMask == b.itemMask &&
           a.exploreGather == b.exploreGather && a.exploreOpen == b.exploreOpen && a.exploreTouch == b.exploreTouch &&
           a.exploreView == b.exploreView && a.exploreCollect == b.exploreCollect &&
           a.pressCount == b.pressCount && a.devMode == b.devMode && a.dryRun == b.dryRun &&
           a.theme == b.theme && a.language == b.language;
}

void MainWindow::SyncSettings(const Config& cfg, bool startupEnabled)
{
    if (ConfigUiEqual(cfg_, cfg) && startupEnabled_ == startupEnabled) return;
    cfg_ = cfg;
    startupEnabled_ = startupEnabled;
    if (!draggingVolume_) pendingVolume_ = cfg_.soundVolume;
    ApplyUiTheme(cfg_.theme == "dark");
    ApplyUiLanguage(cfg_.language);
    ApplyWin11Chrome(hwnd_, g_darkMode);
    if (logWin_ && logWin_->Hwnd()) {
        ApplyWin11Chrome(logWin_->Hwnd(), g_darkMode);
        RedrawWindow(logWin_->Hwnd(), nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE | RDW_FRAME);
    }
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE | RDW_FRAME);
    UpdateChildEdits();
    UpdateChildVisibility();
    LayoutChildren();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::SyncState(AutoPickupController::RunState state, int rounds, const std::wstring& reason, double elapsed)
{
    if (curState_ == state && curRounds_ == rounds && curReason_ == reason && (int)curElapsed_ == (int)elapsed) return;
    curState_ = state;
    curRounds_ = rounds;
    curReason_ = reason;
    curElapsed_ = elapsed;
    if (page_ == Page::Pickup || page_ == Page::Settings) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::SyncHotkey(const std::string& effective, const std::string& configured)
{
    effectiveHotkey_ = effective;
    configuredHotkey_ = Hotkeys::UpperAsciiStr(configured);
    if (configuredHotkey_.empty()) configuredHotkey_ = "F9";
    std::wstring eff = Utf8ToWide(effective);
    std::wstring target = Utf8ToWide(configuredHotkey_);
    if (eff.empty()) {
        if (configuredHotkey_ == "NONE") hotkeyNote_ = L"当前生效：未注册快捷键（请用按钮或托盘菜单开关）";
        else hotkeyNote_ = L"当前生效：未注册（快捷键被占用或注册失败，请用按钮或托盘菜单开关）";
    } else if (configuredHotkey_ != "NONE" && !LowerAscii(eff).empty() && LowerAscii(eff) != LowerAscii(target)) {
        hotkeyNote_ = L"当前生效：" + eff + L"（" + target + L" 被占用，已自动回退）";
    } else {
        hotkeyNote_ = L"当前生效：" + eff;
    }
    if (page_ == Page::Pickup || page_ == Page::Settings) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::UpdateChildEdits()
{
    auto setEdit = [](HWND h, const std::wstring& text) {
        if (!h) return;
        if (GetFocus() == h) return; /* 正在输入时不覆盖 */
        wchar_t cur[64] = {0};
        GetWindowTextW(h, cur, 64);
        if (text != cur) SetWindowTextW(h, text.c_str());
    };
    setEdit(hEditHold_, std::to_wstring(cfg_.holdMs));
    setEdit(hEditInterval_, std::to_wstring(cfg_.intervalMs));
    setEdit(hEditTrim_, std::to_wstring(cfg_.trimIntervalSec));
    setEdit(hEditMaxRounds_, std::to_wstring(cfg_.maxRounds));
    if (hEditKeywords_ && GetFocus() != hEditKeywords_) {
        std::wstring want = Utf8ToWide(cfg_.ocrKeywords);
        wchar_t cur[256] = {0};
        GetWindowTextW(hEditKeywords_, cur, 256);
        if (want != cur) SetWindowTextW(hEditKeywords_, want.c_str());
    }
}

void MainWindow::UpdateChildVisibility()
{
    if (hEditHold_) ShowWindow(hEditHold_, page_ == Page::Pickup ? SW_SHOW : SW_HIDE);
    if (hEditInterval_) ShowWindow(hEditInterval_, page_ == Page::Pickup ? SW_SHOW : SW_HIDE);
    if (hEditMaxRounds_) ShowWindow(hEditMaxRounds_, page_ == Page::Pickup ? SW_SHOW : SW_HIDE);
    if (hEditKeywords_) ShowWindow(hEditKeywords_, page_ == Page::Pickup ? SW_SHOW : SW_HIDE);
    bool trimVisible = (page_ == Page::Settings);
    if (hEditTrim_) ShowWindow(hEditTrim_, trimVisible ? SW_SHOW : SW_HIDE);
}

void MainWindow::LayoutChildren()
{
    if (!hwnd_) return;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    cw_ = rc.right;
    ch_ = rc.bottom;

    auto moveIfChanged = [&](HWND h, int x, int y, int w, int hgt) {
        if (!h) return;
        RECT cur;
        if (!GetWindowRect(h, &cur)) return;
        MapWindowPoints(nullptr, hwnd_, (POINT*)&cur, 2);
        if (cur.left == x && cur.top == y && cur.right - cur.left == w && cur.bottom - cur.top == hgt) return;
        MoveWindow(h, x, y, w, hgt, TRUE);
    };
    auto placeNumeric = [&](HWND h, const RECT& box) {
        if (!h) return;
        moveIfChanged(h, box.left + S(4), box.top + S(3), (box.right - box.left) - S(8) - S(18), (box.bottom - box.top) - S(6));
    };
    PickupGeom geo = ComputePickupGeom();
    int dy = S(pickupScroll_);
    auto shiftY = [&](RECT b) { OffsetRect(&b, 0, -dy); return b; };
    RECT bHold = shiftY(ContentRect(168, 352, 96, 30));
    RECT bInterval = shiftY(ContentRect(416, 352, 96, 30));
    RECT bMax = shiftY(ContentRect(168, 392, 96, 30));
    placeNumeric(hEditHold_, bHold);
    placeNumeric(hEditInterval_, bInterval);
    placeNumeric(hEditMaxRounds_, bMax);
    placeNumeric(hEditTrim_, ContentRect(522, 788, 64, 30));
    RECT bKw = shiftY(ContentRect(160, geo.kwY, 280, 30));
    if (hEditKeywords_) {
        moveIfChanged(hEditKeywords_, bKw.left + S(6), bKw.top + S(4), (bKw.right - bKw.left) - S(12), (bKw.bottom - bKw.top) - S(8));
    }
    if (page_ == Page::Pickup) {
        auto inView = [&](const RECT& b) { return b.bottom > 0 && b.top < ch_ && b.right > S(kContentX); };
        if (hEditHold_) ShowWindow(hEditHold_, inView(bHold) ? SW_SHOW : SW_HIDE);
        if (hEditInterval_) ShowWindow(hEditInterval_, inView(bInterval) ? SW_SHOW : SW_HIDE);
        if (hEditMaxRounds_) ShowWindow(hEditMaxRounds_, inView(bMax) ? SW_SHOW : SW_HIDE);
        if (hEditKeywords_) ShowWindow(hEditKeywords_, inView(bKw) ? SW_SHOW : SW_HIDE);
    }
}

void MainWindow::ShowPage(Page page)
{
    page_ = page;
    if (page_ == Page::Pickup) ClampPickupScroll();
    UpdateChildVisibility();
    LayoutChildren();
    if (page == Page::Settings) RefreshMonitor();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

/* 打开独立的运行日志窗口（不切换主窗口页面，也不要求主窗口可见） */
void MainWindow::ShowLogPage()
{
    OpenLogWindow();
}

void MainWindow::OpenLogWindow()
{
    if (!logWin_) logWin_ = new LogWindow(owner_, hInst_, hwnd_);
    logWin_->ShowAndActivate();
}

void MainWindow::ShowAndActivate()
{
    if (!hwnd_) return;
    if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    if (page_ == Page::Settings) RefreshMonitor();
}

void MainWindow::DestroyForExit()
{
    allowClose_ = true;
    if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
}

/* ------------------------------------------------------------------ */
/* 绘制                                                                */
/* ------------------------------------------------------------------ */

void MainWindow::Paint()
{
    if (!hwnd_) return;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    cw_ = rc.right;
    ch_ = rc.bottom;
    if (cw_ <= 0 || ch_ <= 0) return;

    HDC hdc = GetDC(hwnd_);
    HDC dc = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, cw_, ch_);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);

    FillRectC(dc, rc, kContentBack, gdi_);
    DrawSidebar(dc);
    RECT divider = {S(kSidebarW), 0, S(kSidebarW) + 1, ch_};
    FillRectC(dc, divider, kCardBorder, gdi_);
    switch (page_) {
    case Page::Pickup: {
        int saved = SaveDC(dc);
        RECT vp = {S(kContentX), 0, cw_, ch_};
        IntersectClipRect(dc, vp.left, vp.top, vp.right, vp.bottom);
        DrawPickupPage(dc);
        RestoreDC(dc, saved);
        break;
    }
    case Page::Settings: DrawSettingsPage(dc); break;
    case Page::About: DrawAboutPage(dc); break;
    }

    BitBlt(hdc, 0, 0, cw_, ch_, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(hwnd_, hdc);
}

/* ------------------------------------------------------------------ */
/* 侧栏导航：可滚动列表（滚轮 / 滚动条）+ 随 DPI 缩放                    */
/* ------------------------------------------------------------------ */

static int NavCheckId(int navId)
{
    switch (navId) {
    case ID_NAV_PICKUP: return ID_CHK_NAV_PICKUP;
    case ID_NAV_COLLECT: return ID_CHK_NAV_COLLECT;
    case ID_NAV_CHEST: return ID_CHK_NAV_CHEST;
    case ID_NAV_SKIP: return ID_CHK_NAV_SKIP;
    default: return 0;
    }
}

std::vector<MainWindow::NavItem> MainWindow::BuildNavItems() const
{
    std::vector<NavItem> items;
    items.push_back({ID_NAV_GROUP, 8, 8, 244, 34, groupExpanded_ ? L"▾  功能" : L"▸  功能", true, false});
    int y = 8 + 34;
    if (groupExpanded_) {
        items.push_back({ID_NAV_PICKUP, 20, y, 232, 34, L"自动拾取", false, page_ == Page::Pickup});
        y += 34 + 18;
    }
    items.push_back({ID_NAV_SETTINGS, 8, y, 244, 34, L"设置", false, page_ == Page::Settings});
    y += 34 + 2;
    items.push_back({ID_NAV_ABOUT, 8, y, 244, 34, L"关于", false, page_ == Page::About});
    return items;
}

int MainWindow::NavViewportHeight() const
{
    int chL = (g_dpi > 0) ? MulDiv(ch_, 96, g_dpi) : ch_;
    int vh = chL - NavViewportTop() - 44;
    return (std::max)(40, vh);
}

int MainWindow::NavMaxScroll() const
{
    std::vector<NavItem> items = BuildNavItems();
    int contentH = 8;
    for (const auto& it : items) contentH = (std::max)(contentH, it.y + it.h);
    contentH += 8;
    return (std::max)(0, contentH - NavViewportHeight());
}

void MainWindow::ClampNavScroll()
{
    int mx = NavMaxScroll();
    if (navScroll_ < 0) navScroll_ = 0;
    if (navScroll_ > mx) navScroll_ = mx;
}

RECT MainWindow::NavTrackRect() const
{
    int vpTop = NavViewportTop();
    int vpH = NavViewportHeight();
    RECT r;
    r.left = S(kSidebarW - 10);
    r.right = S(kSidebarW - 4);
    r.top = S(vpTop) + S(4);
    r.bottom = S(vpTop + vpH) - S(4);
    return r;
}

RECT MainWindow::NavThumbRect() const
{
    RECT zero = {0, 0, 0, 0};
    int mx = NavMaxScroll();
    if (mx <= 0) return zero;
    RECT tr = NavTrackRect();
    int trackH = tr.bottom - tr.top;
    if (trackH <= 0) return zero;
    int vpH = NavViewportHeight();
    int contentH = vpH + mx;
    int thumbH = (std::max)(S(30), MulDiv(trackH, vpH, contentH));
    if (thumbH > trackH) thumbH = trackH;
    int y = tr.top + (trackH > thumbH ? MulDiv(trackH - thumbH, navScroll_, mx) : 0);
    RECT r = {tr.left, y, tr.right, y + thumbH};
    return r;
}

bool MainWindow::ScrollNavTo(int logicalOffset)
{
    int before = navScroll_;
    navScroll_ = logicalOffset;
    ClampNavScroll();
    if (navScroll_ == before) return false;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void MainWindow::DrawSidebar(HDC dc)
{
    RECT sb = {0, 0, S(kSidebarW), ch_};
    FillRectC(dc, sb, kSidebarBack, gdi_);

    HICON brand = (HICON)LoadImageW(hInst_, MAKEINTRESOURCEW(1), IMAGE_ICON, S(36), S(36), LR_DEFAULTCOLOR);
    if (brand) {
        DrawIconEx(dc, S(16), S(11), brand, S(36), S(36), 0, nullptr, DI_NORMAL);
        DestroyIcon(brand);
    }
    DrawTextC(dc, L"终末地集成工业辅助系统", MkRect(58, 9, 196, 23), kTextMain, gdi_.fonts[FT_BRAND],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    DrawTextC(dc, std::wstring(L"ELACS · ") + Program::Version, MkRect(58, 31, 196, 18), kSelectedFore, gdi_.fonts[FT_BADGE],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    const int vpTop = NavViewportTop();
    const int vpH = NavViewportHeight();
    ClampNavScroll();
    const int mx = NavMaxScroll();
    const bool showBar = (mx > 0);
    const int clipRight = S(kSidebarW) - (showBar ? S(12) : 0);

    std::vector<NavItem> items = BuildNavItems();
    int saved = SaveDC(dc);
    IntersectClipRect(dc, 0, S(vpTop), clipRight, S(vpTop + vpH));
    for (const auto& it : items) {
        RECT r = MkRect(it.x, vpTop + it.y - navScroll_, it.w, it.h);
        if (r.bottom <= S(vpTop) || r.top >= S(vpTop + vpH)) continue;
        bool hot = (hoverId_ == it.id);
        bool press = (pressedId_ == it.id);
        if (it.selected) {
            FillRoundBorderC(dc, r, S(5), kWhite, kCardBorder, 1, gdi_);
            RECT bar = {r.left + S(7), (r.top + r.bottom) / 2 - S(8), r.left + S(10), (r.top + r.bottom) / 2 + S(8)};
            FillRoundC(dc, bar, S(1), kSelectedFore, gdi_);
        } else if (press) {
            FillRoundC(dc, r, S(5), kPressBack, gdi_);
        } else if (hot) {
            FillRoundC(dc, r, S(5), kHoverBack, gdi_);
        }
        RECT tr = r;
        tr.left += S(it.selected ? 18 : 14);
        if (it.sub) tr.left += S(20);
        if (it.checkable) tr.right = r.right - S(34);
        COLORREF tc = it.selected ? kSelectedFore : (it.bold ? kTextSub : kTextMain);
        if (it.checkable) {
            RECT box = MkRect(it.x + it.w - 30, vpTop + it.y - navScroll_ + 8, 18, 18);
            int chkId = NavCheckId(it.id);
            bool chkHot = (hoverId_ == chkId || hoverId_ == it.id);
            FillRoundBorderC(dc, box, S(3), it.checked ? kBlueBtn : kWhite,
                             it.checked ? kBlueBtn : (chkHot ? kSelectedFore : Mix(RGB(148, 163, 184), RGB(124, 134, 148))), 1, gdi_);
            if (it.checked) {
                HPEN pen = CreatePen(PS_SOLID, (std::max)(1, S(2)), kWhite);
                HGDIOBJ oldP = SelectObject(dc, pen);
                POINT pts[3];
                pts[0].x = box.left + S(4); pts[0].y = box.top + S(8);
                pts[1].x = box.left + S(7); pts[1].y = box.top + S(11);
                pts[2].x = box.left + S(12); pts[2].y = box.top + S(5);
                Polyline(dc, pts, 3);
                SelectObject(dc, oldP);
                DeleteObject(pen);
            }
        }
        DrawTextC(dc, it.label, tr, tc,
                  (it.selected || it.bold) ? gdi_.fonts[FT_NAVB] : gdi_.fonts[FT_NAV],
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    RestoreDC(dc, saved);

    if (showBar) {
        RECT trc = NavTrackRect();
        FillRoundC(dc, trc, S(3), Mix(RGB(232, 232, 232), RGB(58, 58, 58)), gdi_);
        RECT th = NavThumbRect();
        bool hot = (hoverId_ == ID_NAV_SCROLLBAR || navScrollDragging_);
        FillRoundC(dc, th, S(3), hot ? Mix(RGB(150, 150, 150), RGB(120, 120, 120)) : Mix(RGB(190, 190, 190), RGB(90, 90, 90)), gdi_);
    }

    RECT footerRect = {S(18), ch_ - S(34), S(kSidebarW) - S(10), ch_ - S(12)};
    DrawTextC(dc, std::wstring(L"ELACS · ") + Program::Version, footerRect, kTextSub, gdi_.fonts[FT_USUB],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

RECT MainWindow::CheckClickRect(int x, int y, const wchar_t* text, HFONT font) const
{
    SIZE sz = MeasureTextC(font, text);
    RECT box = MkRect(x, y + 3, 16, 16);
    RECT tr = MkRect(x + 22, y, 10, 24);
    tr.right = tr.left + sz.cx + S(4);
    RECT r = {box.left, (std::min)(box.top, tr.top), (std::max)(box.right, tr.right), (std::max)(box.bottom, tr.bottom)};
    return r;
}

bool MainWindow::DrawCheckbox(HDC dc, int x, int y, const wchar_t* text, bool checked, int id, HFONT font)
{
    RECT box = ContentRect(x, y + 3, 16, 16);
    bool hover = (hoverId_ == id);
    COLORREF fill = checked ? kBlueBtn : kWhite;
    COLORREF border = checked ? kBlueBtn : (hover ? kSelectedFore : Mix(RGB(148, 163, 184), RGB(124, 134, 148)));
    FillRoundBorderC(dc, box, S(3), fill, border, 1, gdi_);
    if (checked) {
        HPEN pen = CreatePen(PS_SOLID, (std::max)(1, S(2)), kWhite);
        HGDIOBJ oldP = SelectObject(dc, pen);
        POINT pts[3];
        pts[0].x = box.left + S(4);
        pts[0].y = box.top + S(8);
        pts[1].x = box.left + S(7);
        pts[1].y = box.top + S(11);
        pts[2].x = box.left + S(12);
        pts[2].y = box.top + S(5);
        Polyline(dc, pts, 3);
        SelectObject(dc, oldP);
        DeleteObject(pen);
    }
    RECT tr = ContentRect(x + 22, y, 700, 24);
    DrawTextC(dc, text, tr, kTextMain, font, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    return checked;
}

void MainWindow::DrawSmallButton(HDC dc, const RECT& r, const std::wstring& text, int id)
{
    COLORREF bg = Mix(RGB(253, 253, 253), RGB(43, 43, 43));
    if (pressedId_ == id) bg = Mix(RGB(234, 234, 234), RGB(54, 54, 54));
    else if (hoverId_ == id) bg = Mix(RGB(246, 246, 246), RGB(52, 52, 52));
    FillRoundBorderC(dc, r, S(5), bg, Mix(RGB(214, 214, 214), RGB(74, 74, 74)), 1, gdi_);
    DrawTextC(dc, text, r, kTextMain, gdi_.fonts[FT_BTN], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void MainWindow::DrawPrimaryButton(HDC dc, const RECT& r, const std::wstring& text, bool danger, int id)
{
    COLORREF bg = danger ? kRedBack : kGreenBack;
    COLORREF hover = danger ? kRedHover : kGreenHover;
    COLORREF press = danger ? RGB(145, 30, 20) : kAccentPress;
    COLORREF cur = (pressedId_ == id) ? press : ((hoverId_ == id) ? hover : bg);
    FillRoundC(dc, r, S(5), cur, gdi_);
    DrawTextC(dc, text, r, kWhite, gdi_.fonts[FT_BTNB], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void MainWindow::DrawCombo(HDC dc, const RECT& r, const std::wstring& text, int id)
{
    COLORREF bg = (hoverId_ == id || pressedId_ == id) ? Mix(RGB(240, 240, 240), RGB(62, 62, 62)) : kWhite;
    COLORREF border = (hoverId_ == id || pressedId_ == id) ? Mix(RGB(190, 190, 190), RGB(90, 90, 90)) : Mix(RGB(214, 214, 214), RGB(74, 74, 74));
    FillRoundBorderC(dc, r, S(5), bg, border, 1, gdi_);
    RECT tr = r;
    tr.left += S(9);
    tr.right -= S(22);
    DrawTextC(dc, text, tr, kTextMain, gdi_.fonts[FT_BODY], DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    RECT ar = r;
    ar.right -= S(8);
    ar.left = ar.right - S(10);
    DrawTextC(dc, L"▾", ar, kTextSub, gdi_.fonts[FT_SUB85], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void MainWindow::DrawNumericBorder(HDC dc, const RECT& r, int id, int which)
{
    (void)id;
    bool focused = false;
    HWND h = which == 0 ? hEditHold_ : (which == 1 ? hEditInterval_ : (which == 2 ? hEditTrim_ : hEditMaxRounds_));
    if (h && GetFocus() == h) focused = true;
    FillRoundBorderC(dc, r, S(5), kWhite, focused ? kSelectedFore : Mix(RGB(214, 214, 214), RGB(74, 74, 74)), 1, gdi_);
    int spinW = S(18);
    int divX = r.right - spinW;
    HPEN pen = CreatePen(PS_SOLID, 1, kDivider);
    HGDIOBJ oldP = SelectObject(dc, pen);
    MoveToEx(dc, divX, r.top + S(2), nullptr);
    LineTo(dc, divX, r.bottom - S(2));
    SelectObject(dc, oldP);
    DeleteObject(pen);

    int upId = which == 0 ? ID_SPIN_HOLD_UP : which == 1 ? ID_SPIN_INTERVAL_UP : which == 2 ? ID_SPIN_TRIM_UP : ID_SPIN_MAX_UP;
    int dnId = which == 0 ? ID_SPIN_HOLD_DOWN : which == 1 ? ID_SPIN_INTERVAL_DOWN : which == 2 ? ID_SPIN_TRIM_DOWN : ID_SPIN_MAX_DOWN;
    int midY = (r.top + r.bottom) / 2;
    int upHover = (hoverId_ == upId);
    int dnHover = (hoverId_ == dnId);
    auto tri = [&](int cy, bool up, bool hover) {
        POINT pts[3];
        int cx = divX + spinW / 2;
        int w = S(4), hh = S(3);
        if (up) {
            pts[0] = {cx - w, cy + hh};
            pts[1] = {cx + w, cy + hh};
            pts[2] = {cx, cy - hh};
        } else {
            pts[0] = {cx - w, cy - hh};
            pts[1] = {cx + w, cy - hh};
            pts[2] = {cx, cy + hh};
        }
        HBRUSH br = gdi_.Brush(hover ? kSelectedFore : kTextSub);
        HGDIOBJ ob = SelectObject(dc, br);
        HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, pts, 3);
        SelectObject(dc, op);
        SelectObject(dc, ob);
    };
    tri((r.top + midY) / 2, true, upHover);
    tri((midY + r.bottom) / 2, false, dnHover);
}

MainWindow::PickupGeom MainWindow::ComputePickupGeom() const
{
    PickupGeom g;
    for (const auto& it : kItemInfos) {
        if (it.category >= 0 && it.category < 5) g.groupCount[it.category]++;
    }
    g.itemCardTop = 506;
    g.kwY = 616;
    g.summaryY = 646;
    g.groupsTop = 672;
    int cur = g.groupsTop;
    for (int c = 0; c < 5; ++c) {
        g.groupHdrY[c] = cur;
        cur += 32;
        if (itemGroupOpen_[c]) {
            g.groupBodyY[c] = cur;
            if (g.groupCount[c] > 0) {
                int rows = (g.groupCount[c] + 2) / 3;
                g.groupBodyH[c] = rows * 48 + 4;
            } else {
                g.groupBodyH[c] = 30;
            }
            cur += g.groupBodyH[c];
        }
        cur += 4;
    }
    g.groupsEnd = cur;
    g.itemCardBottom = g.groupsEnd + 10;
    g.exploreY = g.itemCardBottom + 14;
    if (exploreExpanded_) {
        g.exploreActY = g.exploreY + 48;
        g.exploreH = 48 + 2 * 48 + 8;
    } else {
        g.exploreActY = g.exploreY + 48;
        g.exploreH = 50;
    }
    g.hintY = g.exploreY + g.exploreH + 14;
    g.hintH = 206;
    g.contentH = g.hintY + g.hintH + 30;
    return g;
}

int MainWindow::PickupMaxScroll() const
{
    PickupGeom g = ComputePickupGeom();
    int chL = (g_dpi > 0) ? MulDiv(ch_, 96, g_dpi) : ch_;
    return (std::max)(0, g.contentH - chL + 12);
}

void MainWindow::ClampPickupScroll()
{
    int mx = PickupMaxScroll();
    if (pickupScroll_ < 0) pickupScroll_ = 0;
    if (pickupScroll_ > mx) pickupScroll_ = mx;
}

void MainWindow::DrawResIcon(HDC dc, int resId, int x, int y, int size)
{
    Gdiplus::Bitmap* bmp = LoadResIcon(hInst_, resId);
    if (!bmp) return;
    Gdiplus::Graphics g(dc);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    g.DrawImage(bmp, x, y, size, size);
}

void MainWindow::DrawActionTile(HDC dc, const RECT& r, int iconRes, const std::wstring& label, bool checked, int id, bool bold)
{
    bool hover = (hoverId_ == id);
    COLORREF fill = checked ? Mix(RGB(238, 245, 255), RGB(24, 56, 84)) : (hover ? Mix(RGB(248, 250, 253), RGB(42, 46, 52)) : kWhite);
    COLORREF border = checked ? Mix(RGB(170, 202, 242), RGB(58, 110, 160)) : (hover ? Mix(RGB(190, 190, 190), RGB(90, 90, 90)) : Mix(RGB(222, 226, 232), RGB(72, 76, 84)));
    FillRoundBorderC(dc, r, S(6), fill, border, 1, gdi_);
    int h = r.bottom - r.top;
    int iconSz = S((std::min)(30, (h - 8)));
    int ix = r.left + S(6);
    int iy = r.top + (h - iconSz) / 2;
    DrawResIcon(dc, iconRes, ix, iy, iconSz);
    RECT box = {r.right - S(26), r.top + (h - S(16)) / 2, r.right - S(10), r.top + (h + S(16)) / 2};
    FillRoundBorderC(dc, box, S(3), checked ? kBlueBtn : kWhite, checked ? kBlueBtn : (hover ? kSelectedFore : Mix(RGB(148, 163, 184), RGB(124, 134, 148))), 1, gdi_);
    if (checked) {
        HPEN pen = CreatePen(PS_SOLID, (std::max)(1, S(2)), kWhite);
        HGDIOBJ oldP = SelectObject(dc, pen);
        POINT pts[3];
        pts[0].x = box.left + S(4);
        pts[0].y = box.top + S(8);
        pts[1].x = box.left + S(7);
        pts[1].y = box.top + S(11);
        pts[2].x = box.left + S(12);
        pts[2].y = box.top + S(5);
        Polyline(dc, pts, 3);
        SelectObject(dc, oldP);
        DeleteObject(pen);
    }
    RECT tr = {ix + iconSz + S(5), r.top, box.left - S(4), r.bottom};
    DrawTextC(dc, label, tr, kTextMain, bold ? gdi_.fonts[FT_BODYB] : gdi_.fonts[FT_USUB],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

void MainWindow::DrawPickupPage(HDC dc)
{
    PickupGeom geo = ComputePickupGeom();
    auto CR = [&](int x, int y, int w, int h) { return ContentRect(x, y - pickupScroll_, w, h); };
    int chL = (g_dpi > 0) ? MulDiv(ch_, 96, g_dpi) : ch_;
    int visTop = pickupScroll_ - 60;
    int visBot = pickupScroll_ + chL + 60;
    auto visible = [&](int y, int h) { return y + h >= visTop && y <= visBot; };
    auto drawBox = [&](int x, int y, int sz, bool checked, bool hot) {
        RECT box = CR(x, y, sz, sz);
        FillRoundBorderC(dc, box, S(3), checked ? kBlueBtn : kWhite,
                         checked ? kBlueBtn : (hot ? kSelectedFore : Mix(RGB(148, 163, 184), RGB(124, 134, 148))), 1, gdi_);
        if (!checked) return;
        HPEN pen = CreatePen(PS_SOLID, (std::max)(1, S(2)), kWhite);
        HGDIOBJ oldP = SelectObject(dc, pen);
        int u = S(sz) / 16;
        POINT pts[3];
        pts[0].x = box.left + 4 * u;
        pts[0].y = box.top + 8 * u;
        pts[1].x = box.left + 7 * u;
        pts[1].y = box.top + 11 * u;
        pts[2].x = box.left + 12 * u;
        pts[2].y = box.top + 5 * u;
        Polyline(dc, pts, 3);
        SelectObject(dc, oldP);
        DeleteObject(pen);
    };

    DrawTextC(dc, L"自动拾取", CR(28, 20, 300, 38), kTextMain, gdi_.fonts[FT_TITLE], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, L"在下方「自动拾取物品配置」中按分类勾选物品与综合探索动作，滚轮可上下滚动，勾选后立即生效。", CR(28, 60, 668, 24),
              kTextSub, gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    /* ---- 状态卡片 ---- */
    DrawCardC(dc, CR(28, 98, 640, 156), gdi_);
    DrawTextC(dc, L"状态", CR(48, 112, 44, 24), kTextSub, gdi_.fonts[FT_SUB85], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    COLORREF statusColor = kTextMain;
    if (curState_ == AutoPickupController::Running) statusColor = kGreenText;
    else if (curState_ == AutoPickupController::Paused) statusColor = kOrangeText;
    HBRUSH dotBr = gdi_.Brush(statusColor);
    HGDIOBJ ob = SelectObject(dc, dotBr);
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    RECT dot = CR(94, 120, 9, 9);
    Ellipse(dc, dot.left, dot.top, dot.right, dot.bottom);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    std::wstring statusText = BuildStatusText(curState_, curRounds_, curReason_, curElapsed_);
    DrawTextC(dc, statusText, CR(110, 112, 540, 24), statusColor, gdi_.fonts[FT_BODY],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    bool active = (curState_ != AutoPickupController::Stopped);
    DrawPrimaryButton(dc, CR(48, 148, 176, 40), active ? L"停止任务" : L"开始任务", active, ID_BTN_TOGGLE);

    std::wstring hkLabel = Utf8ToWide(configuredHotkey_);
    if (hkLabel.empty()) hkLabel = L"F9";
    if (hkLabel == L"NONE") hkLabel = kHotkeyNoneLabel;
    DrawTextC(dc, L"快捷键", CR(244, 154, 56, 30), kTextMain, gdi_.fonts[FT_BODYB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawCombo(dc, CR(302, 154, 92, 30), hkLabel, ID_COMBO_HOTKEY);
    DrawTextC(dc, L"全局快捷键（仅前台生效，可在设置里改）", CR(406, 154, 246, 30), kTextSub,
              gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, hotkeyNote_, CR(48, 204, 600, 22), kTextSub, gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* ---- 拾取参数卡片 ---- */
    DrawCardC(dc, CR(28, 268, 640, 224), gdi_);
    DrawTextC(dc, L"拾取参数", CR(48, 278, 200, 24), kTextMain, gdi_.fonts[FT_SECTION], DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    DrawTextC(dc, L"拾取键", CR(48, 312, 54, 30), kTextMain, gdi_.fonts[FT_BODY], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    std::wstring pk = Utf8ToWide(Hotkeys::KeyDisplayName(cfg_.pickupKey));
    DrawCombo(dc, CR(108, 312, 70, 30), pk, ID_COMBO_PICKUPKEY);
    DrawTextC(dc, L"默认 F：长按该键拾取；如果游戏内交互键改过键可在这里改", CR(192, 312, 456, 30), kTextSub,
              gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    DrawTextC(dc, L"每轮长按 (毫秒)", CR(48, 352, 114, 30), kTextMain, gdi_.fonts[FT_BODY], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawNumericBorder(dc, CR(168, 352, 96, 30), 0, 0);
    DrawTextC(dc, L"轮次间隔 (毫秒)", CR(292, 352, 114, 30), kTextMain, gdi_.fonts[FT_BODY], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawNumericBorder(dc, CR(416, 352, 96, 30), 0, 1);

    DrawTextC(dc, L"轮次上限 (0=无限)", CR(48, 392, 114, 30), kTextMain, gdi_.fonts[FT_BODY], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawNumericBorder(dc, CR(168, 392, 96, 30), 0, 3);
    DrawTextC(dc, L"完成设定轮数后自动停止并提示；0 表示一直循环", CR(280, 392, 368, 30), kTextSub,
              gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    {
        RECT row = CR(40, 430, 616, 34);
        bool hot = (hoverId_ == ID_CHK_ESC);
        if (hot) FillRoundC(dc, row, S(5), Mix(RGB(246, 246, 246), RGB(52, 52, 52)), gdi_);
        DrawTextC(dc, kTextEscBefore, CR(48, 430, 552, 34), kTextMain, gdi_.fonts[FT_BODY],
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawToggleC(dc, CR(612, 437, 40, 20), cfg_.escBeforeStart, hot, true, gdi_);
    }
    DrawTextC(dc, L"修改后立即生效，并自动写入 AutoPickup.ini。循环为：长按拾取键 → 松开 → 等待间隔 → 再长按。",
              CR(48, 466, 600, 20), kTextSub, gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* ---- 自动拾取物品配置卡片（原「拾取物品等等」） ---- */
    DrawCardC(dc, CR(28, geo.itemCardTop, 640, geo.itemCardBottom - geo.itemCardTop), gdi_);
    DrawTextC(dc, L"自动拾取物品配置", CR(48, 514, 220, 24), kTextMain, gdi_.fonts[FT_SECTION], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, L"图标 + 勾选框，勾选后立即生效", CR(300, 516, 348, 20), kTextSub, gdi_.fonts[FT_USUB],
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    DrawActionTile(dc, CR(40, 544, 304, 30), kLegacyActionRes[0], L"自动拾取（长按）", cfg_.autoPickup, ID_CHK_AUTO_PICKUP);
    DrawActionTile(dc, CR(356, 544, 292, 30), kLegacyActionRes[1], L"自动采集（OCR）", cfg_.autoCollect, ID_CHK_AUTO_COLLECT);
    DrawActionTile(dc, CR(40, 578, 304, 30), kLegacyActionRes[2], L"自动开启宝箱（OCR）", cfg_.autoChest, ID_CHK_AUTO_CHEST);
    DrawActionTile(dc, CR(356, 578, 292, 30), kLegacyActionRes[3], L"自动跳过剧情（Esc）", cfg_.autoSkipStory, ID_CHK_AUTO_SKIP);

    DrawTextC(dc, L"附加关键词", CR(48, geo.kwY, 100, 30), kTextMain, gdi_.fonts[FT_BODY], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    {
        bool focused = hEditKeywords_ && GetFocus() == hEditKeywords_;
        FillRoundBorderC(dc, CR(160, geo.kwY, 280, 30), S(5), kWhite, focused ? kSelectedFore : Mix(RGB(214, 214, 214), RGB(74, 74, 74)), 1, gdi_);
    }
    DrawTextC(dc, L"逗号分隔；留空则只按勾选内容匹配", CR(448, geo.kwY, 212, 30), kTextSub, gdi_.fonts[FT_USUB],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    int itemSel = 0;
    for (int i = 0; i < kItemCount; ++i) if (ItemMaskGet(cfg_.itemMask.c_str(), i)) itemSel++;
    int exploreSel = (cfg_.exploreGather ? 1 : 0) + (cfg_.exploreOpen ? 1 : 0) + (cfg_.exploreTouch ? 1 : 0) +
                     (cfg_.exploreView ? 1 : 0) + (cfg_.exploreCollect ? 1 : 0);
    {
        std::wstring sum = L"已勾选物品 " + std::to_wstring(itemSel) + L" / " + std::to_wstring(kItemCount) +
                           L"，综合探索 " + std::to_wstring(exploreSel) + L" / 5；OCR 命中任一已勾选名称或动作即单点拾取键 10 下。";
        DrawTextC(dc, sum, CR(48, geo.summaryY, 600, 20), kTextSub, gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    static const wchar_t* kCatNames[5] = {L"采集", L"打开", L"触碰", L"查看", L"收集"};
    for (int c = 0; c < 5; ++c) {
        int hy = geo.groupHdrY[c];
        if (visible(hy, 32)) {
            int idToggle = ID_GROUP_BASE + c;
            int idAll = ID_GROUPALL_BASE + c;
            bool hot = (hoverId_ == idToggle || hoverId_ == idAll);
            RECT hr = CR(40, hy, 616, 30);
            FillRoundC(dc, hr, S(5), hot ? Mix(RGB(235, 241, 250), RGB(34, 64, 96)) : Mix(RGB(244, 246, 250), RGB(46, 48, 54)), gdi_);
            DrawTextC(dc, itemGroupOpen_[c] ? L"▾" : L"▸", CR(48, hy, 20, 30), kTextSub, gdi_.fonts[FT_BODY],
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            std::wstring title = std::wstring(kCatNames[c]) + L"（" + std::to_wstring(geo.groupCount[c]) + L"）";
            DrawTextC(dc, title, CR(72, hy, 240, 30), kTextMain, gdi_.fonts[FT_BODYB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            if (geo.groupCount[c] > 0) {
                bool allOn = true;
                for (int i = 0; i < kItemCount; ++i)
                    if (kItemInfos[i].category == c && !ItemMaskGet(cfg_.itemMask.c_str(), i)) { allOn = false; break; }
                drawBox(624, hy + 7, 16, allOn, hoverId_ == idAll);
                DrawTextC(dc, L"全选", CR(576, hy, 44, 30), kTextSub, gdi_.fonts[FT_USUB],
                          DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            } else {
                DrawTextC(dc, L"场景交互动作，请在下方「综合探索」勾选", CR(348, hy, 298, 30), kTextSub, gdi_.fonts[FT_USUB],
                          DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
        }
        if (!itemGroupOpen_[c]) continue;
        int by = geo.groupBodyY[c];
        if (geo.groupCount[c] == 0) {
            if (visible(by, 30)) {
                DrawTextC(dc, L"该分类通过下方「综合探索」中的「打开 / 触碰 / 查看」生效。",
                          CR(52, by, 588, 28), kTextSub, gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
            continue;
        }
        int inGroup = 0;
        for (int i = 0; i < kItemCount; ++i) {
            if (kItemInfos[i].category != c) continue;
            int row = inGroup / 3;
            int col = inGroup % 3;
            inGroup++;
            int ty = by + row * 48;
            if (!visible(ty, 42)) continue;
            RECT tr = CR(48 + col * 203, ty, 194, 42);
            DrawActionTile(dc, tr, kItemInfos[i].iconRes, kItemInfos[i].name, ItemMaskGet(cfg_.itemMask.c_str(), i), ID_ITEM_BASE + i);
        }
    }

    /* ---- 综合探索卡片（可展开，位于物品配置下方） ---- */
    DrawCardC(dc, CR(28, geo.exploreY, 640, geo.exploreH), gdi_);
    {
        bool hot = (hoverId_ == ID_EXPLORE_HEADER);
        RECT hr = CR(40, geo.exploreY + 6, 616, 36);
        if (hot) FillRoundC(dc, hr, S(5), Mix(RGB(238, 243, 250), RGB(34, 64, 96)), gdi_);
        DrawTextC(dc, exploreExpanded_ ? L"▾" : L"▸", CR(48, geo.exploreY + 6, 20, 36), kTextSub, gdi_.fonts[FT_BODY],
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextC(dc, L"综合探索", CR(74, geo.exploreY + 6, 180, 36), kTextMain, gdi_.fonts[FT_SECTION],
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextC(dc, L"采集 / 打开 / 触碰 / 查看 / 收集（按画面文字匹配）", CR(248, geo.exploreY + 6, 400, 36), kTextSub, gdi_.fonts[FT_USUB],
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    if (exploreExpanded_) {
        const bool flags[5] = {cfg_.exploreGather, cfg_.exploreOpen, cfg_.exploreTouch, cfg_.exploreView, cfg_.exploreCollect};
        for (int i = 0; i < 5; ++i) {
            int row = i / 3;
            int col = i % 3;
            int ty = geo.exploreActY + row * 48;
            if (!visible(ty, 42)) continue;
            RECT tr = CR(48 + col * 203, ty, 194, 42);
            DrawActionTile(dc, tr, kExploreActionRes[i], kExploreActionNames[i], flags[i], ID_EXPLORE_BASE + i, true);
        }
    }

    /* ---- 使用提示卡片 ---- */
    DrawCardC(dc, CR(28, geo.hintY, 640, geo.hintH), gdi_);
    DrawTextC(dc, L"使用提示", CR(48, geo.hintY + 6, 200, 24), kTextMain, gdi_.fonts[FT_SECTION], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    std::wstring hint =
        L"识别方式：用 Windows 内置中文 OCR 读取画面前景文字，命中「已勾选物品名称 / 综合探索动作 / 附加关键词」任一才触发单点拾取键 10 下（每下 30ms）。\r\n"
        L"「自动采集」「自动开启宝箱」分别自动加入关键词「采集」「打开」；只勾物品名称只匹配显示该名称的提示。不勾选任何物品 / 综合探索 / 模块时 OCR 不工作。\r\n"
        L"物品名称与图标来自森空岛终末地 WIKI（自然资源、珍贵材料归入「采集」，采集材料归入「收集」）；「打开 / 触碰 / 查看」属于场景交互动作，在「综合探索」中勾选。\r\n"
        L"只在前台为终末地窗口时截屏 / 发键，不读内存、不注入游戏；OCR 依赖系统「中文(简体)」语言组件。全屏独占若捕获失败请改用无边框窗口。";
    DrawTextC(dc, hint, CR(48, geo.hintY + 36, 600, 160), kTextSub, gdi_.fonts[FT_USUB], DT_LEFT | DT_TOP | DT_WORDBREAK);
}

void MainWindow::DrawSettingsPage(HDC dc)
{
    DrawTextC(dc, L"设置", ContentRect(28, 20, 300, 38), kTextMain, gdi_.fonts[FT_TITLE], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, L"常规设置会立即生效并写入 AutoPickup.ini（标注「下次启动生效」的除外）。", ContentRect(28, 60, 660, 24),
              kTextSub, gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    auto toggleRow = [&](int cardX, int cardW, int y, const wchar_t* text, bool on, int id) {
        RECT row = ContentRect(cardX + 8, y, cardW - 16, 32);
        bool hot = (hoverId_ == id);
        if (hot) FillRoundC(dc, row, S(5), Mix(RGB(245, 245, 245), RGB(50, 50, 50)), gdi_);
        DrawTextC(dc, text, ContentRect(cardX + 16, y, cardW - 16 - 16 - 54, 32), kTextMain, gdi_.fonts[FT_BODY],
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawToggleC(dc, ContentRect(cardX + cardW - 16 - 40, y + 6, 40, 20), on, hot, true, gdi_);
    };

    /* ---- 卡片一：启动与窗口 ---- */
    DrawCardC(dc, ContentRect(28, 90, 640, 166), gdi_);
    DrawTextC(dc, L"启动与窗口", ContentRect(44, 96, 260, 22), kTextMain, gdi_.fonts[FT_SECTION], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    toggleRow(28, 640, 122, kTextStartup, startupEnabled_, ID_CHK_STARTUP);
    toggleRow(28, 640, 154, kTextAutoStart, cfg_.autoStart, ID_CHK_AUTOSTART);
    toggleRow(28, 640, 186, kTextStartMin, cfg_.startMinimized, ID_CHK_STARTMIN);
    toggleRow(28, 640, 218, kTextExitOnClose, cfg_.exitOnClose, ID_CHK_EXITONCLOSE);

    /* ---- 卡片二：运行与通知 ---- */
    DrawCardC(dc, ContentRect(28, 266, 640, 236), gdi_);
    DrawTextC(dc, L"运行与通知", ContentRect(44, 272, 260, 22), kTextMain, gdi_.fonts[FT_SECTION], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    toggleRow(28, 640, 296, kTextPreventSleep, cfg_.preventSleep, ID_CHK_PREVENT_SLEEP);
    toggleRow(28, 640, 328, kTextNotify, cfg_.notify, ID_CHK_NOTIFY);
    toggleRow(28, 640, 360, kTextHotkeyGameOnly, cfg_.hotkeyGameOnly, ID_CHK_HOTKEYGAMEONLY);
    toggleRow(28, 640, 392, kTextMemTrim, cfg_.memoryTrim, ID_CHK_MEMTRIM);
    toggleRow(28, 640, 424, kTextSound, cfg_.sound, ID_CHK_SOUND);

    /* 音量行 */
    DrawTextC(dc, L"提示音音量", ContentRect(44, 460, 92, 30), kTextMain, gdi_.fonts[FT_BODY], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT sr = ContentRect(140, 460, 200, 30);
    int x0 = sr.left + S(8), x1 = sr.right - S(8);
    int cy = (sr.top + sr.bottom) / 2;
    int vol = draggingVolume_ ? pendingVolume_ : cfg_.soundVolume;
    if (vol < 0) vol = 0;
    if (vol > 100) vol = 100;
    RECT rail = {x0, cy - S(2), x1, cy + S(2)};
    FillRoundC(dc, rail, S(2), Mix(RGB(216, 216, 216), RGB(78, 78, 78)), gdi_);
    int tx = x0 + MulDiv(x1 - x0, vol, 100);
    RECT filled = {x0, cy - S(2), tx, cy + S(2)};
    if (tx > x0) FillRoundC(dc, filled, S(2), kBlueBtn, gdi_);
    HBRUSH thumbBrush = gdi_.Brush(kWhite);
    HPEN thumbPen = CreatePen(PS_SOLID, (std::max)(1, S(2)), kBlueBtn);
    HGDIOBJ ob = SelectObject(dc, thumbBrush);
    HGDIOBJ op = SelectObject(dc, thumbPen);
    int tr = S(7);
    Ellipse(dc, tx - tr, cy - tr, tx + tr, cy + tr);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(thumbPen);
    DrawTextC(dc, Format(L"%d%%", vol), ContentRect(348, 460, 48, 30), kTextSub, gdi_.fonts[FT_BODY], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawSmallButton(dc, ContentRect(402, 460, 104, 30), L"测试提示音", ID_BTN_TESTSOUND);

    /* ---- 底部左卡：语言（BETA）与深色模式（BETA） ---- */
    DrawCardC(dc, ContentRect(28, 512, 320, 188), gdi_);
    DrawTextC(dc, L"语言 / Language", ContentRect(44, 519, 128, 22), kTextMain, gdi_.fonts[FT_BODYB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    {
        RECT badge = ContentRect(174, 521, 44, 18);
        FillRoundBorderC(dc, badge, S(9), kAccentLight, kAccentBorder, 1, gdi_);
        DrawTextC(dc, L"BETA", badge, kSelectedFore, gdi_.fonts[FT_SUB85], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    DrawTextC(dc, L"更改语言", ContentRect(44, 547, 160, 20), kTextSub, gdi_.fonts[FT_SUB85], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    std::wstring langLabel = L"简体中文";
    if (cfg_.language == "zh-TW") langLabel = L"繁體中文";
    else if (cfg_.language == "en-US") langLabel = L"English";
    DrawCombo(dc, ContentRect(44, 572, 180, 30), langLabel, ID_COMBO_LANGUAGE);
    DrawTextC(dc, L"繁體中文 / English 为 BETA 测试项，切换后立即生效", ContentRect(44, 606, 292, 18), kTextSub, gdi_.fonts[FT_USUB],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    {
        RECT row = ContentRect(36, 630, 304, 32);
        bool hot = (hoverId_ == ID_CHK_DARKMODE);
        if (hot) FillRoundC(dc, row, S(5), Mix(RGB(245, 245, 245), RGB(50, 50, 50)), gdi_);
        DrawTextC(dc, L"深色模式（BETA）", ContentRect(44, 630, 200, 32), kTextMain, gdi_.fonts[FT_BODY],
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT badge = ContentRect(164, 637, 40, 18);
        FillRoundBorderC(dc, badge, S(9), kAccentLight, kAccentBorder, 1, gdi_);
        DrawTextC(dc, L"BETA", badge, kSelectedFore, gdi_.fonts[FT_SUB85], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawToggleC(dc, ContentRect(292, 636, 40, 20), cfg_.theme == "dark", hot, true, gdi_);
    }
    DrawTextC(dc, L"深色模式：Win11 26H2 Fluent 风格，切换后立即生效", ContentRect(44, 670, 292, 18), kTextSub, gdi_.fonts[FT_USUB],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    /* ---- 底部右卡：运行状态 ---- */
    DrawCardC(dc, ContentRect(360, 512, 308, 188), gdi_);
    DrawTextC(dc, L"运行状态", ContentRect(376, 520, 100, 22), kTextMain, gdi_.fonts[FT_BODYB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawSmallButton(dc, ContentRect(554, 516, 98, 28), L"刷新检测", ID_BTN_REFRESH_MON);
    DrawTextC(dc, monUpdated_, ContentRect(376, 547, 276, 18), kTextSub, gdi_.fonts[FT_USUB], DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    DrawTextC(dc, L"自动拾取", ContentRect(376, 568, 62, 20), kTextSub, gdi_.fonts[FT_SUB85], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, monValues_[6], ContentRect(440, 568, 212, 20), monColors_[6] ? monColors_[6] : kTextMain, gdi_.fonts[FT_BODYB],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    DrawTextC(dc, L"游戏窗口", ContentRect(376, 592, 62, 20), kTextSub, gdi_.fonts[FT_SUB85], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, monValues_[0], ContentRect(440, 592, 212, 20), monColors_[0] ? monColors_[0] : kTextMain, gdi_.fonts[FT_BODYB],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    std::wstring windowLine = monValues_[1];
    if (!monValues_[5].empty() && monValues_[5] != L"—") {
        if (!windowLine.empty() && windowLine != L"—") windowLine += L" · ";
        windowLine += monValues_[5];
    }
    DrawTextC(dc, L"窗口标题", ContentRect(376, 616, 62, 20), kTextSub, gdi_.fonts[FT_SUB85], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, windowLine, ContentRect(440, 616, 212, 20), kTextMain, gdi_.fonts[FT_BODYB],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    {
        int visionModules = (cfg_.autoCollect ? 1 : 0) + (cfg_.autoChest ? 1 : 0) + (cfg_.autoSkipStory ? 1 : 0);
        int vus = ctrl_->LastVisionUs();
        std::wstring vinfo = (visionModules > 0 && vus > 0)
            ? Format(L"识别 %d 项 · 上次 %.2f ms · 提示命中 %d · 跳过剧情 %d", visionModules, vus / 1000.0,
                     ctrl_->PromptHits(), ctrl_->StorySkips())
            : Format(L"识别 %d 项 · 等待画面帧（不计入拾取长按）", visionModules);
        DrawTextC(dc, vinfo, ContentRect(376, 640, 276, 18), kTextSub, gdi_.fonts[FT_USUB],
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    DrawTextC(dc, L"深色模式与多语言为 BETA 测试功能，欢迎反馈", ContentRect(376, 668, 276, 18), kTextSub, gdi_.fonts[FT_USUB],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    DrawSmallButton(dc, ContentRect(28, 708, 140, 32), L"恢复默认设置", ID_BTN_RESET);

    /* ---- 开发者选项（BETA 3.0.0 起常驻设置页，无需再连点版本号） ---- */
    DrawCardC(dc, ContentRect(28, 752, 640, 126), gdi_);
    DrawTextC(dc, L"开发者选项", ContentRect(44, 758, 110, 22), kTextMain, gdi_.fonts[FT_BODYB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, L"仅开发调试用 · 已内置在「设置」页（BETA 3.0.0 起无需连点版本号）", ContentRect(152, 759, 500, 20), kTextSub,
              gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    DrawTextC(dc, L"演练模式：只识别窗口，不发送任何按键", ContentRect(44, 788, 300, 30), kTextMain, gdi_.fonts[FT_BODY],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    {
        bool hot = (hoverId_ == ID_CHK_DRYRUN);
        DrawToggleC(dc, ContentRect(350, 793, 40, 20), cfg_.dryRun, hot, true, gdi_);
    }
    DrawTextC(dc, L"内存回收间隔(秒)", ContentRect(398, 788, 120, 30), kTextMain, gdi_.fonts[FT_SUB85], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawNumericBorder(dc, ContentRect(522, 788, 64, 30), 0, 2);
    DrawSmallButton(dc, ContentRect(592, 788, 64, 30), L"清空日志", ID_BTN_DEV_CLEARLOG);
    DrawTextC(dc, L"命令行 --dry-run 强制演练；--no-hotkey 测试时不注册全局快捷键。", ContentRect(44, 826, 610, 18), kTextSub,
              gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void MainWindow::DrawAboutPage(HDC dc)
{
    DrawTextC(dc, L"关于", ContentRect(28, 20, 200, 38), kTextMain, gdi_.fonts[FT_TITLE], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, L"终末地集成工业辅助系统", ContentRect(28, 64, 620, 32), kTextMain, gdi_.fonts[FT_APPNAME], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, L"Endfield AutoCore System · ELACS", ContentRect(30, 98, 500, 20), kTextSub, gdi_.fonts[FT_USUB],
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT vr = ContentRect(24, 124, 220, 28);
    if (hoverId_ == ID_BTN_VERSION) FillRoundC(dc, vr, S(4), kSmallHover, gdi_);
    std::wstring verText = std::wstring(L"版本：") + Program::Version;
    DrawTextC(dc, verText, vr, kSelectedFore, gdi_.fonts[FT_VERSION], DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (cfg_.devMode) {
        DrawTextC(dc, L"开发者选项：已内置在「设置」页底部", ContentRect(290, 127, 380, 22), kSelectedFore, gdi_.fonts[FT_USUB],
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }

    DrawCardC(dc, ContentRect(28, 162, 640, 104), gdi_);
    DrawTextC(dc, L"作者", ContentRect(44, 168, 100, 18), kTextSub, gdi_.fonts[FT_SUB85], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, Program::Author, ContentRect(44, 184, 600, 30), kSelectedFore, gdi_.fonts[FT_AUTHOR], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextC(dc, L"独立开发 / 维护 · 一个喜欢在塔卫二养鳄鱼的终末地玩家，顺手做的轻量桌面小工具。",
              ContentRect(44, 216, 600, 20), kTextSub, gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    {
        RECT tag1 = ContentRect(44, 238, 132, 20);
        FillRoundBorderC(dc, tag1, S(10), Mix(RGB(232, 245, 233), RGB(28, 58, 38)), Mix(RGB(190, 224, 194), RGB(48, 94, 58)), 1, gdi_);
        DrawTextC(dc, L"该软件为开源项目", tag1, kGreenText, gdi_.fonts[FT_USUB], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        RECT tag2 = ContentRect(184, 238, 132, 20);
        FillRoundBorderC(dc, tag2, S(10), Mix(RGB(245, 245, 245), RGB(50, 50, 50)), Mix(RGB(225, 225, 225), RGB(68, 68, 68)), 1, gdi_);
        DrawTextC(dc, L"单文件 exe · 免安装", tag2, kTextSub, gdi_.fonts[FT_USUB], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        RECT tag3 = ContentRect(324, 238, 160, 20);
        FillRoundBorderC(dc, tag3, S(10), Mix(RGB(245, 245, 245), RGB(50, 50, 50)), Mix(RGB(225, 225, 225), RGB(68, 68, 68)), 1, gdi_);
        DrawTextC(dc, L"C11 核心 + C++17 界面", tag3, kTextSub, gdi_.fonts[FT_USUB], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    RECT sep = ContentRect(32, 278, 640, 1);
    FillRectC(dc, sep, Mix(RGB(214, 214, 214), RGB(74, 74, 74)), gdi_);

    std::wstring intro =
        L"面向《明日方舟：终末地》的轻量桌面小工具：托盘常驻，全局快捷键开关；在自动拾取页「自动拾取物品配置」中按分类勾选物品，另有可展开的「综合探索」，全分辨率可用，不切换窗口。\r\n"
        L"BETA 3.0.0：界面升级为 Windows 11 26H2 Fluent 风格，新增 Win11 风格深色模式（BETA）以及繁體中文 / English 界面翻译（BETA，均在设置页切换）；开发者选项移入设置页；默认勾选全部 127 项物品（自动跳过剧情默认不勾）；修复捡取后长时间闲置再靠近箱子响应延迟的问题。";
    DrawTextC(dc, intro, ContentRect(32, 294, 640, 96), kTextSub, gdi_.fonts[FT_USUB], DT_LEFT | DT_TOP | DT_WORDBREAK);

    DrawSmallButton(dc, ContentRect(32, 404, 132, 34), L"打开配置文件", ID_BTN_ABOUT_CONFIG);
    DrawSmallButton(dc, ContentRect(176, 404, 120, 34), L"打开日志文件", ID_BTN_ABOUT_LOG);
    DrawSmallButton(dc, ContentRect(308, 404, 128, 34), L"打开日志目录", ID_BTN_ABOUT_LOGDIR);
    DrawSmallButton(dc, ContentRect(448, 404, 104, 34), L"打开日志", ID_BTN_ABOUT_LOGWIN);
    DrawSmallButton(dc, ContentRect(564, 404, 96, 34), L"清空日志", ID_BTN_LOG_CLEAR);

    std::wstring tip =
        L"「打开日志」会在独立窗口中查看实时运行日志（级别筛选、自动滚动、打开日志文件 / 目录、清空日志）；关闭日志窗口不会退出程序，也不影响自动拾取。\r\n"
        L"日志文件：" + Logger::Path();
    DrawTextC(dc, tip, ContentRect(32, 456, 640, 132), kTextSub, gdi_.fonts[FT_USUB], DT_LEFT | DT_TOP | DT_WORDBREAK);

    std::wstring footer = std::wstring(Program::Version) + L" · 作者：" + Program::Author + L" · 该软件为开源项目";
    DrawTextC(dc, footer, ContentRect(32, 704, 640, 24), kTextSub, gdi_.fonts[FT_USUB], DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

/* ------------------------------------------------------------------ */
/* 命中测试 / 交互                                                     */
/* ------------------------------------------------------------------ */

int MainWindow::HitTest(POINT pt) const
{
    /* 侧栏（可滚动子菜单，命中区域随 navScroll_ 与 DPI 同步） */
    if (pt.x < S(kSidebarW)) {
        if (NavMaxScroll() > 0 && ContainsPt(NavTrackRect(), pt)) return ID_NAV_SCROLLBAR;
        const int vpTop = NavViewportTop();
        const int vpH = NavViewportHeight();
        const int clipRight = (NavMaxScroll() > 0) ? S(kSidebarW - 12) : S(kSidebarW);
        if (pt.x >= clipRight) return ID_NONE;
        if (pt.y < S(vpTop) || pt.y >= S(vpTop + vpH)) return ID_NONE;
        std::vector<NavItem> items = BuildNavItems();
        for (const auto& it : items) {
            RECT r = MkRect(it.x, vpTop + it.y - navScroll_, it.w, it.h);
            if (ContainsPt(r, pt)) {
                if (it.checkable) {
                    RECT box = MkRect(it.x + it.w - 34, vpTop + it.y - navScroll_, 34, it.h);
                    if (ContainsPt(box, pt)) return NavCheckId(it.id);
                }
                return it.id;
            }
        }
        return ID_NONE;
    }

    switch (page_) {
    case Page::Pickup: {
        POINT q = pt;
        q.y += S(pickupScroll_);
        if (q.y < 0 || q.y > ComputePickupGeom().contentH + 20) return ID_NONE;
        if (ContainsPt(ContentRect(48, 148, 176, 40), q)) return ID_BTN_TOGGLE;
        if (ContainsPt(ContentRect(302, 154, 92, 30), q)) return ID_COMBO_HOTKEY;
        if (ContainsPt(ContentRect(108, 312, 70, 30), q)) return ID_COMBO_PICKUPKEY;
        if (ContainsPt(ContentRect(168 + 96 - 18, 352, 18, 15), q)) return ID_SPIN_HOLD_UP;
        if (ContainsPt(ContentRect(168 + 96 - 18, 367, 18, 15), q)) return ID_SPIN_HOLD_DOWN;
        if (ContainsPt(ContentRect(416 + 96 - 18, 352, 18, 15), q)) return ID_SPIN_INTERVAL_UP;
        if (ContainsPt(ContentRect(416 + 96 - 18, 367, 18, 15), q)) return ID_SPIN_INTERVAL_DOWN;
        if (ContainsPt(ContentRect(168 + 96 - 18, 392, 18, 15), q)) return ID_SPIN_MAX_UP;
        if (ContainsPt(ContentRect(168 + 96 - 18, 407, 18, 15), q)) return ID_SPIN_MAX_DOWN;
        if (ContainsPt(ContentRect(40, 430, 616, 34), q)) return ID_CHK_ESC;
        if (ContainsPt(ContentRect(40, 544, 304, 30), q)) return ID_CHK_AUTO_PICKUP;
        if (ContainsPt(ContentRect(356, 544, 292, 30), q)) return ID_CHK_AUTO_COLLECT;
        if (ContainsPt(ContentRect(40, 578, 304, 30), q)) return ID_CHK_AUTO_CHEST;
        if (ContainsPt(ContentRect(356, 578, 292, 30), q)) return ID_CHK_AUTO_SKIP;
        PickupGeom geo = ComputePickupGeom();
        for (int c = 0; c < 5; ++c) {
            int hy = geo.groupHdrY[c];
            if (ContainsPt(ContentRect(40, hy, 616, 30), q)) {
                if (geo.groupCount[c] > 0 && ContainsPt(ContentRect(576, hy, 72, 30), q)) return ID_GROUPALL_BASE + c;
                return ID_GROUP_BASE + c;
            }
            if (!itemGroupOpen_[c] || geo.groupCount[c] == 0) continue;
            int inGroup = 0;
            for (int i = 0; i < kItemCount; ++i) {
                if (kItemInfos[i].category != c) continue;
                int row = inGroup / 3;
                int col = inGroup % 3;
                inGroup++;
                int ty = geo.groupBodyY[c] + row * 48;
                if (ContainsPt(ContentRect(48 + col * 203, ty, 194, 42), q)) return ID_ITEM_BASE + i;
            }
        }
        if (ContainsPt(ContentRect(40, geo.exploreY + 6, 616, 36), q)) return ID_EXPLORE_HEADER;
        if (exploreExpanded_) {
            for (int i = 0; i < 5; ++i) {
                int row = i / 3;
                int col = i % 3;
                int ty = geo.exploreActY + row * 48;
                if (ContainsPt(ContentRect(48 + col * 203, ty, 194, 42), q)) return ID_EXPLORE_BASE + i;
            }
        }
        return ID_NONE;
    }
    case Page::Settings: {
        struct Row { int x, y, w, id; };
        const Row rows[] = {{28, 122, 640, ID_CHK_STARTUP},
                            {28, 154, 640, ID_CHK_AUTOSTART},
                            {28, 186, 640, ID_CHK_STARTMIN},
                            {28, 218, 640, ID_CHK_EXITONCLOSE},
                            {28, 296, 640, ID_CHK_PREVENT_SLEEP},
                            {28, 328, 640, ID_CHK_NOTIFY},
                            {28, 360, 640, ID_CHK_HOTKEYGAMEONLY},
                            {28, 392, 640, ID_CHK_MEMTRIM},
                            {28, 424, 640, ID_CHK_SOUND}};
        for (const auto& it : rows) {
            if (ContainsPt(ContentRect(it.x + 8, it.y, it.w - 16, 32), pt)) return it.id;
        }
        if (ContainsPt(ContentRect(36, 630, 304, 32), pt)) return ID_CHK_DARKMODE;
        if (ContainsPt(ContentRect(140, 460, 200, 30), pt)) return ID_SLIDER_VOLUME;
        if (ContainsPt(ContentRect(402, 460, 104, 30), pt)) return ID_BTN_TESTSOUND;
        if (ContainsPt(ContentRect(44, 572, 180, 30), pt)) return ID_COMBO_LANGUAGE;
        if (ContainsPt(ContentRect(554, 516, 98, 28), pt)) return ID_BTN_REFRESH_MON;
        if (ContainsPt(ContentRect(28, 708, 140, 32), pt)) return ID_BTN_RESET;
        if (ContainsPt(ContentRect(40, 784, 320, 34), pt)) return ID_CHK_DRYRUN;
        if (ContainsPt(ContentRect(522 + 64 - 18, 788, 18, 15), pt)) return ID_SPIN_TRIM_UP;
        if (ContainsPt(ContentRect(522 + 64 - 18, 803, 18, 15), pt)) return ID_SPIN_TRIM_DOWN;
        if (ContainsPt(ContentRect(592, 788, 64, 30), pt)) return ID_BTN_DEV_CLEARLOG;
        break;
    }
    case Page::About:
        if (ContainsPt(ContentRect(24, 124, 220, 28), pt)) return ID_BTN_VERSION;
        if (ContainsPt(ContentRect(32, 404, 132, 34), pt)) return ID_BTN_ABOUT_CONFIG;
        if (ContainsPt(ContentRect(176, 404, 120, 34), pt)) return ID_BTN_ABOUT_LOG;
        if (ContainsPt(ContentRect(308, 404, 128, 34), pt)) return ID_BTN_ABOUT_LOGDIR;
        if (ContainsPt(ContentRect(448, 404, 104, 34), pt)) return ID_BTN_ABOUT_LOGWIN;
        if (ContainsPt(ContentRect(564, 404, 96, 34), pt)) return ID_BTN_LOG_CLEAR;
        break;
    }

    return ID_NONE;
}

void MainWindow::OnMouseMove(POINT pt)
{
    if (navScrollDragging_) {
        RECT tr = NavTrackRect();
        RECT th = NavThumbRect();
        int span = (tr.bottom - tr.top) - (th.bottom - th.top);
        if (span > 0) {
            int y = pt.y - navScrollGrab_ - tr.top;
            if (y < 0) y = 0;
            if (y > span) y = span;
            int mx = NavMaxScroll();
            ScrollNavTo((int)lround((double)y * mx / span));
        }
        return;
    }
    if (draggingVolume_) {
        UpdateVolumeFromPoint(pt);
        return;
    }
    if (!mouseTracing_) {
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd_;
        tme.dwHoverTime = 0;
        TrackMouseEvent(&tme);
        mouseTracing_ = true;
    }
    int hit = HitTest(pt);
    if (hit != hoverId_) {
        hoverId_ = hit;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void MainWindow::OnLButtonDown(POINT pt)
{
    SetFocus(hwnd_);
    int hit = HitTest(pt);
    if (hit == ID_NAV_SCROLLBAR) {
        RECT th = NavThumbRect();
        int thumbH = th.bottom - th.top;
        if (thumbH <= 0) return;
        if (pt.y >= th.top && pt.y < th.bottom) {
            navScrollGrab_ = pt.y - th.top;
        } else {
            int vpH = NavViewportHeight();
            int dir = pt.y < th.top ? -1 : 1;
            ScrollNavTo(navScroll_ + dir * (std::max)(S(40), vpH * 3 / 4));
            th = NavThumbRect();
            thumbH = th.bottom - th.top;
            if (pt.y >= th.top && pt.y < th.bottom) navScrollGrab_ = pt.y - th.top;
            else navScrollGrab_ = thumbH / 2;
        }
        navScrollDragging_ = true;
        SetCapture(hwnd_);
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (hit == ID_SLIDER_VOLUME) {
        draggingVolume_ = true;
        pendingVolume_ = cfg_.soundVolume;
        SetCapture(hwnd_);
        UpdateVolumeFromPoint(pt);
        return;
    }
    switch (hit) {
    case ID_SPIN_HOLD_UP: NudgeByField(NumHold, +1); return;
    case ID_SPIN_HOLD_DOWN: NudgeByField(NumHold, -1); return;
    case ID_SPIN_INTERVAL_UP: NudgeByField(NumInterval, +1); return;
    case ID_SPIN_INTERVAL_DOWN: NudgeByField(NumInterval, -1); return;
    case ID_SPIN_MAX_UP: NudgeByField(NumMaxRounds, +1); return;
    case ID_SPIN_MAX_DOWN: NudgeByField(NumMaxRounds, -1); return;
    case ID_SPIN_TRIM_UP: NudgeByField(NumTrim, +1); return;
    case ID_SPIN_TRIM_DOWN: NudgeByField(NumTrim, -1); return;
    default: break;
    }
    if (hit != ID_NONE) {
        pressedId_ = hit;
        SetCapture(hwnd_);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void MainWindow::OnLButtonUp(POINT pt)
{
    if (navScrollDragging_) {
        navScrollDragging_ = false;
        if (GetCapture() == hwnd_) ReleaseCapture();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (draggingVolume_) {
        UpdateVolumeFromPoint(pt);
        draggingVolume_ = false;
        if (GetCapture() == hwnd_) ReleaseCapture();
        if (pendingVolume_ != cfg_.soundVolume && owner_) {
            int v = pendingVolume_;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.soundVolume = v; });
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (pressedId_ != ID_NONE) {
        int pid = pressedId_;
        pressedId_ = ID_NONE;
        if (GetCapture() == hwnd_) ReleaseCapture();
        int hit = HitTest(pt);
        InvalidateRect(hwnd_, nullptr, FALSE);
        if (hit == pid) Activate(pid);
    }
}

void MainWindow::UpdateVolumeFromPoint(POINT pt)
{
    RECT sr = ContentRect(140, 460, 200, 30);
    int x0 = sr.left + S(8), x1 = sr.right - S(8);
    int x = pt.x;
    if (x < x0) x = x0;
    if (x > x1) x = x1;
    int v = (x1 > x0) ? (int)lround((double)(x - x0) * 100.0 / (double)(x1 - x0)) : 0;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    if (v != pendingVolume_) {
        pendingVolume_ = v;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

int MainWindow::ShowComboPopup(const RECT& rect, const std::vector<std::wstring>& items, int selected, const std::vector<bool>& disabled)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return -1;
    for (int i = 0; i < (int)items.size(); i++) {
        UINT flags = MF_STRING;
        if (i == selected) flags |= MF_CHECKED;
        if (i < (int)disabled.size() && disabled[i]) flags |= MF_DISABLED | MF_GRAYED;
        std::wstring label = TrText(items[i]);
        AppendMenuW(menu, flags, (UINT_PTR)(i + 1), label.c_str());
    }
    POINT pt = {rect.left, rect.bottom};
    ClientToScreen(hwnd_, &pt);
    SetForegroundWindow(hwnd_);
    int cmd = (int)TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY, pt.x, pt.y, hwnd_, nullptr);
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (cmd <= 0) return -1;
    return cmd - 1;
}

void MainWindow::ToggleGroup()
{
    groupExpanded_ = !groupExpanded_;
    ClampNavScroll();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::Activate(int id)
{
    switch (id) {
    case ID_NAV_GROUP: ToggleGroup(); break;
    case ID_NAV_PICKUP: ShowPage(Page::Pickup); break;
    case ID_CHK_AUTO_PICKUP:
        if (owner_) {
            bool v = !cfg_.autoPickup;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.autoPickup = v; });
        }
        break;
    case ID_CHK_AUTO_COLLECT:
        if (owner_) {
            bool v = !cfg_.autoCollect;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.autoCollect = v; });
        }
        break;
    case ID_CHK_AUTO_CHEST:
        if (owner_) {
            bool v = !cfg_.autoChest;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.autoChest = v; });
        }
        break;
    case ID_CHK_AUTO_SKIP:
        if (owner_) {
            bool v = !cfg_.autoSkipStory;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.autoSkipStory = v; });
        }
        break;
    case ID_NAV_SETTINGS: ShowPage(Page::Settings); break;
    case ID_NAV_ABOUT: ShowPage(Page::About); break;
    case ID_BTN_TOGGLE:
        if (owner_) owner_->ToggleFromUi();
        break;
    case ID_COMBO_HOTKEY: {
        std::vector<std::wstring> items;
        for (int i = 0; i < 12; i++) items.push_back(kPickerBigKeys[i]);
        items.push_back(kHotkeyNoneLabel);
        std::wstring cur = Utf8ToWide(configuredHotkey_);
        int sel = -1;
        if (cur == L"NONE") sel = 12;
        else {
            for (int i = 0; i < 12; i++)
                if (items[i] == cur) sel = i;
        }
        int idx = ShowComboPopup(ContentRect(302, 154, 92, 30), items, sel);
        if (idx >= 0 && owner_) {
            std::string target = (idx == 12) ? "NONE" : WideToUtf8(items[idx]);
            owner_->SetHotkeyFromUi(target);
        }
        break;
    }
    case ID_COMBO_PICKUPKEY: {
        std::vector<std::wstring> items;
        for (int i = 0; i < 8; i++) items.push_back(kPickupKeys[i]);
        std::wstring cur = Utf8ToWide(Hotkeys::KeyDisplayName(cfg_.pickupKey));
        int sel = 0;
        for (int i = 0; i < 8; i++)
            if (items[i] == cur) sel = i;
        int idx = ShowComboPopup(ContentRect(108, 312, 70, 30), items, sel);
        if (idx >= 0 && owner_) owner_->SetPickupKeyFromUi(WideToUtf8(items[idx]));
        break;
    }
    case ID_COMBO_LANGUAGE: {
        /* BETA 3.0.0：简体中文 / 繁體中文（BETA）/ English（BETA），切换后立即生效 */
        std::vector<std::wstring> items = {L"简体中文", L"繁體中文", L"English"};
        std::vector<std::string> codes = {"zh-CN", "zh-TW", "en-US"};
        int cur = 0;
        for (int i = 0; i < 3; ++i) if (cfg_.language == codes[i]) cur = i;
        int idx = ShowComboPopup(ContentRect(44, 572, 180, 30), items, cur);
        if (idx >= 0 && idx < 3 && owner_) {
            std::string code = codes[idx];
            owner_->UpdateSettingsFromUi([code](Config& c) { c.language = code; });
            Logger::Info(L"界面语言已切换：" + Utf8ToWide(code));
        }
        break;
    }
    case ID_CHK_DARKMODE:
        if (owner_) {
            bool v = (cfg_.theme != "dark");
            owner_->UpdateSettingsFromUi([v](Config& c) { c.theme = v ? "dark" : "light"; });
            Logger::Info(v ? L"深色模式已开启（Win11 26H2 Fluent 风格，BETA）" : L"深色模式已关闭");
        }
        break;
    case ID_CHK_ESC:
        if (owner_) {
            bool v = !cfg_.escBeforeStart;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.escBeforeStart = v; });
        }
        break;
    case ID_BTN_REFRESH_MON: RefreshMonitor(); break;
    case ID_BTN_LOG_CLEAR:
    case ID_BTN_DEV_CLEARLOG:
        if (owner_) owner_->ClearLogFile();
        break;
    case ID_CHK_STARTUP:
        if (owner_) owner_->SetStartupFromUi(!startupEnabled_);
        break;
    case ID_CHK_AUTOSTART:
        if (owner_) {
            bool v = !cfg_.autoStart;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.autoStart = v; });
        }
        break;
    case ID_CHK_STARTMIN:
        if (owner_) {
            bool v = !cfg_.startMinimized;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.startMinimized = v; });
        }
        break;
    case ID_CHK_EXITONCLOSE:
        if (owner_) {
            bool v = !cfg_.exitOnClose;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.exitOnClose = v; });
            owner_->Notify(v ? L"已设置：关闭主窗口时直接退出软件" : L"已设置：关闭主窗口时最小化到托盘");
        }
        break;
    case ID_CHK_PREVENT_SLEEP:
        if (owner_) {
            bool v = !cfg_.preventSleep;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.preventSleep = v; });
        }
        break;
    case ID_CHK_NOTIFY:
        if (owner_) {
            bool v = !cfg_.notify;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.notify = v; });
        }
        break;
    case ID_CHK_HOTKEYGAMEONLY:
        if (owner_) {
            bool v = !cfg_.hotkeyGameOnly;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.hotkeyGameOnly = v; });
        }
        break;
    case ID_CHK_MEMTRIM:
        if (owner_) {
            bool v = !cfg_.memoryTrim;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.memoryTrim = v; });
        }
        break;
    case ID_CHK_SOUND:
        if (owner_) {
            bool v = !cfg_.sound;
            owner_->UpdateSettingsFromUi([v](Config& c) { c.sound = v; });
        }
        break;
    case ID_BTN_TESTSOUND:
        if (owner_) owner_->TestSoundFromUi();
        break;
    case ID_BTN_RESET:
        if (owner_) {
            owner_->UpdateSettingsFromUi([](Config& c) {
                c.holdMs = 1800;
                c.intervalMs = 250;
                c.pickupKey = "F";
                c.escBeforeStart = false;
                c.hotkey = "F9";
                c.autoStart = false;
                c.startMinimized = false;
                c.notify = true;
                c.memoryTrim = true;
                c.trimIntervalSec = 30;
                c.sound = true;
                c.soundVolume = 50;
                c.hotkeyGameOnly = true;
                c.exitOnClose = false;
                c.maxRounds = 0;
                c.preventSleep = false;
                c.autoPickup = true;
                c.autoCollect = false;
                c.autoChest = false;
                c.autoSkipStory = false;
                c.ocrKeywords.clear();
                c.itemMask = "7fffffffffffffffffffffffffffffff";
                c.exploreGather = false;
                c.exploreOpen = false;
                c.exploreTouch = false;
                c.exploreView = false;
                c.exploreCollect = false;
                c.pressCount = 10;
                c.devMode = true;
                c.theme = "light";
                c.language = "zh-CN";
            });
            owner_->Notify(L"设置已恢复默认值（长按 1800 毫秒 / 间隔 250 毫秒 / 连按 10 下 / 拾取键 F / 快捷键 F9）");
        }
        break;
    case ID_CHK_DRYRUN:
        if (owner_) {
            bool v = !cfg_.dryRun;
            if (v && ctrl_->State() != AutoPickupController::Stopped) Logger::Info(L"开启演练模式前已停止当前自动拾取");
            owner_->UpdateSettingsFromUi([v](Config& c) { c.dryRun = v; });
        }
        break;
    case ID_BTN_VERSION:
        versionClicks_++;
        if (owner_ && versionClicks_ >= 5) {
            versionClicks_ = 0;
            owner_->Notify(L"开发者选项已常驻「设置」页底部，无需连点版本号");
        }
        break;
    case ID_BTN_ABOUT_CONFIG: if (owner_) owner_->OpenConfigFile(); break;
    case ID_BTN_ABOUT_LOG: if (owner_) owner_->OpenLogFile(); break;
    case ID_BTN_ABOUT_LOGDIR: if (owner_) owner_->OpenLogDirectory(); break;
    case ID_BTN_ABOUT_LOGWIN: if (owner_) owner_->ShowLogWindow(); break;
    case ID_EXPLORE_HEADER:
        exploreExpanded_ = !exploreExpanded_;
        ClampPickupScroll();
        LayoutChildren();
        InvalidateRect(hwnd_, nullptr, FALSE);
        break;
    default:
        if (id >= ID_ITEM_BASE && id < ID_ITEM_BASE + kItemCount && owner_) {
            int idx = id - ID_ITEM_BASE;
            char mask[40];
            strncpy(mask, cfg_.itemMask.c_str(), sizeof(mask) - 1);
            mask[sizeof(mask) - 1] = '\0';
            bool next = !ItemMaskGet(mask, idx);
            ItemMaskSet(mask, sizeof(mask), idx, next);
            std::string nm = mask;
            owner_->UpdateSettingsFromUi([nm](Config& c) { c.itemMask = nm; });
        } else if (id >= ID_EXPLORE_BASE && id < ID_EXPLORE_BASE + 5 && owner_) {
            int idx = id - ID_EXPLORE_BASE;
            bool v = false;
            if (idx == 0) v = !cfg_.exploreGather;
            else if (idx == 1) v = !cfg_.exploreOpen;
            else if (idx == 2) v = !cfg_.exploreTouch;
            else if (idx == 3) v = !cfg_.exploreView;
            else if (idx == 4) v = !cfg_.exploreCollect;
            owner_->UpdateSettingsFromUi([idx, v](Config& c) {
                if (idx == 0) c.exploreGather = v;
                else if (idx == 1) c.exploreOpen = v;
                else if (idx == 2) c.exploreTouch = v;
                else if (idx == 3) c.exploreView = v;
                else if (idx == 4) c.exploreCollect = v;
            });
        } else if (id >= ID_GROUP_BASE && id < ID_GROUP_BASE + 5) {
            int c = id - ID_GROUP_BASE;
            itemGroupOpen_[c] = !itemGroupOpen_[c];
            ClampPickupScroll();
            LayoutChildren();
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (id >= ID_GROUPALL_BASE && id < ID_GROUPALL_BASE + 5 && owner_) {
            int c = id - ID_GROUPALL_BASE;
            char mask[40];
            strncpy(mask, cfg_.itemMask.c_str(), sizeof(mask) - 1);
            mask[sizeof(mask) - 1] = '\0';
            bool allOn = true;
            for (int i = 0; i < kItemCount; ++i)
                if (kItemInfos[i].category == c && !ItemMaskGet(mask, i)) { allOn = false; break; }
            for (int i = 0; i < kItemCount; ++i)
                if (kItemInfos[i].category == c) ItemMaskSet(mask, sizeof(mask), i, !allOn);
            std::string nm = mask;
            owner_->UpdateSettingsFromUi([nm](Config& c2) { c2.itemMask = nm; });
        }
        break;
    }
}

/* ------------------------------------------------------------------ */
/* 数值输入                                                            */
/* ------------------------------------------------------------------ */

MainWindow::NumField MainWindow::FieldOfHwnd(HWND h) const
{
    if (h == hEditInterval_) return NumInterval;
    if (h == hEditTrim_) return NumTrim;
    if (h == hEditMaxRounds_) return NumMaxRounds;
    return NumHold;
}

WNDPROC MainWindow::OrigProc(HWND h) const
{
    if (h == hEditHold_) return origHoldProc_;
    if (h == hEditInterval_) return origIntervalProc_;
    if (h == hEditTrim_) return origTrimProc_;
    if (h == hEditMaxRounds_) return origMaxProc_;
    return nullptr;
}

void MainWindow::ApplyNumeric(NumField field, int value)
{
    if (!owner_) return;
    if (field == NumHold) {
        int lo = 200, hi = 10000;
        if (value < lo) value = lo;
        if (value > hi) value = hi;
        owner_->SetTimingFromUi(value, cfg_.intervalMs);
    } else if (field == NumInterval) {
        int lo = 100, hi = 5000;
        if (value < lo) value = lo;
        if (value > hi) value = hi;
        owner_->SetTimingFromUi(cfg_.holdMs, value);
    } else if (field == NumTrim) {
        int lo = 5, hi = 600;
        if (value < lo) value = lo;
        if (value > hi) value = hi;
        owner_->UpdateSettingsFromUi([value](Config& c) { c.trimIntervalSec = value; });
    } else {
        int lo = 0, hi = 9999;
        if (value < lo) value = lo;
        if (value > hi) value = hi;
        owner_->UpdateSettingsFromUi([value](Config& c) { c.maxRounds = value; });
    }
}

void MainWindow::CommitNumeric(HWND h)
{
    if (committing_ || !h) return;
    int lo = 200, hi = 10000, cur = cfg_.holdMs;
    NumField field = FieldOfHwnd(h);
    if (field == NumInterval) {
        lo = 100;
        hi = 5000;
        cur = cfg_.intervalMs;
    } else if (field == NumTrim) {
        lo = 5;
        hi = 600;
        cur = cfg_.trimIntervalSec;
    } else if (field == NumMaxRounds) {
        lo = 0;
        hi = 9999;
        cur = cfg_.maxRounds;
    }
    wchar_t buf[64] = {0};
    GetWindowTextW(h, buf, 64);
    wchar_t* end = nullptr;
    long v = wcstol(buf, &end, 10);
    int value = cur;
    if (end != buf) value = (int)v;
    if (value < lo) value = lo;
    if (value > hi) value = hi;
    committing_ = true;
    std::wstring norm = std::to_wstring(value);
    if (norm != buf) SetWindowTextW(h, norm.c_str());
    ApplyNumeric(field, value);
    committing_ = false;
}

void MainWindow::CommitKeywords()
{
    if (committing_ || !hEditKeywords_ || !owner_) return;
    wchar_t buf[256] = {0};
    GetWindowTextW(hEditKeywords_, buf, 256);
    std::wstring w = TrimWs(buf);
    if (w.empty()) w = L"拾取,开启";
    std::string utf8 = WideToUtf8(w);
    if (utf8.size() >= 256) {
        w = w.substr(0, 80);
        utf8 = WideToUtf8(w);
    }
    if (utf8 == cfg_.ocrKeywords) return;
    committing_ = true;
    owner_->UpdateSettingsFromUi([utf8](Config& c) { c.ocrKeywords = utf8; });
    committing_ = false;
}

void MainWindow::NudgeByField(NumField field, int deltaSteps)
{
    if (committing_ || !owner_) return;
    int cur = cfg_.holdMs, step = 100, lo = 200, hi = 10000;
    HWND h = hEditHold_;
    if (field == NumInterval) {
        cur = cfg_.intervalMs;
        step = 50;
        lo = 100;
        hi = 5000;
        h = hEditInterval_;
    } else if (field == NumTrim) {
        cur = cfg_.trimIntervalSec;
        step = 5;
        lo = 5;
        hi = 600;
        h = hEditTrim_;
    } else if (field == NumMaxRounds) {
        cur = cfg_.maxRounds;
        step = 1;
        lo = 0;
        hi = 9999;
        h = hEditMaxRounds_;
    }
    /* 若输入框里有合法数值则以输入框为准，避免覆盖用户刚输入的内容 */
    if (h) {
        wchar_t buf[64] = {0};
        GetWindowTextW(h, buf, 64);
        wchar_t* end = nullptr;
        long v = wcstol(buf, &end, 10);
        if (end != buf) cur = (int)v;
    }
    int nv = cur + deltaSteps * step;
    if (nv < lo) nv = lo;
    if (nv > hi) nv = hi;
    committing_ = true;
    if (h) SetWindowTextW(h, std::to_wstring(nv).c_str());
    committing_ = false;
    ApplyNumeric(field, nv);
}

/* ------------------------------------------------------------------ */
/* 监视 / 日志刷新                                                     */
/* ------------------------------------------------------------------ */

void MainWindow::RefreshMonitorValues()
{
    WindowInfo info = Native::DescribeGameWindow();
    for (int i = 0; i < 8; i++) {
        monValues_[i].clear();
        monColors_[i] = kTextMain;
    }
    if (info.found) {
        if (info.foreground) {
            monValues_[0] = L"已找到 · 前台";
            monColors_[0] = kGreenText;
        } else {
            monValues_[0] = L"非前台（暂停发键）";
            monColors_[0] = kOrangeText;
        }
        monValues_[1] = info.title.empty() ? L"（无标题）" : info.title;
        monValues_[2] = info.className;
        monValues_[3] = info.foreground ? L"是（可以正常识别 / 发送按键）" : L"否（任务会静默暂停，等待切回游戏）";
        monColors_[3] = info.foreground ? kGreenText : kOrangeText;
        monValues_[4] = Format(L"%d × %d", info.width, info.height);
        monValues_[5] = Format(L"PID %d", info.processId);
    } else {
        monValues_[0] = L"未找到（请先打开终末地）";
        monColors_[0] = kTextSub;
        for (int i = 1; i <= 5; i++) {
            monValues_[i] = L"—";
            monColors_[i] = kTextMain;
        }
    }
    if (curState_ == AutoPickupController::Running) {
        monValues_[6] = Format(L"运行中（第 %d 轮）", curRounds_);
        monColors_[6] = kGreenText;
    } else if (curState_ == AutoPickupController::Paused) {
        monValues_[6] = L"已暂停（" + curReason_ + L"）";
        monColors_[6] = kOrangeText;
    } else {
        monValues_[6] = L"已停止";
        monColors_[6] = kTextSub;
    }
    monValues_[7] = Format(L"共完成 %d 轮 · 已运行 %s%s", curRounds_, FormatDuration(curElapsed_).c_str(),
                           ctrl_->DryRun() ? L" · 演练模式（不发送按键）" : L"");
    SYSTEMTIME st;
    GetLocalTime(&st);
    monUpdated_ = Format(L"上次检测：%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
}

void MainWindow::RefreshMonitor()
{
    RefreshMonitorValues();
    if (page_ == Page::Settings) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::SyncLog()
{
    if (logWin_) logWin_->SyncLog();
}

/* ================================================================== */
/* TrayApp                                                             */
/* ================================================================== */

namespace {
constexpr int kHotkeyId = 0x4F45;
constexpr UINT WM_TRAY = WM_APP + 1;

const wchar_t* kTrayTitle = L"终末地集成工业辅助系统 BETA 3.0.0";
}

TrayApp::TrayApp(AutoPickupController& ctrl, HINSTANCE hInst, const Config& config, bool smoke, HANDLE showEvent)
    : ctrl_(ctrl), hInst_(hInst), showEvent_(showEvent), smoke_(smoke)
{
    window_ = new MainWindow(this, &ctrl_, hInst_);
    if (smoke_) return;

    lastSeq_ = ctrl_.StateSeq();
    lastState_ = ctrl_.State();
    UpdateVisual(AutoPickupController::Stopped);
    UpdateTooltip(AutoPickupController::Stopped, ctrl_.Rounds(), ctrl_.PauseReason());
    ApplyHotkey(config, false);
    window_->SyncConfig(config);
    window_->SyncSettings(config, Startup::IsEnabled());
    window_->SyncState(ctrl_.State(), ctrl_.Rounds(), ctrl_.PauseReason(), ctrl_.ElapsedSeconds());
    window_->SyncHotkey(effectiveHotkey_, config.hotkey);

    if (!config.startMinimized) {
        if (Native::IsGameOrFullscreenForeground()) {
            Logger::Info(L"检测到游戏/全屏窗口在前台：启动时保持托盘常驻，不弹出主窗口、不抢占焦点");
        } else {
            ShowMainWindow();
        }
    }

    if (showEvent_) {
        listener_ = std::thread([this] {
            while (!exiting_.load()) {
                DWORD r = WaitForSingleObject(showEvent_, 200);
                if (exiting_.load()) break;
                if (r == WAIT_OBJECT_0 && window_) {
                    HWND h = window_->Hwnd();
                    if (h) PostMessageW(h, WM_APP + 3, 0, 0);
                }
            }
        });
    }
}

TrayApp::~TrayApp()
{
    exiting_.store(true);
    if (listener_.joinable()) {
        if (showEvent_) SetEvent(showEvent_);
        listener_.join();
    }
    if (!smoke_) {
        if (window_ && window_->Hwnd() && hotkeyRegistered_) {
            UnregisterHotKey(window_->Hwnd(), kHotkeyId);
            hotkeyRegistered_ = false;
        }
        RemoveTrayIcon();
    }
    for (auto& ic : icons_) {
        if (ic) {
            DestroyIcon(ic);
            ic = nullptr;
        }
    }
    delete window_;
    window_ = nullptr;
}

HICON TrayApp::MakeStateIcon(int state)
{
    EnsureGdiplus();
    HICON base = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    if (!base) {
        COLORREF fallback = RGB(107, 114, 128);
        if (state == AutoPickupController::Running) fallback = RGB(15, 123, 15);
        else if (state == AutoPickupController::Paused) fallback = RGB(157, 93, 0);
        return CreateLetterIconGdiplus(fallback, L'E', 32, 16.0f);
    }
    const int size = 32;
    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!color || !bits) {
        DestroyIcon(base);
        return nullptr;
    }
    {
        Gdiplus::Bitmap canvas(size, size, size * 4, PixelFormat32bppARGB, (BYTE*)bits);
        Gdiplus::Graphics g(&canvas);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        Gdiplus::Bitmap* src = Gdiplus::Bitmap::FromHICON(base);
        if (src) {
            g.DrawImage(src, 0, 0, size, size);
            delete src;
        }
        Gdiplus::Color dot(255, 107, 114, 128);
        if (state == AutoPickupController::Running) dot = Gdiplus::Color(255, 15, 157, 15);
        else if (state == AutoPickupController::Paused) dot = Gdiplus::Color(255, 230, 150, 0);
        Gdiplus::SolidBrush ring(Gdiplus::Color(255, 255, 255, 255));
        g.FillEllipse(&ring, 16.0f, 16.0f, 15.0f, 15.0f);
        Gdiplus::SolidBrush db(dot);
        g.FillEllipse(&db, 18.0f, 18.0f, 11.0f, 11.0f);
    }
    DestroyIcon(base);
    HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
    ICONINFO ii;
    ZeroMemory(&ii, sizeof(ii));
    ii.fIcon = TRUE;
    ii.hbmColor = color;
    ii.hbmMask = mask;
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(color);
    DeleteObject(mask);
    return icon;
}

void TrayApp::EnsureTrayIcon()
{
    if (smoke_ || !window_ || !window_->Hwnd()) return;
    ZeroMemory(&nid_, sizeof(nid_));
    nid_.cbSize = sizeof(nid_);
    nid_.hWnd = window_->Hwnd();
    nid_.uID = 1;
    nid_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid_.uCallbackMessage = WM_TRAY;
    for (int i = 0; i < 3; i++)
        if (!icons_[i]) icons_[i] = MakeStateIcon(i);
    int iconState = lastVisualState_ >= 0 && lastVisualState_ < 3 ? lastVisualState_ : AutoPickupController::Stopped;
    nid_.hIcon = icons_[iconState];
    CopyText(nid_.szTip, 128, lastTooltip_.empty() ? std::wstring(kTrayTitle) : lastTooltip_);
    if (Shell_NotifyIconW(NIM_ADD, &nid_)) trayAdded_ = true;
}

void TrayApp::RemoveTrayIcon()
{
    if (trayAdded_ && nid_.hWnd) {
        Shell_NotifyIconW(NIM_DELETE, &nid_);
        trayAdded_ = false;
    }
}

void TrayApp::UpdateVisual(AutoPickupController::RunState s)
{
    if ((int)s == lastVisualState_) return;
    lastVisualState_ = (int)s;
    if (smoke_) return;
    if (!icons_[0]) {
        for (int i = 0; i < 3; i++) icons_[i] = MakeStateIcon(i);
    }
    if (!trayAdded_) {
        EnsureTrayIcon();
        return;
    }
    nid_.uFlags = NIF_ICON | NIF_TIP;
    nid_.hIcon = icons_[(int)s];
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void TrayApp::UpdateTooltip(AutoPickupController::RunState s, int rounds, const std::wstring& reason)
{
    std::wstring text;
    std::wstring hk = Utf8ToWide(effectiveHotkey_);
    if (s == AutoPickupController::Running) {
        text = Format(L"终末地集成工业辅助系统：运行中 · 第 %d 轮", rounds);
    } else if (s == AutoPickupController::Paused) {
        text = L"终末地集成工业辅助系统：已暂停 — " + reason;
    } else {
        text = L"终末地集成工业辅助系统：已停止";
        if (!hk.empty()) text += L"（" + hk + L" 开启）";
    }
    if (text.size() > 60) text = text.substr(0, 57) + L"...";
    if (text == lastTooltip_) return;
    lastTooltip_ = text;
    if (smoke_ || !trayAdded_) return;
    nid_.uFlags = NIF_TIP;
    CopyText(nid_.szTip, 128, text);
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void TrayApp::ShowBalloon(const std::wstring& text, DWORD infoFlags)
{
    if (smoke_ || !trayAdded_) return;
    /* 游戏或全屏窗口在前台时绝不弹气泡，避免顶掉直播弹幕层/抢焦点；只记录日志。 */
    if (Native::IsGameOrFullscreenForeground()) {
        Logger::Info(L"游戏/全屏窗口在前台，已跳过托盘气泡通知：" + text);
        return;
    }
    nid_.uFlags = NIF_INFO;
    nid_.dwInfoFlags = infoFlags;
    std::wstring title = std::wstring(kTrayTitle) + (ctrl_.DryRun() ? L"（演练模式）" : L"");
    CopyText(nid_.szInfoTitle, 64, title);
    CopyText(nid_.szInfo, 256, text);
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void TrayApp::Notify(const std::wstring& text)
{
    if (!ctrl_.CurrentConfig().notify) return;
    ShowBalloon(text, NIIF_INFO);
}

void TrayApp::NotifyMinimizedToTray()
{
    if (!ctrl_.CurrentConfig().notify) return;
    std::wstring hk = Utf8ToWide(effectiveHotkey_);
    ShowBalloon(L"已最小化到托盘，按 " + (hk.empty() ? std::wstring(L"快捷键") : hk) +
                    L" 可随时开关自动拾取；右键托盘图标可退出",
                NIIF_INFO);
}

void TrayApp::ApplyHotkey(const Config& cfg, bool announce)
{
    if (window_ && window_->Hwnd() && hotkeyRegistered_) {
        UnregisterHotKey(window_->Hwnd(), kHotkeyId);
    }
    hotkeyRegistered_ = false;
    effectiveHotkey_.clear();
    if (smoke_) return;
    if (Program::CliNoHotkey) {
        Logger::Info(L"命令行 --no-hotkey：不注册全局快捷键");
        if (window_) window_->SyncHotkey("", "NONE");
        return;
    }
    std::string configured = Hotkeys::UpperAsciiStr(WideToUtf8(TrimWs(Utf8ToWide(cfg.hotkey))));
    if (configured.empty()) configured = "F9";
    if (configured == "NONE") {
        Logger::Info(L"配置 Hotkey=NONE，不注册全局快捷键");
        if (window_) window_->SyncHotkey("", "NONE");
        if (announce) ShowBalloon(L"已关闭全局快捷键，请用主界面按钮或托盘菜单开关", NIIF_INFO);
        return;
    }
    std::string candidates[4] = {configured, "F10", "F8", "F7"};
    std::string registered;
    HWND h = window_ ? window_->Hwnd() : nullptr;
    if (h) {
        for (const auto& name : candidates) {
            int vk = Hotkeys::VirtualKey(name);
            if (vk == 0) continue;
            if (RegisterHotKey(h, kHotkeyId, Native::kModNoRepeat, (UINT)vk)) {
                registered = name;
                break;
            }
        }
    }
    if (!registered.empty()) {
        effectiveHotkey_ = registered;
        hotkeyRegistered_ = true;
        Logger::Info(L"已注册全局快捷键 " + Utf8ToWide(registered));
        if (registered != configured) {
            std::wstring msg = L"快捷键 " + Utf8ToWide(configured) + L" 被占用，已自动回退为 " + Utf8ToWide(registered);
            Logger::Warn(msg);
            if (announce) ShowBalloon(msg, NIIF_WARNING);
        }
    } else {
        std::wstring msg = L"全局快捷键注册失败，请用主界面按钮、托盘菜单或双击托盘图标切换";
        Logger::Warn(msg);
        ShowBalloon(msg, NIIF_WARNING);
    }
    if (window_) window_->SyncHotkey(effectiveHotkey_, configured);
}

void TrayApp::OnHotkeyPressed()
{
    Config cfg = ctrl_.CurrentConfig();
    HWND own = window_ ? window_->Hwnd() : nullptr;
    if (cfg.hotkeyGameOnly && !Native::IsGameOrWindowForeground(own)) {
        std::wstring hk = Utf8ToWide(effectiveHotkey_);
        Logger::Info(L"前台不是终末地或本程序，已忽略快捷键" + (hk.empty() ? std::wstring() : L" " + hk));
        return;
    }
    ctrl_.Toggle();
    OnStateTick();
}

void TrayApp::OnStateTick()
{
    AutoPickupController::RunState s = ctrl_.State();
    int seq = ctrl_.StateSeq();
    int rounds = ctrl_.Rounds();
    std::wstring reason = ctrl_.PauseReason();
    double elapsed = ctrl_.ElapsedSeconds();
    Config cfg = ctrl_.CurrentConfig();

    if (lastVisualState_ != (int)s) UpdateVisual(s);
    UpdateTooltip(s, rounds, reason);
    if (window_) window_->SyncState(s, rounds, reason, elapsed);

    if (seq != lastSeq_) {
        lastSeq_ = seq;
        if (s != lastState_) {
            /* 只有用户主动开始/停止才提示音与气泡；因切到直播弹幕等窗口而触发的自动暂停/恢复保持静默。 */
            bool userStart = (s == AutoPickupController::Running && lastState_ == AutoPickupController::Stopped);
            bool userStop = (s == AutoPickupController::Stopped && lastState_ != AutoPickupController::Stopped);
            if (userStart) {
                Cues::Play(CueKind::Start, cfg.sound, cfg.soundVolume);
                if (cfg.notify) {
                    std::wstring hk = Utf8ToWide(effectiveHotkey_);
                    ShowBalloon(L"自动拾取已开启" + (hk.empty() ? std::wstring() : L"（按 " + hk + L" 停止）"), NIIF_INFO);
                }
            } else if (userStop) {
                Cues::Play(CueKind::Stop, cfg.sound, cfg.soundVolume);
                if (cfg.notify) ShowBalloon(Format(L"自动拾取已停止，共完成 %d 轮", rounds), NIIF_INFO);
            }
        }
        lastState_ = s;
    }

    /* 内存回退：非运行状态且状态稳定满 3 秒后，按设定间隔回收工作集 */
    if (cfg.memoryTrim && s != AutoPickupController::Running) {
        auto now = std::chrono::steady_clock::now();
        int trimSec = cfg.trimIntervalSec < 5 ? 5 : (cfg.trimIntervalSec > 600 ? 600 : cfg.trimIntervalSec);
        auto sinceTrim = std::chrono::duration_cast<std::chrono::seconds>(now - lastTrim_).count();
        auto sinceState = std::chrono::duration_cast<std::chrono::seconds>(now - ctrl_.StateSince()).count();
        if (sinceTrim >= trimSec && sinceState >= 3) {
            lastTrim_ = now;
            Native::TrimWorkingSet();
        }
    }

    bool startup = Startup::IsEnabled();
    if (window_) window_->SyncSettings(cfg, startup);
}

void TrayApp::ToggleFromUi()
{
    ctrl_.Toggle();
    OnStateTick();
}

void TrayApp::SetHotkeyFromUi(const std::string& hotkey)
{
    std::string target = Hotkeys::UpperAsciiStr(WideToUtf8(TrimWs(Utf8ToWide(hotkey))));
    if (target.empty()) target = "NONE";
    UpdateSettingsFromUi([target](Config& c) { c.hotkey = target; });
}

void TrayApp::SetPickupKeyFromUi(const std::string& key)
{
    std::string target = Hotkeys::KeyDisplayName(key);
    if (Hotkeys::UpperAsciiStr(ctrl_.CurrentConfig().pickupKey) == target) return;
    UpdateSettingsFromUi([target](Config& c) { c.pickupKey = target; });
}

void TrayApp::SetTimingFromUi(int holdMs, int intervalMs)
{
    Config current = ctrl_.CurrentConfig();
    if (current.holdMs == holdMs && current.intervalMs == intervalMs) return;
    UpdateSettingsFromUi([holdMs, intervalMs](Config& c) {
        c.holdMs = holdMs;
        c.intervalMs = intervalMs;
    });
}

void TrayApp::UpdateSettingsFromUi(const std::function<void(Config&)>& change)
{
    if (!change) return;
    Config next = ctrl_.CurrentConfig();
    change(next);
    ApplySettings(next);
}

void TrayApp::ApplyAndSave(const Config& next)
{
    ctrl_.ApplyConfig(next);
    std::wstring path = ctrl_.CurrentConfigPath();
    if (!path.empty()) {
        if (SaveConfig(next, path)) {
            Logger::Info(Format(L"配置已更新：长按 %d 毫秒，间隔 %d 毫秒，拾取键 %s，快捷键 %s，连按 %d 下，OCR关键词「%s」，模块[拾取 %s/采集 %s/宝箱 %s/跳过剧情 %s]",
                                next.holdMs, next.intervalMs, Utf8ToWide(next.pickupKey).c_str(), Utf8ToWide(next.hotkey).c_str(),
                                next.pressCount, Utf8ToWide(next.ocrKeywords).c_str(),
                                next.autoPickup ? L"开" : L"关", next.autoCollect ? L"开" : L"关",
                                next.autoChest ? L"开" : L"关", next.autoSkipStory ? L"开" : L"关"));
        } else {
            Logger::Warn(L"保存配置失败：" + path);
            ShowBalloon(L"保存配置失败：" + path, NIIF_WARNING);
        }
    }
}

void TrayApp::ApplySettings(const Config& next)
{
    Config current = ctrl_.CurrentConfig();
    bool hotkeyChanged = Hotkeys::UpperAsciiStr(current.hotkey) != Hotkeys::UpperAsciiStr(next.hotkey);
    bool desiredDryRun = Program::CliDryRun || next.dryRun;
    bool dryRunChanged = desiredDryRun != ctrl_.DryRun();
    if (dryRunChanged) ctrl_.StopAndWait();
    ApplyAndSave(next);
    if (dryRunChanged) {
        ctrl_.SetDryRun(desiredDryRun);
        Logger::Info(std::wstring(L"演练模式：") + (desiredDryRun ? L"开启（只识别窗口和前台，不发送任何按键）" : L"关闭（恢复正常发送按键）") +
                     (Program::CliDryRun ? L" [命令行 --dry-run 强制]" : L""));
        Notify(desiredDryRun ? L"演练模式已开启：只识别窗口，不发送按键" : L"演练模式已关闭：恢复正常发送按键");
    }
    if (hotkeyChanged) ApplyHotkey(next, true);
    if (window_) {
        window_->SyncHotkey(effectiveHotkey_, next.hotkey);
        window_->SyncConfig(next);
        window_->SyncSettings(next, Startup::IsEnabled());
    }
    if (ctrl_.State() != AutoPickupController::Stopped) OnStateTick();
}

bool TrayApp::SetStartupFromUi(bool enable)
{
    bool ok = enable ? Startup::Enable() : Startup::Disable();
    if (ok) {
        Logger::Info(enable ? (L"已开启开机自启：" + ExePath()) : std::wstring(L"已关闭开机自启"));
    } else {
        Logger::Warn(L"切换开机自启失败");
        ShowBalloon(L"切换开机自启失败", NIIF_WARNING);
    }
    bool actual = Startup::IsEnabled();
    if (window_) window_->SyncSettings(ctrl_.CurrentConfig(), actual);
    return actual;
}

void TrayApp::TestSoundFromUi()
{
    Cues::Play(CueKind::Start, true, ctrl_.CurrentConfig().soundVolume);
}

void TrayApp::ClearLogFile()
{
    std::wstring path = Logger::Path();
    if (FileExistsUi(path)) DeleteFileW(path.c_str());
    Logger::Info(L"日志已清空");
    Notify(L"日志已清空");
    if (window_) window_->SyncLog();
}

void TrayApp::OpenConfigFile()
{
    std::wstring path = ctrl_.CurrentConfigPath();
    if (!path.empty() && !FileExistsUi(path)) {
        SaveConfig(ctrl_.CurrentConfig(), path);
    }
    std::wstring params = L"\"" + path + L"\"";
    ShellExecuteW(nullptr, L"open", L"notepad.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
}

void TrayApp::OpenLogFile()
{
    std::wstring path = Logger::Path();
    if (!FileExistsUi(path)) Logger::Info(L"打开日志（尚无日志内容）");
    std::wstring params = L"\"" + path + L"\"";
    ShellExecuteW(nullptr, L"open", L"notepad.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
}

void TrayApp::OpenLogDirectory()
{
    std::wstring dir = Logger::Dir();
    CreateDirectoryW(dir.c_str(), nullptr);
    ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void TrayApp::ShowMainWindow()
{
    if (exiting_.load() || !window_) return;
    window_->ShowAndActivate();
}

/* 重复启动本程序时：游戏/全屏在前台则保持安静，不抢焦点也不覆盖弹幕层。 */
void TrayApp::OnSecondInstanceLaunch()
{
    if (exiting_.load() || !window_) return;
    if (Native::IsGameOrFullscreenForeground()) {
        Logger::Info(L"检测到游戏/全屏窗口在前台，已忽略重复启动的弹窗请求");
        return;
    }
    ShowMainWindow();
}

void TrayApp::ShowLogWindow()
{
    if (exiting_.load() || !window_) return;
    window_->ShowLogPage();
}

void TrayApp::OnTrayMessage(LPARAM lparam)
{
    UINT msg = (UINT)lparam;
    if (msg == WM_LBUTTONDBLCLK) {
        ShowMainWindow();
    } else if (msg == WM_RBUTTONUP || msg == WM_CONTEXTMENU) {
        ShowTrayMenu();
    }
}

void TrayApp::ShowTrayMenu()
{
    if (!window_ || !window_->Hwnd()) return;
    AutoPickupController::RunState s = ctrl_.State();
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, 1001, TrText(L"打开主界面").c_str());
    std::wstring hk = Utf8ToWide(effectiveHotkey_);
    std::wstring suffix = hk.empty() ? L"" : L"（" + hk + L"）";
    std::wstring toggle = (s == AutoPickupController::Stopped ? L"开始自动拾取" : L"停止自动拾取") + suffix;
    AppendMenuW(menu, MF_STRING, 1002, toggle.c_str());
    std::wstring status = L"状态：" + StatusText(s, ctrl_.Rounds(), ctrl_.PauseReason());
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 1003, status.c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (Startup::IsEnabled() ? MF_CHECKED : 0), 1004, TrText(L"开机自动启动").c_str());
    AppendMenuW(menu, MF_STRING, 1005, TrText(L"打开配置文件").c_str());
    AppendMenuW(menu, MF_STRING, 1006, TrText(L"重新加载配置").c_str());
    AppendMenuW(menu, MF_STRING, 1007, TrText(L"打开日志").c_str());
    AppendMenuW(menu, MF_STRING, 1008, TrText(L"查看运行日志").c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 1009, TrText(L"退出").c_str());

    HWND hwnd = window_->Hwnd();
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    int cmd = (int)TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (cmd) OnTrayMenuCommand(cmd);
}

void TrayApp::OnTrayMenuCommand(int cmd)
{
    switch (cmd) {
    case 1001: ShowMainWindow(); break;
    case 1002:
        ctrl_.Toggle();
        OnStateTick();
        break;
    case 1004: SetStartupFromUi(!Startup::IsEnabled()); break;
    case 1005: OpenConfigFile(); break;
    case 1006: ReloadConfig(true); break;
    case 1007: OpenLogFile(); break;
    case 1008: ShowLogWindow(); break;
    case 1009: ExitApp(); break;
    default: break;
    }
}

void TrayApp::ReloadConfig(bool announce)
{
    Config cfg = LoadConfig();
    bool desiredDryRun = Program::CliDryRun || cfg.dryRun;
    if (desiredDryRun != ctrl_.DryRun()) {
        ctrl_.StopAndWait();
        ctrl_.SetDryRun(desiredDryRun);
        Logger::Info(std::wstring(L"演练模式：") + (desiredDryRun ? L"开启" : L"关闭") + (Program::CliDryRun ? L" [命令行 --dry-run 强制]" : L""));
    }
    ctrl_.ApplyConfig(cfg);
    ApplyHotkey(cfg, announce);
    if (window_) {
        window_->SyncConfig(cfg);
        window_->SyncSettings(cfg, Startup::IsEnabled());
        window_->SyncHotkey(effectiveHotkey_, cfg.hotkey);
        window_->SyncLog();
    }
    if (announce) {
        ShowBalloon(Format(L"配置已重新加载：长按 %d 毫秒，间隔 %d 毫秒%s", cfg.holdMs, cfg.intervalMs,
                           effectiveHotkey_.empty() ? L"" : (L"，快捷键 " + Utf8ToWide(effectiveHotkey_)).c_str()),
                    NIIF_INFO);
    }
    if (ctrl_.State() != AutoPickupController::Stopped) OnStateTick();
}

void TrayApp::OnWindowDestroyed()
{
    window_ = nullptr;
}

void TrayApp::RequestQuitFromTray() { ExitApp(); }

void TrayApp::ExitApp()
{
    if (exiting_.exchange(true)) return;
    Logger::Info(L"收到退出请求");
    ctrl_.StopAndWait();
    if (window_ && window_->Hwnd() && hotkeyRegistered_) {
        UnregisterHotKey(window_->Hwnd(), kHotkeyId);
        hotkeyRegistered_ = false;
    }
    RemoveTrayIcon();
    if (listener_.joinable() && listener_.get_id() != std::this_thread::get_id()) {
        if (showEvent_) SetEvent(showEvent_);
        listener_.join();
    }
    if (window_) window_->DestroyForExit();
    PostQuitMessage(0);
}

/* ------------------------------------------------------------------ */
/* 自检：不显示窗口的主界面构建冒烟                                      */
/* ------------------------------------------------------------------ */

bool RunUiSmokeTest(std::wstring* detail)
{
    bool ok = false;
    std::wstring info;
    try {
        Config cfg = Config::Defaults();
        cfg.dryRun = true;
        cfg.loadedFrom.clear();
        AutoPickupController ctl(cfg, true);
        TrayApp app(ctl, GetModuleHandleW(nullptr), cfg, /*smoke=*/true, nullptr);
        MainWindow* w = app.Window();
        if (w && w->Hwnd()) {
            w->SyncLog();
            w->SyncConfig(cfg);
            w->SyncSettings(cfg, false);
            w->SyncState(AutoPickupController::Running, 3, L"", 12.5);
            w->SyncState(AutoPickupController::Paused, 3, L"自检暂停原因", 65.0);
            w->SyncState(AutoPickupController::Stopped, 3, L"", 65.0);
            w->SyncHotkey("F9", "F9");
            std::wstring title = w->Title();
            info = Format(L"title=%s visible=%d", title.c_str(), IsWindowVisible(w->Hwnd()) ? 1 : 0);
            ok = title.find(Program::Version) != std::wstring::npos && !IsWindowVisible(w->Hwnd());
            LogWindow lw(&app, GetModuleHandleW(nullptr), w->Hwnd());
            bool lwOk = lw.Hwnd() && !IsWindowVisible(lw.Hwnd());
            if (lwOk) {
                lw.SyncLog();
                lw.DestroyNow();
                lwOk = (lw.Hwnd() == nullptr);
            }
            info += Format(L" log=%s", lwOk ? L"ok" : L"fail");
            ok = ok && lwOk;
        } else {
            info = L"window=null";
        }
    } catch (...) {
        info = L"exception";
    }
    /* 清掉窗口销毁时 PostQuitMessage 留在队列里的 WM_QUIT（自检不进入消息循环） */
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
    }
    if (detail) *detail = info;
    return ok;
}