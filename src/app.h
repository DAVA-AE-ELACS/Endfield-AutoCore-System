/*
 * 终末地集成工业辅助系统 BETA 3.0.0 —— C++ 中间层（程序逻辑）
 * 作者：大卫在塔卫二养鳄鱼
 * 该软件为开源项目
 */
#ifndef AP_APP_H
#define AP_APP_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <shellapi.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core_c.h"

namespace Program {
extern const wchar_t* const Version;   /* L"BETA 3.0.0" */
extern const wchar_t* const Author;    /* L"大卫在塔卫二养鳄鱼" */
extern const wchar_t* const RepoOwner; /* 参考项目说明 */
extern bool CliDryRun;                 /* --dry-run 强制演练模式 */
extern bool CliNoHotkey;               /* --no-hotkey 不注册全局热键 */
extern FILE* LogFile;                  /* 调试日志（selftest 用，可空） */
}  // namespace Program

/* 小工具 */
std::wstring Utf8ToWide(const std::string& s);
std::string WideToUtf8(const std::wstring& s);
std::wstring Format(const wchar_t* fmt, ...);
std::wstring LowerAscii(std::wstring s);
std::wstring UpperAscii(std::wstring s);
std::wstring TrimWs(const std::wstring& s);
std::wstring ExePath();
std::wstring ExeDir();

/* ------------------------------------------------------------------ */
/* 配置                                                                */
/* ------------------------------------------------------------------ */
struct Config {
    int holdMs = 1800;
    int intervalMs = 250;
    std::string pickupKey = "F";
    std::string hotkey = "F9";
    bool autoStart = false;
    bool escBeforeStart = false;
    bool sound = true;
    int soundVolume = 50;
    bool hotkeyGameOnly = true;
    bool startMinimized = false;
    bool notify = true;
    bool memoryTrim = true;
    int trimIntervalSec = 30;
    bool exitOnClose = false;
    int maxRounds = 0;
    bool preventSleep = false;
    bool autoPickup = true;
    bool autoCollect = false;
    bool autoChest = false;
    bool autoSkipStory = false;
    std::string ocrKeywords;             /* OCR 附加关键词（UTF-8，逗号分隔，可留空） */
    std::string itemMask = "7fffffffffffffffffffffffffffffff"; /* 自动拾取物品配置（127 项默认全选） */
    bool exploreGather = false;
    bool exploreOpen = false;
    bool exploreTouch = false;
    bool exploreView = false;
    bool exploreCollect = false;
    int pressCount = 10;
    bool devMode = true;
    bool dryRun = false;
    std::string theme = "light";         /* light / dark（Win11 风格深色，BETA） */
    std::string language = "zh-CN";      /* zh-CN / zh-TW / en-US */
    std::wstring loadedFrom;

    void ToC(ApConfigC* c) const;
    static Config FromC(const ApConfigC& c);
    static Config Defaults() { return Config(); }
};

std::wstring PickConfigPath();
Config LoadConfig();
Config LoadConfigExplicit(const std::wstring& path, bool writeIfMissing);
bool SaveConfig(const Config& cfg, const std::wstring& path);

/* ------------------------------------------------------------------ */
/* 日志                                                                */
/* ------------------------------------------------------------------ */
namespace Logger {
void Init();
const std::wstring& Dir();
const std::wstring& Path();
void Info(const std::wstring& msg);
void Warn(const std::wstring& msg);
void Error(const std::wstring& msg);
std::vector<std::wstring> ReadTail(int maxLines);
}  // namespace Logger

/* ------------------------------------------------------------------ */
/* 快捷键 / 开机自启                                                     */
/* ------------------------------------------------------------------ */
namespace Hotkeys {
int VirtualKey(const std::string& name);       /* F1..F12 -> VK, 否则 0 */
int KeyVirtualKey(const std::string& name);    /* F/E/Q/R/T/G/X/C -> VK, 否则 0 */
std::string KeyDisplayName(const std::string& name); /* 规范化，无效回退 "F" */
std::string UpperAsciiStr(const std::string& s);
}  // namespace Hotkeys

