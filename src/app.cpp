/*
 * 终末地集成工业辅助系统 BETA 3.0.0 —— C++ 中间层（程序逻辑实现）
 * 作者：大卫在塔卫二养鳄鱼
 * 该软件为开源项目
 *
 * 本文件实现：日志、配置读写、快捷键/开机自启、提示音播放、Win32 只读窗口探测、
 * 自动拾取控制器（多线程状态机）、命令行自检。界面与托盘在 ui.cpp。
 */
#include "app.h"
#include "ui.h"
#include "ocr_winrt.h"
#include "items_data.h"

#include <mmsystem.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <deque>
#include <fstream>
#include <memory>

namespace Program {
const wchar_t* const Version = L"BETA 3.0.0";
const wchar_t* const Author = L"大卫在塔卫二养鳄鱼";
const wchar_t* const RepoOwner = L"Endfield AutoCore System (ELACS)";
bool CliDryRun = false;
bool CliNoHotkey = false;
FILE* LogFile = nullptr;
}  // namespace Program

/* ------------------------------------------------------------------ */
/* 字符串 / 路径工具                                                    */
/* ------------------------------------------------------------------ */

std::wstring Utf8ToWide(const std::string& s)
{
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::string WideToUtf8(const std::wstring& s)
{
    if (s.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n, nullptr, nullptr);
    return out;
}

std::wstring Format(const wchar_t* fmt, ...)
{
    wchar_t stackBuf[2048];
    va_list ap;
    va_start(ap, fmt);
    int n = _vsnwprintf(stackBuf, 2047, fmt, ap);
    va_end(ap);
    if (n < 0) {
        std::wstring big(4096, L'\0');
        va_start(ap, fmt);
        n = _vsnwprintf(&big[0], big.size() - 1, fmt, ap);
        va_end(ap);
        if (n < 0) return std::wstring();
        big.resize((size_t)n);
        return big;
    }
    stackBuf[n < 2047 ? n : 2047] = L'\0';
    return std::wstring(stackBuf);
}

std::wstring LowerAscii(std::wstring s)
{
    for (auto& ch : s)
        if (ch >= L'A' && ch <= L'Z') ch = (wchar_t)(ch - L'A' + L'a');
    return s;
}

std::wstring UpperAscii(std::wstring s)
{
    for (auto& ch : s)
        if (ch >= L'a' && ch <= L'z') ch = (wchar_t)(ch - L'a' + L'A');
    return s;
}

std::wstring TrimWs(const std::wstring& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n')) a++;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n')) b--;
    return s.substr(a, b - a);
}

std::wstring ExePath()
{
    std::wstring buf(1024, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, &buf[0], (DWORD)buf.size());
        if (n == 0) return std::wstring();
        if (n < buf.size() - 1) {
            buf.resize(n);
            return buf;
        }
        buf.resize(buf.size() * 2);
    }
}

std::wstring ExeDir()
{
    std::wstring p = ExePath();
    size_t pos = p.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return std::wstring();
    return p.substr(0, pos);
}

static bool ReadWholeFile(const std::wstring& path, std::string& out)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > 16 * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize((size_t)sz.QuadPart);
    size_t got = 0;
    while (got < out.size()) {
        DWORD n = 0;
        if (!ReadFile(h, &out[got], (DWORD)std::min<size_t>(out.size() - got, 1u << 20), &n, nullptr) || n == 0) break;
        got += n;
    }
    CloseHandle(h);
    out.resize(got);
    return true;
}

static bool WriteWholeFile(const std::wstring& path, const void* data, size_t len)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const unsigned char* p = (const unsigned char*)data;
    size_t sent = 0;
    bool ok = true;
    while (sent < len) {
        DWORD n = 0;
        if (!WriteFile(h, p + sent, (DWORD)std::min<size_t>(len - sent, 1u << 20), &n, nullptr) || n == 0) {
            ok = false;
            break;
        }
        sent += n;
    }
    CloseHandle(h);
    return ok;
}

static bool FileExistsW(const std::wstring& path)
{
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* ------------------------------------------------------------------ */
/* 日志                                                                */
/* ------------------------------------------------------------------ */

namespace Logger {
namespace {
std::once_flag g_once;
std::mutex g_mutex;
std::wstring g_dir;
std::wstring g_path;
bool g_ready = false;

void InitImpl()
{
    /* 便携模式：所有运行日志只写在解压后的程序文件夹内（exe 同目录 logs\） */
    std::wstring exeDir = ExeDir();
    std::wstring dir = exeDir.empty() ? L"logs" : exeDir + L"\\logs";
    CreateDirectoryW(dir.c_str(), nullptr);
    g_dir = dir;
    g_path = dir + L"\\auto-pickup.log";
    g_ready = true;
    /* 日志超过 1MB 轮转一次 */
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExW(g_path.c_str(), GetFileExInfoStandard, &fad)) {
        LARGE_INTEGER sz;
        sz.LowPart = fad.nFileSizeLow;
        sz.HighPart = (LONG)fad.nFileSizeHigh;
        if (sz.QuadPart > 1024 * 1024) {
            std::wstring old = g_path + L".old";
            MoveFileExW(g_path.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
    }
}

void WriteLevel(const wchar_t* level, const std::wstring& message)
{
    std::call_once(g_once, InitImpl);
    SYSTEMTIME st;
    GetLocalTime(&st);
    std::wstring line = Format(L"%04d-%02d-%02d %02d:%02d:%02d.%03d %s %s\r\n", st.wYear, st.wMonth, st.wDay, st.wHour,
                               st.wMinute, st.wSecond, st.wMilliseconds, level, message.c_str());
    std::string utf8 = WideToUtf8(line);
    std::lock_guard<std::mutex> lk(g_mutex);
    if (!g_ready) return;
    HANDLE h = CreateFileW(g_path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(h, utf8.data(), (DWORD)utf8.size(), &written, nullptr);
        CloseHandle(h);
    }
    if (Program::LogFile) {
        fputws(line.c_str(), Program::LogFile);
        fflush(Program::LogFile);
    }
}
}  // namespace

void Init() { std::call_once(g_once, InitImpl); }
const std::wstring& Dir()
{
    Init();
    return g_dir;
}
const std::wstring& Path()
{
    Init();
    return g_path;
}
void Info(const std::wstring& msg) { WriteLevel(L"INFO ", msg); }
void Warn(const std::wstring& msg) { WriteLevel(L"WARN ", msg); }
void Error(const std::wstring& msg) { WriteLevel(L"ERROR", msg); }

std::vector<std::wstring> ReadTail(int maxLines)
{
    std::vector<std::wstring> result;
    if (maxLines <= 0) return result;
    std::string bytes;
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        Init();
        if (!ReadWholeFile(g_path, bytes)) return result;
    }
    std::deque<std::wstring> lines;
    size_t start = 0;
    if (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF && (unsigned char)bytes[1] == 0xBB && (unsigned char)bytes[2] == 0xBF)
        start = 3;
    while (start <= bytes.size()) {
        size_t nl = bytes.find('\n', start);
        size_t end = (nl == std::string::npos) ? bytes.size() : nl;
        size_t e = end;
        if (e > start && bytes[e - 1] == '\r') e--;
        std::string line = bytes.substr(start, e - start);
        if (!(nl == std::string::npos && line.empty())) {
            lines.push_back(Utf8ToWide(line));
            while ((int)lines.size() > maxLines) lines.pop_front();
        }
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    result.assign(lines.begin(), lines.end());
    return result;
}
}  // namespace Logger

/* ------------------------------------------------------------------ */
/* 配置                                                                */
/* ------------------------------------------------------------------ */

void Config::ToC(ApConfigC* c) const
{
    ap_config_defaults(c);
    c->holdMs = holdMs;
    c->intervalMs = intervalMs;
    strncpy(c->pickupKey, pickupKey.c_str(), sizeof(c->pickupKey) - 1);
    c->pickupKey[sizeof(c->pickupKey) - 1] = '\0';
    strncpy(c->hotkey, hotkey.c_str(), sizeof(c->hotkey) - 1);
    c->hotkey[sizeof(c->hotkey) - 1] = '\0';
    c->autoStart = autoStart ? 1 : 0;
    c->escBeforeStart = escBeforeStart ? 1 : 0;
    c->sound = sound ? 1 : 0;
    c->soundVolume = soundVolume;
    c->hotkeyGameOnly = hotkeyGameOnly ? 1 : 0;
    c->startMinimized = startMinimized ? 1 : 0;
    c->notify = notify ? 1 : 0;
    c->memoryTrim = memoryTrim ? 1 : 0;
    c->trimIntervalSec = trimIntervalSec;
    c->exitOnClose = exitOnClose ? 1 : 0;
    c->maxRounds = maxRounds;
    c->preventSleep = preventSleep ? 1 : 0;
    c->autoPickup = autoPickup ? 1 : 0;
    c->autoCollect = autoCollect ? 1 : 0;
    c->autoChest = autoChest ? 1 : 0;
    c->autoSkipStory = autoSkipStory ? 1 : 0;
    strncpy(c->ocrKeywords, ocrKeywords.c_str(), sizeof(c->ocrKeywords) - 1);
    c->ocrKeywords[sizeof(c->ocrKeywords) - 1] = '\0';
    strncpy(c->itemMask, itemMask.c_str(), sizeof(c->itemMask) - 1);
    c->itemMask[sizeof(c->itemMask) - 1] = '\0';
    c->exploreGather = exploreGather ? 1 : 0;
    c->exploreOpen = exploreOpen ? 1 : 0;
    c->exploreTouch = exploreTouch ? 1 : 0;
    c->exploreView = exploreView ? 1 : 0;
    c->exploreCollect = exploreCollect ? 1 : 0;
    c->pressCount = pressCount;
    c->devMode = devMode ? 1 : 0;
    c->dryRun = dryRun ? 1 : 0;
    strncpy(c->theme, theme.c_str(), sizeof(c->theme) - 1);
    c->theme[sizeof(c->theme) - 1] = '\0';
    strncpy(c->language, language.c_str(), sizeof(c->language) - 1);
    c->language[sizeof(c->language) - 1] = '\0';
}

Config Config::FromC(const ApConfigC& c)
{
    Config cfg;
    cfg.holdMs = c.holdMs;
    cfg.intervalMs = c.intervalMs;
    cfg.pickupKey = c.pickupKey;
    cfg.hotkey = c.hotkey;
    cfg.autoStart = c.autoStart != 0;
    cfg.escBeforeStart = c.escBeforeStart != 0;
    cfg.sound = c.sound != 0;
    cfg.soundVolume = c.soundVolume;
    cfg.hotkeyGameOnly = c.hotkeyGameOnly != 0;
    cfg.startMinimized = c.startMinimized != 0;
    cfg.notify = c.notify != 0;
    cfg.memoryTrim = c.memoryTrim != 0;
    cfg.trimIntervalSec = c.trimIntervalSec;
    cfg.exitOnClose = c.exitOnClose != 0;
    cfg.maxRounds = c.maxRounds;
    cfg.preventSleep = c.preventSleep != 0;
    cfg.autoPickup = c.autoPickup != 0;
    cfg.autoCollect = c.autoCollect != 0;
    cfg.autoChest = c.autoChest != 0;
    cfg.autoSkipStory = c.autoSkipStory != 0;
    cfg.ocrKeywords = c.ocrKeywords;
    cfg.itemMask = c.itemMask[0] ? c.itemMask : "7fffffffffffffffffffffffffffffff";
    cfg.exploreGather = c.exploreGather != 0;
    cfg.exploreOpen = c.exploreOpen != 0;
    cfg.exploreTouch = c.exploreTouch != 0;
    cfg.exploreView = c.exploreView != 0;
    cfg.exploreCollect = c.exploreCollect != 0;
    cfg.pressCount = c.pressCount;
    cfg.devMode = true; /* 3.0.0：开发者选项常驻设置页 */
    cfg.dryRun = c.dryRun != 0;
    cfg.theme = (c.theme[0] ? c.theme : "light");
    cfg.language = (c.language[0] ? c.language : "zh-CN");
    return cfg;
}

std::wstring PickConfigPath()
{
    /* 便携模式：配置固定放在 exe 同目录，不写入 AppData / 临时目录 */
    std::wstring dir = ExeDir();
    if (!dir.empty()) return dir + L"\\AutoPickup.ini";
    return L"AutoPickup.ini";
}

static Config LoadConfigInternal(const std::wstring& explicitPath, bool hasExplicit, bool writeIfMissing)
{
    Config cfg = Config::Defaults();
    std::wstring path;
    try {
        path = hasExplicit ? explicitPath : PickConfigPath();
    } catch (...) {
        std::wstring dir = ExeDir();
        path = dir.empty() ? std::wstring(L"AutoPickup.ini") : dir + L"\\AutoPickup.ini";
    }
    cfg.loadedFrom = path;

    if (!FileExistsW(path)) {
        if (writeIfMissing || !hasExplicit) {
            if (SaveConfig(cfg, path)) Logger::Info(L"未找到配置文件，已生成默认配置：" + path);
        }
        // explicit + !writeIfMissing: 不写盘
        if (!hasExplicit && writeIfMissing) {
            Logger::Info(Format(L"配置（%s）：长按 %d 毫秒，间隔 %d 毫秒，拾取键 %s，快捷键 %s，启动即开始 %s，开始前 Esc %s，提示音 %s（音量 %d），仅前台响应快捷键 %s，启动最小化托盘 %s，气泡通知 %s，内存回退 %s（每 %d 秒），关闭即退出 %s，轮次上限 %d，阻止休眠 %s，模块[拾取 %s/采集 %s/宝箱 %s/跳过剧情 %s]，开发者模式 %s，演练模式 %s",
                                cfg.loadedFrom.c_str(), cfg.holdMs, cfg.intervalMs, Utf8ToWide(cfg.pickupKey).c_str(),
                                Utf8ToWide(cfg.hotkey).c_str(), cfg.autoStart ? L"是" : L"否", cfg.escBeforeStart ? L"是" : L"否",
                                cfg.sound ? L"开" : L"关", cfg.soundVolume, cfg.hotkeyGameOnly ? L"开" : L"关",
                                cfg.startMinimized ? L"是" : L"否", cfg.notify ? L"开" : L"关", cfg.memoryTrim ? L"开" : L"关",
                                cfg.trimIntervalSec, cfg.exitOnClose ? L"是" : L"否", cfg.maxRounds,
                                cfg.preventSleep ? L"开" : L"关", cfg.autoPickup ? L"开" : L"关", cfg.autoCollect ? L"开" : L"关",
                                cfg.autoChest ? L"开" : L"关", cfg.autoSkipStory ? L"开" : L"关", cfg.devMode ? L"开" : L"关", cfg.dryRun ? L"开" : L"关"));
        }
        return cfg;
    }

    std::string bytes;
    if (!ReadWholeFile(path, bytes)) {
        Logger::Warn(L"读取配置失败，使用默认配置：" + path);
        return cfg;
    }
    ApConfigC cc;
    char warn[1024];
    ap_config_parse(bytes.c_str(), &cc, warn, sizeof(warn));
    if (warn[0] != '\0') Logger::Warn(L"配置警告：" + Utf8ToWide(warn));
    cfg = Config::FromC(cc);
    cfg.loadedFrom = path;
    Logger::Info(Format(L"配置（%s）：长按 %d 毫秒，间隔 %d 毫秒，拾取键 %s，快捷键 %s，启动即开始 %s，开始前 Esc %s，提示音 %s（音量 %d），仅前台响应快捷键 %s，启动最小化托盘 %s，气泡通知 %s，内存回退 %s（每 %d 秒），关闭即退出 %s，轮次上限 %d，阻止休眠 %s，模块[拾取 %s/采集 %s/宝箱 %s/跳过剧情 %s]，开发者模式 %s，演练模式 %s",
                        cfg.loadedFrom.c_str(), cfg.holdMs, cfg.intervalMs, Utf8ToWide(cfg.pickupKey).c_str(),
                        Utf8ToWide(cfg.hotkey).c_str(), cfg.autoStart ? L"是" : L"否", cfg.escBeforeStart ? L"是" : L"否",
                        cfg.sound ? L"开" : L"关", cfg.soundVolume, cfg.hotkeyGameOnly ? L"开" : L"关",
                        cfg.startMinimized ? L"是" : L"否", cfg.notify ? L"开" : L"关", cfg.memoryTrim ? L"开" : L"关",
                        cfg.trimIntervalSec, cfg.exitOnClose ? L"是" : L"否", cfg.maxRounds,
                        cfg.preventSleep ? L"开" : L"关", cfg.autoPickup ? L"开" : L"关", cfg.autoCollect ? L"开" : L"关",
                        cfg.autoChest ? L"开" : L"关", cfg.autoSkipStory ? L"开" : L"关", cfg.devMode ? L"开" : L"关", cfg.dryRun ? L"开" : L"关"));
    return cfg;
}

Config LoadConfig() { return LoadConfigInternal(std::wstring(), false, true); }

Config LoadConfigExplicit(const std::wstring& path, bool writeIfMissing)
{
    return LoadConfigInternal(path, true, writeIfMissing);
}

bool SaveConfig(const Config& cfg, const std::wstring& path)
{
    if (path.empty()) return false;
    ApConfigC c;
    cfg.ToC(&c);
    char buf[8192];
    size_t len = 0;
    if (ap_config_serialize(&c, buf, sizeof(buf), &len) < 0) return false;
    std::string data;
    data.reserve(len + 3);
    data.push_back((char)0xEF);
    data.push_back((char)0xBB);
    data.push_back((char)0xBF);
    data.append(buf, len);
    return WriteWholeFile(path, data.data(), data.size());
}

/* ------------------------------------------------------------------ */
/* 快捷键 / 开机自启                                                     */
/* ------------------------------------------------------------------ */

namespace Hotkeys {
int VirtualKey(const std::string& name) { return (int)ap_hotkey_vk(name.c_str()); }
int KeyVirtualKey(const std::string& name) { return (int)ap_pickup_key_vk(name.c_str()); }
std::string KeyDisplayName(const std::string& name)
{
    char out[8];
    ap_pickup_key_normalize(name.c_str(), out, sizeof(out));
    return std::string(out);
}
std::string UpperAsciiStr(const std::string& s)
{
    std::string out = s;
    for (auto& c : out)
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    return out;
}
}  // namespace Hotkeys

namespace Startup {
static const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* kValueName = L"AutoPickupBeta300"; /* 与 1.0 / 2.0 的注册表值区分 */

bool IsEnabled()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
    wchar_t buf[2048];
    DWORD type = 0, cb = sizeof(buf);
    LONG r = RegQueryValueExW(key, kValueName, nullptr, &type, (LPBYTE)buf, &cb);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS || type != REG_SZ || cb < sizeof(wchar_t)) return false;
    buf[(cb / sizeof(wchar_t)) < 2048 ? (cb / sizeof(wchar_t)) : 2047] = L'\0';
    return buf[0] != L'\0';
}

bool Enable()
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) return false;
    std::wstring quoted = L"\"" + ExePath() + L"\"";
    LONG r = RegSetValueExW(key, kValueName, 0, REG_SZ, (const BYTE*)quoted.c_str(),
                            (DWORD)((quoted.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

bool Disable()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return false;
    LONG r = RegDeleteValueW(key, kValueName);
    RegCloseKey(key);
    return r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND;
}
}  // namespace Startup

/* ------------------------------------------------------------------ */
/* 提示音                                                              */
/* ------------------------------------------------------------------ */

namespace Cues {
namespace {
std::mutex g_mutex;
std::vector<unsigned char> g_buffer;
}

int BuildWav(CueKind kind, int volume, std::vector<unsigned char>& out)
{
    int cap = ap_cue_wav_expected_size((int)kind);
    if (cap <= 0) return 0;
    out.resize((size_t)cap);
    return ap_build_cue_wav((int)kind, volume, out.data(), cap);
}

void Play(CueKind kind, bool enabled, int volume)
{
    if (!enabled || volume <= 0) return;
    if (volume > 100) volume = 100;
    std::lock_guard<std::mutex> lk(g_mutex);
    int cap = ap_cue_wav_expected_size((int)kind);
    if (cap <= 0) return;
    g_buffer.resize((size_t)cap);
    int n = ap_build_cue_wav((int)kind, volume, g_buffer.data(), cap);
    if (n <= 0) return;
    PlaySoundW(nullptr, nullptr, 0);
    PlaySoundW((LPCWSTR)g_buffer.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}
}  // namespace Cues

/* ------------------------------------------------------------------ */
/* 原生 Win32 封装                                                      */
/* ------------------------------------------------------------------ */

namespace Native {
namespace {
std::wstring ClassOf(HWND hwnd)
{
    wchar_t buf[256] = {0};
    int n = GetClassNameW(hwnd, buf, 256);
    if (n < 0) n = 0;
    return std::wstring(buf, (size_t)n);
}
std::wstring TitleOf(HWND hwnd)
{
    wchar_t buf[512] = {0};
    int n = GetWindowTextW(hwnd, buf, 512);
    if (n < 0) n = 0;
    return std::wstring(buf, (size_t)n);
}
struct FindCtx {
    HWND desktop;
    HWND cloud;
};
BOOL CALLBACK EnumProc(HWND hwnd, LPARAM lp)
{
    FindCtx* ctx = (FindCtx*)lp;
    if (!IsWindowVisible(hwnd)) return TRUE;
    std::wstring cls = ClassOf(hwnd);
    if (cls == L"UnityWndClass") {
        if (TitleOf(hwnd) == L"Endfield") {
            ctx->desktop = hwnd;
            return FALSE;
        }
    } else if (cls == L"Chrome_WidgetWin_1" && ctx->cloud == nullptr) {
        std::wstring t = TitleOf(hwnd);
        if (t.find(L"云·终末地") != std::wstring::npos) ctx->cloud = hwnd;
    }
    return TRUE;
}
}  // namespace

bool KeyEvent(USHORT vk, bool keyUp)
{
    INPUT input;
    ZeroMemory(&input, sizeof(input));
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.wScan = (WORD)MapVirtualKeyW(vk, 0);
    input.ki.dwFlags = keyUp ? KEYEVENTF_KEYUP : 0;
    input.ki.time = 0;
    input.ki.dwExtraInfo = 0;
    SetLastError(0);
    return SendInput(1, &input, sizeof(INPUT)) == 1;
}

bool MatchesGameWindow(HWND hwnd)
{
    if (!hwnd || !IsWindow(hwnd)) return false;
    std::wstring cls = ClassOf(hwnd);
    if (cls == L"UnityWndClass") return TitleOf(hwnd) == L"Endfield";
    if (cls == L"Chrome_WidgetWin_1") {
        std::wstring t = TitleOf(hwnd);
        return t.find(L"云·终末地") != std::wstring::npos;
    }
    return false;
}

HWND FindGameWindow()
{
    FindCtx ctx{nullptr, nullptr};
    EnumWindows(EnumProc, (LPARAM)&ctx);
    return ctx.desktop ? ctx.desktop : ctx.cloud;
}

bool IsForeground(HWND hwnd)
{
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    if (fg == hwnd) return true;
    return GetAncestor(fg, GA_ROOT) == hwnd;
}

bool IsGameOrWindowForeground(HWND ownWindow)
{
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    HWND root = GetAncestor(fg, GA_ROOT);
    if (!root) root = fg;
    if (ownWindow && root == ownWindow) return true;
    return MatchesGameWindow(root);
}

/* 游戏窗口或任意全屏窗口位于前台：此状态下绝不抢焦点、不弹托盘气泡。 */
bool IsGameOrFullscreenForeground()
{
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    HWND root = GetAncestor(fg, GA_ROOT);
    if (!root) root = fg;
    if (MatchesGameWindow(root)) return true;
    wchar_t cls[64] = {0};
    GetClassNameW(root, cls, 64);
    if (lstrcmpiW(cls, L"Progman") == 0 || lstrcmpiW(cls, L"WorkerW") == 0 ||
        lstrcmpiW(cls, L"Shell_TrayWnd") == 0 || lstrcmpiW(cls, L"Shell_SecondaryTrayWnd") == 0)
        return false;
    RECT wr;
    if (!GetWindowRect(root, &wr)) return false;
    HMONITOR mon = MonitorFromWindow(root, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return false;
    const RECT& mr = mi.rcMonitor;
    return wr.left <= mr.left && wr.top <= mr.top && wr.right >= mr.right && wr.bottom >= mr.bottom;
}

WindowInfo DescribeGameWindow()
{
    WindowInfo info;
    HWND h = FindGameWindow();
    if (!h) return info;
    info.found = true;
    info.handle = h;
    info.title = TitleOf(h);
    info.className = ClassOf(h);
    info.foreground = IsForeground(h);
    RECT r;
    if (GetClientRect(h, &r)) {
        info.width = (std::max)(0L, r.right - r.left);
        info.height = (std::max)(0L, r.bottom - r.top);
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    info.processId = (int)pid;
    /* 注意：这里只读取窗口所属 PID，不再 OpenProcess / QueryFullProcessImageName。
     * 避免频繁跨进程访问游戏进程，降低安全软件与游戏反作弊（ACE）误报风险。 */
    return info;
}

void TrimWorkingSet()
{
    /* 内存回退：把空闲工作集还给系统；本程序没有 GC，原生内存池常驻很小。 */
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}
}  // namespace Native

/* ------------------------------------------------------------------ */
/* 自动拾取控制器                                                       */
/* ------------------------------------------------------------------ */

AutoPickupController::AutoPickupController(const Config& config, bool dryRun)
    : dryRun_(dryRun), config_(config)
{
    stateSince_ = std::chrono::steady_clock::now();
    runStart_ = stateSince_;
}

AutoPickupController::~AutoPickupController() { StopAndWait(); }

Config AutoPickupController::CurrentConfig() const
{
    std::lock_guard<std::mutex> lk(gate_);
    return config_;
}

std::wstring AutoPickupController::CurrentConfigPath() const
{
    std::lock_guard<std::mutex> lk(gate_);
    return config_.loadedFrom;
}

void AutoPickupController::ApplyConfig(const Config& config)
{
    std::lock_guard<std::mutex> lk(gate_);
    std::wstring keepPath = config.loadedFrom.empty() ? config_.loadedFrom : config.loadedFrom;
    config_ = config;
    config_.loadedFrom = keepPath;
}

std::wstring AutoPickupController::PauseReason() const
{
    std::lock_guard<std::mutex> lk(gate_);
    return pauseReason_;
}

double AutoPickupController::ElapsedSeconds() const
{
    std::lock_guard<std::mutex> lk(gate_);
    if (state_.load() == (int)Stopped) return lastDurationMs_ / 1000.0;
    auto now = std::chrono::steady_clock::now();
    auto d = std::chrono::duration_cast<std::chrono::milliseconds>(now - runStart_).count();
    if (d < 0) d = 0;
    return d / 1000.0;
}

std::chrono::steady_clock::time_point AutoPickupController::StateSince() const
{
    std::lock_guard<std::mutex> lk(gate_);
    return stateSince_;
}

void AutoPickupController::RecordDurationLocked()
{
    auto now = std::chrono::steady_clock::now();
    auto d = std::chrono::duration_cast<std::chrono::milliseconds>(now - runStart_).count();
    if (d < 0) d = 0;
    lastDurationMs_ = d;
}

void AutoPickupController::SignalStop()
{
    {
        std::lock_guard<std::mutex> lk(waitMutex_);
        stop_.store(true);
    }
    cv_.notify_all();
}

bool AutoPickupController::WaitInterruptible(int ms)
{
    std::unique_lock<std::mutex> lk(waitMutex_);
    cv_.wait_for(lk, std::chrono::milliseconds(ms), [this] { return stop_.load(); });
    return stop_.load();
}

void AutoPickupController::Toggle()
{
    if (State() == Stopped) Start();
    else Stop();
}

void AutoPickupController::Start()
{
    // 先等上一轮线程彻底收尾（含松开按键），避免新旧线程交叉按键
    if (worker_.joinable()) {
        if (worker_.get_id() == std::this_thread::get_id()) return;
        {
            std::lock_guard<std::mutex> lk(waitMutex_);
            stop_.store(true);
        }
        cv_.notify_all();
        worker_.join();
    }
    Config cfg;
    bool started = false;
    {
        std::lock_guard<std::mutex> lk(gate_);
        if (state_.load() != Stopped) return;
        {
            std::lock_guard<std::mutex> wl(waitMutex_);
            stop_.store(false);
        }
        rounds_.store(0);
        visionUs_.store(0);
        promptHits_.store(0);
        storySkips_.store(0);
        auto now = std::chrono::steady_clock::now();
        runStart_ = now;
        stateSince_ = now;
        lastDurationMs_ = 0;
        pauseReason_.clear();
        state_.store(Running);
        seq_.fetch_add(1);
        cfg = config_;
        worker_ = std::thread(&AutoPickupController::WorkerLoop, this);
        started = true;
    }
    if (started) {
        std::wstring keyName = Utf8ToWide(Hotkeys::KeyDisplayName(cfg.pickupKey));
        std::wstring mods;
        auto addMod = [&](bool on, const wchar_t* name) { if (on) { if (!mods.empty()) mods += L" / "; mods += name; } };
        addMod(cfg.autoPickup, L"自动拾取");
        addMod(cfg.autoCollect, L"自动采集");
        addMod(cfg.autoChest, L"开启宝箱");
        addMod(cfg.autoSkipStory, L"跳过剧情");
        {
            int itemSel = 0;
            for (int i = 0; i < kItemCount; ++i) if (ItemMaskGet(cfg.itemMask.c_str(), i)) itemSel++;
            int exploreSel = (cfg.exploreGather ? 1 : 0) + (cfg.exploreOpen ? 1 : 0) + (cfg.exploreTouch ? 1 : 0) +
                             (cfg.exploreView ? 1 : 0) + (cfg.exploreCollect ? 1 : 0);
            if (itemSel > 0) {
                if (!mods.empty()) mods += L" / ";
                mods += L"物品配置 " + std::to_wstring(itemSel) + L" 项";
            }
            if (exploreSel > 0) {
                if (!mods.empty()) mods += L" / ";
                mods += L"综合探索 " + std::to_wstring(exploreSel) + L" 项";
            }
        }
        Logger::Info(Format(L"开始自动任务（模块：%s；长按 %s %d 毫秒，间隔 %d 毫秒；OCR关键词「%s」%s）%s", mods.empty() ? L"未勾选" : mods.c_str(),
                            keyName.c_str(), cfg.holdMs, cfg.intervalMs, Utf8ToWide(cfg.ocrKeywords).c_str(),
                            cfg.escBeforeStart ? L"，开始前按一次 Esc" : L"",
                            dryRun_.load() ? L" [演练模式]" : L""));
    }
}

void AutoPickupController::Stop()
{
    bool changed = false;
    {
        std::lock_guard<std::mutex> lk(gate_);
        if (state_.load() != Stopped) {
            SignalStop();
            RecordDurationLocked();
            state_.store(Stopped);
            auto now = std::chrono::steady_clock::now();
            stateSince_ = now;
            pauseReason_.clear();
            seq_.fetch_add(1);
            changed = true;
        }
    }
    if (changed) {
        Logger::Info(Format(L"停止自动拾取，共完成 %d 轮，用时 %.1f 秒", Rounds(), ElapsedSeconds()));
    }
}

void AutoPickupController::StopAndWait()
{
    {
        std::lock_guard<std::mutex> lk(gate_);
        SignalStop();
        if (state_.load() != Stopped) {
            RecordDurationLocked();
            state_.store(Stopped);
            stateSince_ = std::chrono::steady_clock::now();
            pauseReason_.clear();
            seq_.fetch_add(1);
        }
    }
    if (worker_.joinable()) {
        if (worker_.get_id() != std::this_thread::get_id()) worker_.join();
    }
}

void AutoPickupController::ReleaseKey(bool& keyDown, USHORT vk, const std::wstring& keyName)
{
    keyDown = false;
    if (dryRun_.load()) return;
    if (!Native::KeyEvent(vk, true)) {
        int err = (int)GetLastError();
        Logger::Warn(Format(L"松开 %s 键失败（错误码 %d）", keyName.c_str(), err));
    }
}

void AutoPickupController::SetPausedIfNeeded(const std::wstring& reason)
{
    if (stop_.load()) return;
    bool changed = false;
    {
        std::lock_guard<std::mutex> lk(gate_);
        if (state_.load() == Stopped) return;
        if (state_.load() == Paused && pauseReason_ == reason) return;
        state_.store(Paused);
        pauseReason_ = reason;
        stateSince_ = std::chrono::steady_clock::now();
        seq_.fetch_add(1);
        changed = true;
    }
    if (changed) Logger::Warn(L"已暂停：" + reason);
}

void AutoPickupController::SetRunningIfPaused()
{
    if (stop_.load()) return;
    bool changed = false;
    {
        std::lock_guard<std::mutex> lk(gate_);
        if (state_.load() == Paused) {
            state_.store(Running);
            pauseReason_.clear();
            stateSince_ = std::chrono::steady_clock::now();
            seq_.fetch_add(1);
            changed = true;
        }
    }
    if (changed) Logger::Info(L"已恢复自动拾取");
}

namespace {
/* 复用的 320×180 画面捕获缓冲：每帧只做一次 StretchBlt + 一次 C 核心分析。 */
struct VisionCapture {
    HDC screen = nullptr;
    HDC mem = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ old = nullptr;
    unsigned char* bits = nullptr;
    int w = 0;
    int h = 0;
    bool smooth = false;

    bool Init(int width, int height, bool smoothMode = false)
    {
        if (mem && w == width && h == height && smooth == smoothMode) return bits != nullptr;
        if (mem) {
            if (old) SelectObject(mem, old);
            DeleteDC(mem);
            mem = nullptr; old = nullptr;
        }
        if (bmp) { DeleteObject(bmp); bmp = nullptr; bits = nullptr; }
        if (screen) { ReleaseDC(nullptr, screen); screen = nullptr; }
        w = width; h = height; smooth = smoothMode;
        BITMAPINFO bmi;
        ZeroMemory(&bmi, sizeof(bmi));
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h; /* 自上而下 */
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        bmp = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        if (!bmp || !bits) return false;
        mem = CreateCompatibleDC(nullptr);
        if (!mem) return false;
        old = SelectObject(mem, bmp);
        /* 低分辨率视觉帧用 COLORONCOLOR 快速抽样；OCR 帧需要保真文字，使用 HALFTONE 平滑缩放。 */
        if (smooth) {
            SetStretchBltMode(mem, HALFTONE);
            SetBrushOrgEx(mem, 0, 0, nullptr);
        } else {
            SetStretchBltMode(mem, COLORONCOLOR);
        }
        screen = GetDC(nullptr);
        return screen != nullptr;
    }

    bool Capture(HWND hwnd, const RECT* srcClient = nullptr)
    {
        if (!mem || !screen || !hwnd) return false;
        RECT rc;
        if (!GetClientRect(hwnd, &rc) || rc.right <= 0 || rc.bottom <= 0) return false;
        RECT sr = srcClient ? *srcClient : rc;
        if (sr.left < rc.left) sr.left = rc.left;
        if (sr.top < rc.top) sr.top = rc.top;
        if (sr.right > rc.right) sr.right = rc.right;
        if (sr.bottom > rc.bottom) sr.bottom = rc.bottom;
        int sw = sr.right - sr.left;
        int sh = sr.bottom - sr.top;
        if (sw <= 0 || sh <= 0) return false;
        POINT tl = {0, 0};
        if (!ClientToScreen(hwnd, &tl)) return false;
        BOOL ok = StretchBlt(mem, 0, 0, w, h, screen, tl.x + sr.left, tl.y + sr.top, sw, sh, SRCCOPY);
        GdiFlush();
        return ok != FALSE;
    }

    ~VisionCapture()
    {
        if (mem) {
            if (old) SelectObject(mem, old);
            DeleteDC(mem);
        }
        if (bmp) DeleteObject(bmp);
        if (screen) ReleaseDC(nullptr, screen);
    }
};
}  // namespace

static bool ApAnyItemSelected(const std::string& mask)
{
    for (int i = 0; i < kItemCount; ++i) {
        if (ItemMaskGet(mask.c_str(), i)) return true;
    }
    return false;
}

static bool ApAnyExploreSelected(const Config& c)
{
    return c.exploreGather || c.exploreOpen || c.exploreTouch || c.exploreView || c.exploreCollect;
}

static bool ApOcrWanted(const Config& c)
{
    return c.autoCollect || c.autoChest || ApAnyItemSelected(c.itemMask) || ApAnyExploreSelected(c);
}

void AutoPickupController::WorkerLoop()
{
    HWND game = nullptr;
    bool keyDown = false;
    USHORT heldVk = 0;
    std::wstring heldKeyName = L"F";
    bool escDone = false;
    bool sleepBlocked = false;
    VisionCapture vision;
    VisionCapture ocrShot;
    const auto steadyNow = [] { return std::chrono::steady_clock::now(); };
    const auto msBetween = [](std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
        return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(a - b).count();
    };
    const auto usBetween = [](std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
        return std::chrono::duration_cast<std::chrono::microseconds>(a - b).count();
    };
    bool storyMissing = false;
    std::chrono::steady_clock::time_point storySince = steadyNow();
    std::chrono::steady_clock::time_point lastStoryAction = steadyNow();
    bool hasStoryAction = false;
    std::chrono::steady_clock::time_point lastPromptAction = steadyNow();
    bool hasPromptAction = false;
    std::chrono::steady_clock::time_point lastCaptureWarn = steadyNow();
    bool ocrInitTried = false;
    bool ocrOk = false;
    std::wstring ocrErr;
    std::chrono::steady_clock::time_point lastOcrWarn = steadyNow();

    auto setSleepBlocked = [&](bool want) {
        if (want == sleepBlocked) return;
        sleepBlocked = want;
        SetThreadExecutionState(want ? (ES_CONTINUOUS | ES_SYSTEM_REQUIRED) : ES_CONTINUOUS);
        if (want) Logger::Info(L"已阻止系统自动休眠 / 熄屏（运行结束后自动恢复）");
        else Logger::Info(L"已恢复系统休眠策略");
    };
    auto ensureReleased = [&]() {
        if (keyDown) ReleaseKey(keyDown, heldVk, heldKeyName);
    };
    auto captureAndAnalyze = [&](ApVisionResult& vr) -> bool {
        if (!vision.Init(AP_VISION_W, AP_VISION_H)) return false;
        auto t0 = steadyNow();
        if (!vision.Capture(game)) return false;
        ap_vision_analyze_bgra(vision.bits, AP_VISION_W, AP_VISION_H, &vr);
        auto us = usBetween(steadyNow(), t0);
        visionUs_.store((int)us);
        return true;
    };
    auto normalizeText = [](const std::wstring& s) -> std::wstring {
        std::wstring out;
        out.reserve(s.size());
        for (wchar_t ch : s) {
            if (ch == L' ' || ch == 0x3000 || ch == L'\t' || ch == L'\r' || ch == L'\n') continue;
            if (ch >= L'A' && ch <= L'Z') ch = (wchar_t)(ch - L'A' + L'a');
            out.push_back(ch);
        }
        return out;
    };
    auto splitKeywords = [&](const std::string& utf8) {
        std::vector<std::wstring> keys;
        std::wstring w = Utf8ToWide(utf8);
        std::wstring cur;
        auto flush = [&]() {
            std::wstring k = normalizeText(cur);
            if (!k.empty()) keys.push_back(k);
            cur.clear();
        };
        for (wchar_t ch : w) {
            if (ch == L',' || ch == 0xFF0C || ch == L';' || ch == 0xFF1B || ch == L'、' || ch == L'|' ||
                ch == L' ' || ch == 0x3000 || ch == L'\t' || ch == L'\r' || ch == L'\n') {
                flush();
            } else {
                cur.push_back(ch);
            }
        }
        flush();
        return keys;
    };
    auto buildOcrKeys = [&](const Config& c) {
        std::vector<std::wstring> keys = splitKeywords(c.ocrKeywords);
        auto addKey = [&](const std::wstring& w) {
            std::wstring k = normalizeText(w);
            if (k.empty()) return;
            if (std::find(keys.begin(), keys.end(), k) == keys.end()) keys.push_back(k);
        };
        for (int i = 0; i < kItemCount; ++i) {
            if (ItemMaskGet(c.itemMask.c_str(), i)) addKey(kItemInfos[i].name);
        }
        if (c.exploreGather) addKey(kExploreActionNames[0]);
        if (c.exploreOpen) addKey(kExploreActionNames[1]);
        if (c.exploreTouch) addKey(kExploreActionNames[2]);
        if (c.exploreView) addKey(kExploreActionNames[3]);
        if (c.exploreCollect) addKey(kExploreActionNames[4]);
        if (c.autoCollect) addKey(L"采集");
        if (c.autoChest) addKey(L"打开");
        return keys;
    };
    auto shortText = [](std::wstring s, size_t maxLen) -> std::wstring {
        for (auto& ch : s) {
            if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
        }
        while (!s.empty() && s.back() == L' ') s.pop_back();
        if (s.size() > maxLen) s = s.substr(0, maxLen) + L"…";
        return s;
    };
    auto ensureOcr = [&]() -> bool {
        if (ocrInitTried) return ocrOk;
        ocrInitTried = true;
        std::wstring err;
        ocrOk = Ocr::Init(&err);
        if (ocrOk) {
            Logger::Info(L"Windows OCR 中文引擎已就绪（Windows.Media.Ocr，zh-Hans-CN）");
        } else {
            ocrErr = err.empty() ? std::wstring(L"未知错误") : err;
            Logger::Warn(L"OCR 初始化失败：" + ocrErr);
        }
        return ocrOk;
    };
    /* 菜单 / 仓储 / 背包等全屏列表文字很长且含界面词，不能当作交互提示；
     * 否则列表里的物品名称（如「仓储」「赤铜矿」「芽针」）会被误命中并在菜单里乱按 F。 */
    auto isMenuLikeText = [](const std::wstring& norm) -> bool {
        if (norm.size() > 32) return true;
        static const wchar_t* const kMenuWords[] = {
            L"仓储", L"仓库", L"背包", L"库存", L"排序", L"升序", L"降序",
            L"批量操作", L"设备列表", L"持有", L"消耗品", L"统计"
        };
        for (const wchar_t* w : kMenuWords) {
            if (norm.find(w) != std::wstring::npos) return true;
        }
        return false;
    };
    /* 按实际命中来源生成日志标签（物品配置 / 综合探索 / 自动采集 / 自动开启探索宝箱 / 附加关键词），
     * 避免未勾选自动采集、开箱时仍误打印成「开启探索宝箱」。 */
    auto describeHitSource = [&](const Config& c, const std::wstring& matchedKeyword) -> std::wstring {
        const std::wstring k = normalizeText(matchedKeyword);
        std::wstring label;
        auto appendLabel = [&](const wchar_t* text) {
            if (!label.empty()) label += L" / ";
            label += text;
        };
        for (int i = 0; i < kItemCount; ++i) {
            if (ItemMaskGet(c.itemMask.c_str(), i) && normalizeText(kItemInfos[i].name) == k) {
                appendLabel(L"物品配置");
                break;
            }
        }
        const bool exploreOn[5] = {c.exploreGather, c.exploreOpen, c.exploreTouch, c.exploreView, c.exploreCollect};
        for (int i = 0; i < 5; ++i) {
            if (exploreOn[i] && normalizeText(kExploreActionNames[i]) == k) {
                appendLabel(L"综合探索");
                break;
            }
        }
        if (c.autoCollect && k == normalizeText(L"采集")) appendLabel(L"自动采集");
        if (c.autoChest && k == normalizeText(L"打开")) appendLabel(L"自动开启探索宝箱");
        if (label.empty()) label = L"附加关键词";
        return label;
    };
    /* OCR 文字匹配：截取前台游戏画面（超过 1600×900 等比缩小），交给 Windows 内置中文 OCR，
     * 去掉空白后判断是否包含任意关键词。返回 1=命中，0=未命中，-1=捕获或 OCR 失败。 */
    auto detectPromptByText = [&](const Config& c, std::wstring& hitKeyword, std::wstring& rawText) -> int {
        hitKeyword.clear();
        rawText.clear();
        std::vector<std::wstring> keys = buildOcrKeys(c);
        if (keys.empty()) return 0;
        if (!ensureOcr()) return -1;
        if (!game) return -1;
        RECT rc;
        if (!GetClientRect(game, &rc) || rc.right <= 0 || rc.bottom <= 0) return -1;
        /* 只截取画面中部的交互提示区域（x 22%~88%，y 40%~86%）：交互按钮/提示面板都在这一带，
         * 既减少 OCR 像素量（约 30% 面积）提高速度，又避开顶部任务栏、小地图等无关文字。 */
        const int cw = rc.right - rc.left;
        const int ch = rc.bottom - rc.top;
        RECT roi;
        roi.left = rc.left + (cw * 22) / 100;
        roi.right = rc.left + (cw * 88) / 100;
        roi.top = rc.top + (ch * 40) / 100;
        roi.bottom = rc.top + (ch * 86) / 100;
        int sw = roi.right - roi.left;
        int sh = roi.bottom - roi.top;
        if (sw < 8 || sh < 8) return -1;
        const int maxW = 1600, maxH = 900;
        int tw = sw, th = sh;
        if (sw > maxW || sh > maxH) {
            double sc = (std::min)((double)maxW / (double)sw, (double)maxH / (double)sh);
            tw = ((int)(sw * sc)) & ~1;
            th = ((int)(sh * sc)) & ~1;
            if (tw < 2) tw = 2;
            if (th < 2) th = 2;
        }
        auto t0 = steadyNow();
        if (!ocrShot.Init(tw, th, true) || !ocrShot.Capture(game, &roi)) return -1;
        double ocrMs = 0.0;
        bool rok = Ocr::RecognizeBgra(ocrShot.bits, tw, th, rawText, &ocrMs);
        auto us = usBetween(steadyNow(), t0);
        visionUs_.store((int)us);
        if (!rok) return -1;
        std::wstring norm = normalizeText(rawText);
        if (isMenuLikeText(norm)) return 0;
        for (const auto& k : keys) {
            if (norm.find(k) != std::wstring::npos) {
                hitKeyword = k;
                return 1;
            }
        }
        return 0;
    };
    /* 剧情识别：HUD 隐藏持续 900ms 且画面不是全黑时按一次 Esc；冷却 2.2s，避免连续误按。 */
    auto handleStorySkip = [&](const Config& c, const ApVisionResult& vr) -> bool {
        if (!c.autoSkipStory) {
            storyMissing = false;
            return false;
        }
        if (vr.hasHud || vr.sceneDark) {
            storyMissing = false;
            return false;
        }
        auto now = steadyNow();
        if (!storyMissing) {
            storyMissing = true;
            storySince = now;
            return false;
        }
        if (msBetween(now, storySince) < 900) return false;
        if (hasStoryAction && msBetween(now, lastStoryAction) < 2200) return false;
        hasStoryAction = true;
        lastStoryAction = now;
        storyMissing = false;
        ensureReleased();
        if (!dryRun_.load()) {
            if (!Native::KeyEvent(Native::kVkEscape, false)) {
                SetPausedIfNeeded(L"发送 Esc 失败（剧情跳过）。若游戏以管理员身份运行，请以管理员身份运行本程序");
                return true;
            }
            WaitInterruptible(60);
            Native::KeyEvent(Native::kVkEscape, true);
        }
        int n = rounds_.fetch_add(1) + 1;
        storySkips_.fetch_add(1);
        Logger::Info(Format(L"第 %d 次：识别到剧情画面（HUD 隐藏，黑边=%d），%s", n, vr.hasLetterbox,
                            dryRun_.load() ? L"演练模式未按 Esc" : L"已按 Esc 跳过"));
        return true;
    };
    /* OCR 命中关键词 → 快速单点拾取键 N 下（默认 10）。
     * 单点：每下只按住 30ms，间隔 22ms，不用长按；演练模式只计数不发键。
     * 返回 false 表示发送按键失败（已回滚计数并暂停），true 表示完成（含演练模式）。 */
    std::wstring lastBurstKeyword;
    std::chrono::steady_clock::time_point lastBurstTime = steadyNow();
    int repeatBurstCount = 0;
    auto doPromptBurst = [&](const Config& c, const std::wstring& matchedKeyword, const std::wstring& rawText) -> bool {
        USHORT tapVk = (USHORT)Hotkeys::KeyVirtualKey(c.pickupKey);
        if (tapVk == 0) tapVk = Native::kVkF;
        std::wstring tapName = Utf8ToWide(Hotkeys::KeyDisplayName(c.pickupKey));
        int burst = c.pressCount;
        if (burst < 1) burst = 1;
        if (burst > 30) burst = 30;
        std::wstring act = describeHitSource(c, matchedKeyword);
        std::wstring seen = shortText(rawText, 48);
        int n = rounds_.fetch_add(1) + 1;
        promptHits_.fetch_add(1);
        if (dryRun_.load()) {
            Logger::Info(Format(L"第 %d 次：OCR 命中关键词「%s」（画面文字：%s），演练模式未按 %s 单点 %d 下 [%s]", n,
                                matchedKeyword.c_str(), seen.c_str(), tapName.c_str(), burst, act.c_str()));
            return true;
        }
        bool failed = false;
        bool aborted = false;
        int err = 0;
        for (int i = 0; i < burst; i++) {
            if (stop_.load() || !IsWindow(game) || !Native::IsForeground(game)) {
                aborted = true;
                break;
            }
            if (!Native::KeyEvent(tapVk, false)) {
                failed = true;
                err = (int)GetLastError();
                break;
            }
            if (WaitInterruptible(30)) {
                Native::KeyEvent(tapVk, true);
                aborted = true;
                break;
            }
            Native::KeyEvent(tapVk, true);
            if (i + 1 < burst && WaitInterruptible(22)) {
                aborted = true;
                break;
            }
        }
        if (failed) {
            rounds_.fetch_sub(1);
            promptHits_.fetch_sub(1);
            SetPausedIfNeeded(Format(L"发送按键 %s 失败（错误码 %d）。若游戏以管理员身份运行，请以管理员身份运行本程序", tapName.c_str(), err));
            return false;
        }
        if (aborted) {
            rounds_.fetch_sub(1);
            promptHits_.fetch_sub(1);
            return true;
        }
        Logger::Info(Format(L"第 %d 次：OCR 命中关键词「%s」（画面文字：%s），已单点 %s %d 下 [%s]", n,
                            matchedKeyword.c_str(), seen.c_str(), tapName.c_str(), burst, act.c_str()));
        auto now = steadyNow();
        if (matchedKeyword == lastBurstKeyword && msBetween(now, lastBurstTime) <= 5000) {
            repeatBurstCount++;
        } else {
            lastBurstKeyword = matchedKeyword;
            repeatBurstCount = 1;
        }
        lastBurstTime = now;
        if (repeatBurstCount == 3) {
            Logger::Warn(L"同一提示已连续命中 3 次仍未消失：若游戏内没有反应，请确认游戏以管理员身份运行时本程序也以管理员身份运行，并把游戏设为无边框 / 窗口化模式；若位于仓储、背包等菜单请关闭菜单");
        }
        return true;
    };
    auto reachMaxRounds = [&](int round, int limit) -> bool {
        if (limit <= 0 || round < limit) return false;
        Logger::Info(Format(L"已完成设定的轮次上限 %d 轮，自动停止", limit));
        {
            std::lock_guard<std::mutex> lk(gate_);
            RecordDurationLocked();
            state_.store(Stopped);
            stateSince_ = std::chrono::steady_clock::now();
            pauseReason_.clear();
            seq_.fetch_add(1);
        }
        {
            std::lock_guard<std::mutex> lk(waitMutex_);
            stop_.store(true);
        }
        return true;
    };

    try {
        while (!stop_.load()) {
            Config cfg = CurrentConfig();
            setSleepBlocked(cfg.preventSleep);
            const bool pickupOn = cfg.autoPickup;
            const bool visionNeeded = ApOcrWanted(cfg) || cfg.autoSkipStory;

            if (!pickupOn && !visionNeeded) {
                ensureReleased();
                storyMissing = false;
                SetPausedIfNeeded(L"未勾选任何功能，请在自动拾取页「自动拾取物品配置」或「综合探索」中勾选项目");
                if (WaitInterruptible(200)) break;
                continue;
            }

            // 1. 定位游戏窗口（句柄失效时重新枚举）
            if (!game || !Native::MatchesGameWindow(game)) game = Native::FindGameWindow();
            if (!game) {
                ensureReleased();
                storyMissing = false;
                SetPausedIfNeeded(L"未找到终末地窗口，等待游戏启动");
                if (WaitInterruptible(500)) break;
                continue;
            }

            // 2. 游戏窗口必须位于前台，否则绝不发送按键 / 不截屏
            if (!Native::IsForeground(game)) {
                ensureReleased();
                storyMissing = false;
                SetPausedIfNeeded(L"游戏窗口不在前台，已暂停发送按键");
                if (WaitInterruptible(200)) break;
                continue;
            }

            SetRunningIfPaused();

            // 2.5 可选：开始前先按一次 Esc 返回大世界
            if (cfg.escBeforeStart && !escDone) {
                escDone = true;
                if (dryRun_.load()) {
                    Logger::Info(L"演练模式：跳过开始前 Esc（不发送任何按键）");
                } else {
                    if (!Native::KeyEvent(Native::kVkEscape, false)) {
                        int errEsc = (int)GetLastError();
                        SetPausedIfNeeded(Format(L"发送 Esc 失败（错误码 %d）。若游戏以管理员身份运行，请以管理员身份运行本程序", errEsc));
                        if (WaitInterruptible(500)) break;
                        continue;
                    }
                    bool escStopped = WaitInterruptible(60);
                    Native::KeyEvent(Native::kVkEscape, true);
                    if (escStopped) break;
                    Logger::Info(L"开始前已按一次 Esc（尝试返回大世界），稍候继续");
                    if (WaitInterruptible(350)) break;
                    if (!IsWindow(game) || !Native::IsForeground(game)) continue;
                    cfg = CurrentConfig();
                }
            }

            if (pickupOn) {
                // 2.6 拾取长按前先做一次剧情识别，避免在剧情画面里按住 F
                if (cfg.autoSkipStory) {
                    ApVisionResult pre{};
                    if (captureAndAnalyze(pre) && handleStorySkip(cfg, pre)) {
                        if (WaitInterruptible(900)) break;
                        continue;
                    }
                }
                // 2.8 焦点稳定保护：切回游戏后先确认稳定 80ms 再发键
                if (WaitInterruptible(80)) break;
                if (!IsWindow(game) || !Native::IsForeground(game)) continue;
                if (!CurrentConfig().autoPickup) continue;

                USHORT vk = (USHORT)Hotkeys::KeyVirtualKey(cfg.pickupKey);
                if (vk == 0) vk = Native::kVkF;
                std::wstring keyName = Utf8ToWide(Hotkeys::KeyDisplayName(cfg.pickupKey));

                // 3. 按下拾取键
                if (!dryRun_.load()) {
                    if (!Native::KeyEvent(vk, false)) {
                        int err = (int)GetLastError();
                        SetPausedIfNeeded(Format(L"发送按键 %s 失败（错误码 %d）。若游戏以管理员身份运行，请以管理员身份运行本程序", keyName.c_str(), err));
                        if (WaitInterruptible(500)) break;
                        continue;
                    }
                    keyDown = true;
                    heldVk = vk;
                    heldKeyName = keyName;
                }

                // 4. 保持按住，每 40ms 检查停止 / 前台窗口。
                //    剧情识别每 90ms 分析一帧 320×180；OCR 文字匹配每 80ms 触发一次。
                //    看到关键词（拾取/开启等）→ 松开长按 → 单点 N 下 → 再恢复长按。
                auto holdStart = steadyNow();
                auto lastVisionCheck = holdStart;
                /* 3.0.0 响应修复：按下后立即做首次 OCR（不再固定空等 80ms），
                 * 并在长按 / burst / 间隔阶段都保持文字识别，避免“捡完一个后隔久了再靠近箱子反应慢”。 */
                auto lastOcrCheck = holdStart - std::chrono::milliseconds(80);
                bool interrupted = false;
                bool lostForeground = false;
                bool storyHit = false;
                for (;;) {
                    if (msBetween(steadyNow(), holdStart) >= cfg.holdMs) break;
                    if (WaitInterruptible(30)) {
                        interrupted = true;
                        break;
                    }
                    if (!IsWindow(game) || !Native::IsForeground(game)) {
                        lostForeground = true;
                        break;
                    }
                    Config live = CurrentConfig();
                    if (!live.autoPickup) {
                        interrupted = true;
                        break;
                    }
                    if (live.autoSkipStory && msBetween(steadyNow(), lastVisionCheck) >= 90) {
                        lastVisionCheck = steadyNow();
                        ApVisionResult vr{};
                        if (captureAndAnalyze(vr)) {
                            if (handleStorySkip(live, vr)) {
                                storyHit = true;
                                break;
                            }
                        }
                    }
                    if (ApOcrWanted(live) && msBetween(steadyNow(), lastOcrCheck) >= 80) {
                        lastOcrCheck = steadyNow();
                        std::wstring hit, raw;
                        int r = detectPromptByText(live, hit, raw);
                        if (r == 1) {
                            auto now = steadyNow();
                            if (!hasPromptAction || msBetween(now, lastPromptAction) >= 600) {
                                hasPromptAction = true;
                                lastPromptAction = now;
                                ensureReleased();
                                if (!doPromptBurst(live, hit, raw)) {
                                    interrupted = true;
                                    break;
                                }
                                if (reachMaxRounds(Rounds(), live.maxRounds)) {
                                    interrupted = true;
                                    break;
                                }
                                if (stop_.load() || !IsWindow(game) || !Native::IsForeground(game)) {
                                    interrupted = true;
                                    break;
                                }
                                if (!dryRun_.load()) {
                                    if (!Native::KeyEvent(vk, false)) {
                                        SetPausedIfNeeded(Format(L"恢复长按发送按键 %s 失败。若游戏以管理员身份运行，请以管理员身份运行本程序", keyName.c_str()));
                                        interrupted = true;
                                        break;
                                    }
                                    keyDown = true;
                                }
                                /* 3.0.0：burst 结束后重置长按计时并从当前帧立即恢复 OCR，
                                 * 避免沿用旧 holdStart 导致刚捡完就进入无识别的间隔等待。 */
                                holdStart = steadyNow();
                                lastVisionCheck = holdStart;
                                lastOcrCheck = holdStart - std::chrono::milliseconds(80);
                            }
                        } else if (r < 0 && msBetween(steadyNow(), lastOcrWarn) >= 5000) {
                            lastOcrWarn = steadyNow();
                            if (!ocrOk) Logger::Warn(L"OCR 不可用：" + ocrErr);
                            else Logger::Warn(L"画面捕获或 OCR 识别失败（可能游戏最小化、被遮挡或使用全屏独占），文字匹配暂时无效");
                        }
                    }
                }
                ensureReleased();
                if (interrupted) {
                    if (stop_.load()) break;
                    continue;
                }
                if (lostForeground) {
                    if (WaitInterruptible(150)) break;
                    continue;
                }
                if (storyHit) {
                    if (WaitInterruptible(1200)) break;
                    continue;
                }

                // 5. 一轮完成
                int round = rounds_.fetch_add(1) + 1;
                if (dryRun_.load()) {
                    Logger::Info(Format(L"第 %d 轮：演练模式（已识别前台游戏窗口，未发送按键；拾取键 %s）", round, keyName.c_str()));
                } else {
                    Logger::Info(Format(L"第 %d 轮：已长按 %s %.1f 秒", round, keyName.c_str(), cfg.holdMs / 1000.0));
                }
                if (reachMaxRounds(round, cfg.maxRounds)) break;

                // 6. 轮次间隔（3.0.0：间隔期间仍每 80ms 做 OCR，命中立即响应，不再盲等）
                {
                    auto waitStart = steadyNow();
                    auto lastIdleOcr = waitStart - std::chrono::milliseconds(80);
                    bool hardStop = false;
                    while (msBetween(steadyNow(), waitStart) < cfg.intervalMs) {
                        if (WaitInterruptible(25)) { hardStop = true; break; }
                        if (!IsWindow(game) || !Native::IsForeground(game)) break;
                        Config live = CurrentConfig();
                        if (!live.autoPickup) break;
                        if (ApOcrWanted(live) && msBetween(steadyNow(), lastIdleOcr) >= 80) {
                            lastIdleOcr = steadyNow();
                            std::wstring hit, raw;
                            int r = detectPromptByText(live, hit, raw);
                            if (r == 1) {
                                auto now = steadyNow();
                                if (!hasPromptAction || msBetween(now, lastPromptAction) >= 600) {
                                    hasPromptAction = true;
                                    lastPromptAction = now;
                                    ensureReleased();
                                    if (!doPromptBurst(live, hit, raw)) { hardStop = true; break; }
                                    if (reachMaxRounds(Rounds(), live.maxRounds)) { hardStop = true; break; }
                                    // 已响应：直接进入下一轮长按
                                    break;
                                }
                            }
                        }
                    }
                    if (hardStop) break;
                }
                continue;
            }

            // ---- 仅识别功能（未勾选自动拾取）：OCR 文字匹配 + 可选的剧情 HUD 识别 ----
            if (cfg.autoSkipStory) {
                ApVisionResult vr{};
                if (!captureAndAnalyze(vr)) {
                    if (msBetween(steadyNow(), lastCaptureWarn) >= 5000) {
                        lastCaptureWarn = steadyNow();
                        Logger::Warn(L"画面捕获失败（可能游戏最小化、被遮挡或使用全屏独占），识别暂时无效");
                    }
                    SetPausedIfNeeded(L"画面捕获失败：请保持游戏在前台且不要最小化（全屏独占可能无法识别）");
                    if (WaitInterruptible(300)) break;
                    continue;
                }
                if (handleStorySkip(cfg, vr)) {
                    if (reachMaxRounds(Rounds(), cfg.maxRounds)) break;
                    if (WaitInterruptible(600)) break;
                    continue;
                }
            }
            if (ApOcrWanted(cfg)) {
                std::wstring hit, raw;
                int r = detectPromptByText(cfg, hit, raw);
                if (r < 0) {
                    if (ocrInitTried && !ocrOk) {
                        if (msBetween(steadyNow(), lastOcrWarn) >= 5000) {
                            lastOcrWarn = steadyNow();
                            Logger::Warn(L"OCR 不可用：" + ocrErr);
                        }
                        SetPausedIfNeeded(L"OCR 不可用：" + ocrErr);
                        if (WaitInterruptible(600)) break;
                        continue;
                    }
                    if (msBetween(steadyNow(), lastCaptureWarn) >= 5000) {
                        lastCaptureWarn = steadyNow();
                        Logger::Warn(L"画面捕获或 OCR 识别失败（可能游戏最小化、被遮挡或使用全屏独占），文字匹配暂时无效");
                    }
                    SetPausedIfNeeded(L"画面捕获失败：请保持游戏在前台且不要最小化（全屏独占可能无法识别）");
                    if (WaitInterruptible(300)) break;
                    continue;
                }
                if (r == 1) {
                    auto now = steadyNow();
                    if (!hasPromptAction || msBetween(now, lastPromptAction) >= 180) {
                        hasPromptAction = true;
                        lastPromptAction = now;
                        if (!doPromptBurst(cfg, hit, raw)) {
                            if (WaitInterruptible(500)) break;
                            continue;
                        }
                        if (reachMaxRounds(Rounds(), cfg.maxRounds)) break;
                        if (WaitInterruptible(160)) break;
                        continue;
                    }
                }
            }
            if (WaitInterruptible(8)) break;
        }
    } catch (...) {
        Logger::Error(L"工作线程异常");
        try {
            SetPausedIfNeeded(L"发生内部错误，已暂停（详情见日志）");
        } catch (...) {
        }
    }
    ensureReleased();
    if (ocrInitTried) Ocr::Shutdown();
    if (sleepBlocked) {
        SetThreadExecutionState(ES_CONTINUOUS);
        Logger::Info(L"已恢复系统休眠策略");
    }
}

/* ------------------------------------------------------------------ *//* ------------------------------------------------------------------ */
/* 命令行自检                                                          */
/* ------------------------------------------------------------------ */

int RunSelfTest()
{
    std::vector<std::wstring> report;
    int failed = 0;
    auto check = [&](const std::wstring& name, bool ok, const std::wstring& detail) {
        if (!ok) failed++;
        std::wstring line = (ok ? L"[PASS] " : L"[FAIL] ") + name;
        if (!detail.empty()) line += L" — " + detail;
        report.push_back(line);
    };

    try {
        Logger::Init();
        Logger::Info(L"========== 开始自检 " + std::wstring(Program::Version) + L" ==========");

        // 1) 默认值（同时覆盖 C 核心默认结构）
        Config defaults = Config::Defaults();
        ApConfigC cdef;
        ap_config_defaults(&cdef);
        bool defOk = defaults.holdMs == 1800 && defaults.intervalMs == 250 && defaults.pickupKey == "F" && defaults.hotkey == "F9" &&
                     defaults.autoStart == false && defaults.escBeforeStart == false && defaults.sound == true &&
                     defaults.soundVolume == 50 && defaults.hotkeyGameOnly == true && defaults.startMinimized == false &&
                     defaults.notify == true && defaults.memoryTrim == true && defaults.trimIntervalSec == 30 &&
                     defaults.exitOnClose == false && defaults.maxRounds == 0 && defaults.preventSleep == false &&
                     defaults.autoPickup == true && defaults.autoCollect == false && defaults.autoChest == false &&
                     defaults.autoSkipStory == false && defaults.pressCount == 10 && defaults.devMode == true && defaults.dryRun == false &&
                     cdef.holdMs == 1800 && cdef.intervalMs == 250 && cdef.soundVolume == 50 && cdef.trimIntervalSec == 30 &&
                     cdef.exitOnClose == 0 && cdef.maxRounds == 0 && cdef.preventSleep == 0 && cdef.autoPickup == 1 &&
                     cdef.autoCollect == 0 && cdef.autoChest == 0 && cdef.autoSkipStory == 0 && cdef.pressCount == 10 && cdef.devMode == 1 &&
                     defaults.ocrKeywords.empty() && cdef.ocrKeywords[0] == '\0' &&
                     defaults.itemMask == "7fffffffffffffffffffffffffffffff" && std::string(cdef.itemMask) == "7fffffffffffffffffffffffffffffff" &&
                     defaults.theme == "light" && defaults.language == "zh-CN" && std::string(cdef.theme) == "light" && std::string(cdef.language) == "zh-CN" &&
                     !defaults.exploreGather && !defaults.exploreOpen && !defaults.exploreTouch && !defaults.exploreView && !defaults.exploreCollect &&
                     cdef.exploreGather == 0 && cdef.exploreOpen == 0 && cdef.exploreTouch == 0 && cdef.exploreView == 0 && cdef.exploreCollect == 0;
        check(L"默认配置（C/C++ 一致）", defOk, L"");

        // 2) 配置保存 / 读取往返（写临时文件，不碰真实配置）
        Config c;
        c.holdMs = 1234;
        c.intervalMs = 456;
        c.pickupKey = "E";
        c.hotkey = "F10";
        c.autoStart = true;
        c.escBeforeStart = true;
        c.sound = false;
        c.soundVolume = 77;
        c.hotkeyGameOnly = false;
        c.startMinimized = true;
        c.notify = false;
        c.memoryTrim = false;
        c.trimIntervalSec = 42;
        c.exitOnClose = true;
        c.maxRounds = 35;
        c.preventSleep = true;
        c.autoPickup = false;
        c.autoCollect = true;
        c.autoChest = true;
        c.autoSkipStory = true;
        c.ocrKeywords = "拾取,开启,调查";
        c.itemMask = "80000000000000000000000000000001";
        c.exploreGather = true;
        c.exploreOpen = true;
        c.exploreTouch = false;
        c.exploreView = true;
        c.exploreCollect = true;
        c.pressCount = 7;
        c.devMode = true;
        c.dryRun = true;
        c.theme = "dark";
        c.language = "en-US";
        std::wstring temp = Logger::Dir() + L"\\autopickup_beta300_selftest.ini";
        bool saved = SaveConfig(c, temp);
        Config d = LoadConfigExplicit(temp, false);
        bool rtOk = saved && d.holdMs == 1234 && d.intervalMs == 456 && d.pickupKey == "E" && d.hotkey == "F10" &&
                    d.autoStart && d.escBeforeStart && !d.sound && d.soundVolume == 77 && !d.hotkeyGameOnly &&
                    d.startMinimized && !d.notify && !d.memoryTrim && d.trimIntervalSec == 42 && d.exitOnClose && d.maxRounds == 35 &&
                    d.preventSleep && !d.autoPickup && d.autoCollect && d.autoChest && d.autoSkipStory && d.ocrKeywords == "拾取,开启,调查" &&
                    d.itemMask == "80000000000000000000000000000001" && d.exploreGather && d.exploreOpen &&
                    !d.exploreTouch && d.exploreView && d.exploreCollect &&
                    d.pressCount == 7 && d.devMode && d.dryRun && d.theme == "dark" && d.language == "en-US";
        DeleteFileW(temp.c_str());
        check(L"配置往返（C 解析/序列化 + C++ 文件）", rtOk, temp);

        // 2b) 自动拾取物品配置数据与内嵌图标资源
        int catCounts[5] = {0, 0, 0, 0, 0};
        for (int i = 0; i < kItemCount; ++i) {
            if (kItemInfos[i].category >= 0 && kItemInfos[i].category < 5) catCounts[kItemInfos[i].category]++;
        }
        char mtest[40] = "00000000000000000000000000000000";
        ItemMaskSet(mtest, sizeof(mtest), 0, true);
        ItemMaskSet(mtest, sizeof(mtest), 126, true);
        bool maskOk = ItemMaskGet(mtest, 0) && ItemMaskGet(mtest, 126) && !ItemMaskGet(mtest, 63);
        ItemMaskSet(mtest, sizeof(mtest), 0, false);
        maskOk = maskOk && !ItemMaskGet(mtest, 0) && ItemMaskGet(mtest, 126);
        HINSTANCE selfMod = GetModuleHandleW(nullptr);
        bool resOk = FindResourceW(selfMod, MAKEINTRESOURCEW(3000), RT_RCDATA) != nullptr &&
                     FindResourceW(selfMod, MAKEINTRESOURCEW(3126), RT_RCDATA) != nullptr &&
                     FindResourceW(selfMod, MAKEINTRESOURCEW(2210), RT_RCDATA) != nullptr &&
                     FindResourceW(selfMod, MAKEINTRESOURCEW(2217), RT_RCDATA) != nullptr;
        bool dataOk = kItemCount == 127 && catCounts[0] == 83 && catCounts[4] == 44 && maskOk && resOk;
        check(L"自动拾取物品配置数据与内嵌图标", dataOk,
              Format(L"items=%d 采集=%d 收集=%d mask=%d res=%d", kItemCount, catCounts[0], catCounts[4], maskOk ? 1 : 0, resOk ? 1 : 0));

        // 3) 热键表与拾取键表
        bool hk = Hotkeys::VirtualKey("F9") == 0x78 && Hotkeys::VirtualKey("F1") == 0x70 && Hotkeys::VirtualKey("F12") == 0x7B &&
                  Hotkeys::VirtualKey("F13") == 0 && Hotkeys::VirtualKey("NONE") == 0;
        bool pk = Hotkeys::KeyVirtualKey("F") == 0x46 && Hotkeys::KeyVirtualKey("e") == 0x45 &&
                  Hotkeys::KeyVirtualKey("Q") == 0x51 && Hotkeys::KeyVirtualKey("R") == 0x52 &&
                  Hotkeys::KeyVirtualKey("T") == 0x54 && Hotkeys::KeyVirtualKey("G") == 0x47 &&
                  Hotkeys::KeyVirtualKey("X") == 0x58 && Hotkeys::KeyVirtualKey("C") == 0x43 &&
                  Hotkeys::KeyVirtualKey("Z") == 0 && Hotkeys::KeyDisplayName("z") == "F";
        check(L"热键 / 拾取键映射（C 核心）", hk && pk, L"");

        // 4) 提示音 WAV 合成（只生成字节，不播放）
        std::vector<unsigned char> wavStart, wavStop;
        int nStart = Cues::BuildWav(CueKind::Start, 50, wavStart);
        int nStop = Cues::BuildWav(CueKind::Stop, 100, wavStop);
        int expectStart = 44 + 2 * ((int)(22050 * 0.070) + (int)(22050 * 0.015) + (int)(22050 * 0.090));
        bool wavOk = nStart > 2000 && nStop > 2000 && nStart == expectStart && (int)wavStart.size() == nStart &&
                     memcmp(wavStart.data(), "RIFF", 4) == 0 && memcmp(wavStart.data() + 8, "WAVE", 4) == 0 &&
                     memcmp(wavStop.data(), "RIFF", 4) == 0;
        check(L"提示音 WAV 合成（C 核心）", wavOk,
              Format(L"start=%dB stop=%dB expect=%d", nStart, nStop, expectStart));

        // 5) 日志尾部读取
        Logger::Info(Format(L"SELFTEST_MARKER_%lld", (long long)GetTickCount64()));
        std::vector<std::wstring> tail = Logger::ReadTail(200);
        bool hasMarker = false;
        for (const auto& line : tail) {
            if (line.find(L"SELFTEST_MARKER_") != std::wstring::npos) {
                hasMarker = true;
                break;
            }
        }
        check(L"日志尾部读取", hasMarker && !tail.empty(), Format(L"tail=%d lines", (int)tail.size()));

        // 6) 控制器生命周期（演练模式：绝不发送按键）
        {
            Config tc;
            tc.holdMs = 500;
            tc.intervalMs = 200;
            tc.dryRun = true;
            AutoPickupController ctl(tc, true);
            ctl.Start();
            Sleep(350);
            double e1 = ctl.ElapsedSeconds();
            AutoPickupController::RunState st1 = ctl.State();
            ctl.StopAndWait();
            double e2 = ctl.ElapsedSeconds();
            check(L"控制器生命周期（演练模式）",
                  e1 >= 0.2 && e1 < 5.0 && st1 != AutoPickupController::Stopped &&
                      ctl.State() == AutoPickupController::Stopped && e2 >= 0.2,
                  Format(L"elapsed1=%.2fs elapsed2=%.2fs state=%d", e1, e2, (int)st1));
        }

        // 7) 窗口探测（只读）
        WindowInfo info = Native::DescribeGameWindow();
        check(L"游戏窗口检测（只读）", true,
              info.found ? Format(L"找到 %s %dx%d 前台=%d", info.title.c_str(), info.width, info.height, info.foreground ? 1 : 0)
                         : std::wstring(L"当前未找到终末地窗口（正常，仅记录）"));

        // 8) 前台判断（只读，不抛异常）
        bool fg1 = Native::IsGameOrWindowForeground(nullptr);
        bool fg2 = Native::IsGameOrWindowForeground((HWND)(ULONG_PTR)0x1234);
        bool fg3 = Native::IsGameOrFullscreenForeground();
        check(L"前台判断不抛异常", true, Format(L"gameOrSelf=%d invalidHandle=%d fullscreenGuard=%d", fg1 ? 1 : 0, fg2 ? 1 : 0, fg3 ? 1 : 0));

        // 9) 轻量视觉识别核心（合成帧，不读屏 / 不发送按键 / 不依赖外部模型）
        {
            const int fw = AP_VISION_W, fh = AP_VISION_H;
            std::vector<unsigned char> frame((size_t)fw * fh * 4);
            auto fillFrame = [&](int b, int g, int r) {
                for (int i = 0; i < fw * fh; i++) {
                    frame[(size_t)i * 4 + 0] = (unsigned char)b;
                    frame[(size_t)i * 4 + 1] = (unsigned char)g;
                    frame[(size_t)i * 4 + 2] = (unsigned char)r;
                    frame[(size_t)i * 4 + 3] = 255;
                }
            };
            auto fillRect = [&](int x0, int y0, int x1, int y1, int b, int g, int r) {
                for (int y = y0; y < y1 && y < fh; y++) {
                    for (int x = x0; x < x1 && x < fw; x++) {
                        unsigned char* p = frame.data() + ((size_t)y * fw + x) * 4;
                        p[0] = (unsigned char)b; p[1] = (unsigned char)g; p[2] = (unsigned char)r;
                    }
                }
            };
            // 探索 HUD：底部青色血条
            fillFrame(55, 105, 50);
            fillRect(112, 168, 210, 172, 230, 210, 70);
            ApVisionResult hud{};
            ap_vision_analyze_bgra(frame.data(), fw, fh, &hud);
            // 交互提示：中下暗底面板 + 白色文字条
            fillFrame(60, 90, 60);
            fillRect(86, 104, 242, 142, 26, 26, 28);
            for (int row = 0; row < 4; row++) {
                int y = 110 + row * 7;
                for (int x = 102; x < 228; x += 4) fillRect(x, y, x + 2, y + 2, 245, 245, 245);
            }
            ApVisionResult prompt{};
            ap_vision_analyze_bgra(frame.data(), fw, fh, &prompt);
            // 剧情过场：上下黑边 + 中间灰画面
            fillFrame(0, 0, 0);
            fillRect(0, 24, fw, 154, 72, 72, 76);
            ApVisionResult story{};
            ap_vision_analyze_bgra(frame.data(), fw, fh, &story);
            // 性能：200 帧平均耗时
            auto tb0 = std::chrono::steady_clock::now();
            ApVisionResult bench{};
            for (int i = 0; i < 200; i++) ap_vision_analyze_bgra(frame.data(), fw, fh, &bench);
            auto avgUs = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - tb0).count() / 200.0;
            bool visionOk = hud.hasHud == 1 && hud.hasPrompt == 0 && prompt.hasPrompt == 1 && prompt.hasHud == 0 &&
                            story.hasLetterbox == 1 && story.hasHud == 0 && story.sceneDark == 0 && avgUs < 5000.0;
            check(L"轻量视觉识别核心（合成帧）", visionOk,
                  Format(L"hud=%d prompt=%d(中%d/右%d) letterbox=%d avg=%.2fms/帧", hud.hasHud, prompt.hasPrompt,
                         prompt.promptCenterScore, prompt.promptRightScore, story.hasLetterbox, avgUs / 1000.0));
        }

        // 10) Windows 内置中文 OCR（合成画面，只识别内存位图，不截屏 / 不发送按键）
        {
            const int ow = 1600, oh = 900;
            BITMAPINFO bmi;
            ZeroMemory(&bmi, sizeof(bmi));
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = ow;
            bmi.bmiHeader.biHeight = -oh;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            HDC mem = CreateCompatibleDC(nullptr);
            HBITMAP bmp = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
            bool ocrOk = false;
            std::wstring detail = L"";
            if (mem && bmp && bits) {
                HGDIOBJ oldBmp = SelectObject(mem, bmp);
                RECT full = {0, 0, ow, oh};
                HBRUSH bg = CreateSolidBrush(RGB(30, 34, 40));
                FillRect(mem, &full, bg);
                DeleteObject(bg);
                /* 铺一些低饱和色块模拟游戏场景，避免极简纯色画面影响 OCR 文本检测。 */
                for (int i = 0; i < 90; i++) {
                    int rx = (i * 197 + 37) % 1500;
                    int ry = (i * 331 + 91) % 780;
                    int rw = 40 + (i * 53) % 160;
                    int rh = 20 + (i * 29) % 110;
                    int lum = 40 + (i * 17) % 30;
                    HBRUSH rb = CreateSolidBrush(RGB(lum, lum + 6, lum + 2));
                    RECT rr = {rx, ry, rx + rw, ry + rh};
                    FillRect(mem, &rr, rb);
                    DeleteObject(rb);
                }
                SetBkMode(mem, TRANSPARENT);
                SetTextColor(mem, RGB(245, 245, 245));
                HFONT font = CreateFontW(-44, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                         CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
                HGDIOBJ oldFont = SelectObject(mem, font);
                TextOutW(mem, 860, 600, L"[F] 拾取物品", 9);
                TextOutW(mem, 1160, 520, L"开启探索宝箱", 6);
                TextOutW(mem, 260, 680, L"任务目标：前往枢纽区", 11);
                GdiFlush();
                std::wstring err;
                bool init = Ocr::Init(&err);
                std::wstring text;
                double ms = 0.0;
                bool rec = init && Ocr::RecognizeBgra((const unsigned char*)bits, ow, oh, text, &ms);
                std::wstring norm;
                for (wchar_t ch : text) {
                    if (ch == L' ' || ch == 0x3000 || ch == L'\t' || ch == L'\r' || ch == L'\n') continue;
                    norm.push_back(ch);
                }
                bool hit = norm.find(L"拾取") != std::wstring::npos && norm.find(L"开启") != std::wstring::npos;
                double ms2 = 0.0;
                std::wstring text2;
                bool rec2 = rec && Ocr::RecognizeBgra((const unsigned char*)bits, ow, oh, text2, &ms2);
                ocrOk = init && rec && hit && rec2;
                detail = init ? Format(L"init=ok %.1fms/%.1fms（1600×900）文字=「%s」命中=%d", ms, ms2, text.c_str(), hit ? 1 : 0)
                              : Format(L"init=失败：%s", err.c_str());
                Ocr::Shutdown();
                SelectObject(mem, oldFont);
                DeleteObject(font);
                SelectObject(mem, oldBmp);
            } else {
                detail = L"无法创建合成位图";
            }
            if (bmp) DeleteObject(bmp);
            if (mem) DeleteDC(mem);
            check(L"Windows OCR 文字识别（合成帧）", ocrOk, detail);
        }

        // 11) 主界面构建冒烟（不显示窗口 / 不注册热键 / 不发送按键）
        bool prevNo = Program::CliNoHotkey;
        bool prevDry = Program::CliDryRun;
        Program::CliNoHotkey = true;
        Program::CliDryRun = true;
        bool uiOk = false;
        std::wstring uiDetail;
        try {
            uiOk = RunUiSmokeTest(&uiDetail);
        } catch (...) {
            uiDetail = L"exception";
        }
        Program::CliNoHotkey = prevNo;
        Program::CliDryRun = prevDry;
        check(L"主界面构建冒烟（不显示窗口 / 不注册热键）", uiOk, uiDetail);
    } catch (...) {
        failed++;
        report.push_back(L"[FAIL] 自检异常");
    }

    std::wstring summary = Format(L"自检结果：%s（共 %d 项）", failed == 0 ? L"全部通过" : Format(L"%d 项失败", failed).c_str(),
                                  (int)report.size());
    report.push_back(summary);
    std::wstring all;
    for (const auto& line : report) all += line + L"\r\n";
    std::string utf8 = WideToUtf8(all);
    std::wstring rpath = Logger::Dir() + L"\\selftest.log";
    WriteWholeFile(rpath, utf8.data(), utf8.size());
    Logger::Info(summary);
    return failed == 0 ? 0 : 1;
}