namespace Startup {
bool IsEnabled();
bool Enable();
bool Disable();
}  // namespace Startup

/* ------------------------------------------------------------------ */
/* 提示音                                                              */
/* ------------------------------------------------------------------ */
enum class CueKind { Start = AP_CUE_START, Stop = AP_CUE_STOP, Pause = AP_CUE_PAUSE, Resume = AP_CUE_RESUME };
namespace Cues {
void Play(CueKind kind, bool enabled, int volume);
int BuildWav(CueKind kind, int volume, std::vector<unsigned char>& out);
}  // namespace Cues

/* ------------------------------------------------------------------ */
/* Win32 原生封装                                                       */
/* ------------------------------------------------------------------ */
struct WindowInfo {
    bool found = false;
    HWND handle = nullptr;
    std::wstring title;
    std::wstring className;
    bool foreground = false;
    int width = 0;
    int height = 0;
    int processId = 0;
    std::wstring processName;
};

namespace Native {
constexpr UINT kModNoRepeat = 0x4000;
constexpr USHORT kVkF = 0x46;
constexpr USHORT kVkEscape = 0x1B;

bool KeyEvent(USHORT vk, bool keyUp);
bool MatchesGameWindow(HWND hwnd);
HWND FindGameWindow();
bool IsForeground(HWND hwnd);
bool IsGameOrWindowForeground(HWND ownWindow);
bool IsGameOrFullscreenForeground();
WindowInfo DescribeGameWindow();
void TrimWorkingSet();
}  // namespace Native

/* ------------------------------------------------------------------ */
/* 自动拾取控制器                                                       */
/* ------------------------------------------------------------------ */
class AutoPickupController {
public:
    enum RunState { Stopped = 0, Running = 1, Paused = 2 };

    AutoPickupController(const Config& config, bool dryRun);
    ~AutoPickupController();

    AutoPickupController(const AutoPickupController&) = delete;
    AutoPickupController& operator=(const AutoPickupController&) = delete;

    bool DryRun() const { return dryRun_.load(); }
    void SetDryRun(bool value) { dryRun_.store(value); }

    Config CurrentConfig() const;
    std::wstring CurrentConfigPath() const;
    void ApplyConfig(const Config& config);

    RunState State() const { return (RunState)state_.load(); }
    int StateSeq() const { return seq_.load(); }
    std::wstring PauseReason() const;
    int Rounds() const { return rounds_.load(); }
    int LastVisionUs() const { return visionUs_.load(); }
    int PromptHits() const { return promptHits_.load(); }
    int StorySkips() const { return storySkips_.load(); }
    double ElapsedSeconds() const;
    std::chrono::steady_clock::time_point StateSince() const;

    void Toggle();
    void Start();
    void Stop();
    void StopAndWait();

private:
    void WorkerLoop();
    bool WaitInterruptible(int ms);
    void SignalStop();
    void ReleaseKey(bool& keyDown, USHORT vk, const std::wstring& keyName);
    void SetPausedIfNeeded(const std::wstring& reason);
    void SetRunningIfPaused();
    void RecordDurationLocked();

    mutable std::mutex gate_;
    std::mutex waitMutex_;
    std::condition_variable cv_;
    std::thread worker_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> dryRun_{false};
    std::atomic<int> state_{Stopped};
    std::atomic<int> seq_{0};
    std::atomic<int> rounds_{0};
    std::atomic<int> visionUs_{0};
    std::atomic<int> promptHits_{0};
    std::atomic<int> storySkips_{0};
    Config config_;
    std::wstring pauseReason_;
    std::chrono::steady_clock::time_point stateSince_;
    std::chrono::steady_clock::time_point runStart_;
    long long lastDurationMs_ = 0;
};

/* 命令行 --selftest：无界面自检 */
int RunSelfTest();

#endif /* AP_APP_H */