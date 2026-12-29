/*
 * 终末地集成工业辅助系统 BETA 2.8.2 —— 界面 / 托盘层接口
 * 作者：大卫在塔卫二养鳄鱼
 * 该软件为开源项目
 */
#ifndef AP_UI_H
#define AP_UI_H

#include "app.h"

#include <atomic>
#include <chrono>
#include <functional>
#include <string>

class MainWindow;

class TrayApp {
public:
    TrayApp(AutoPickupController& ctrl, HINSTANCE hInst, const Config& config, bool smoke, HANDLE showEvent);
    ~TrayApp();

    TrayApp(const TrayApp&) = delete;
    TrayApp& operator=(const TrayApp&) = delete;

    MainWindow* Window() const { return window_; }
    AutoPickupController& Controller() { return ctrl_; }
    HINSTANCE Instance() const { return hInst_; }
    bool IsSmoke() const { return smoke_; }
    bool IsExiting() const { return exiting_.load(); }
    HANDLE ShowEvent() const { return showEvent_; }
    const std::string& EffectiveHotkey() const { return effectiveHotkey_; }

    /* MainWindow 调用 */
    void ToggleFromUi();
    void SetHotkeyFromUi(const std::string& hotkey);
    void SetPickupKeyFromUi(const std::string& key);
    void SetTimingFromUi(int holdMs, int intervalMs);
    void UpdateSettingsFromUi(const std::function<void(Config&)>& change);
    bool SetStartupFromUi(bool enable);
    void Notify(const std::wstring& text);
    void ShowBalloon(const std::wstring& text, DWORD infoFlags);
    void NotifyMinimizedToTray();
    void TestSoundFromUi();
    void ClearLogFile();
    void OpenConfigFile();
    void OpenLogFile();
    void OpenLogDirectory();
    void ShowMainWindow();
    void OnSecondInstanceLaunch();
    void ShowLogWindow();
    void ExitApp();
    void RequestQuitFromTray();

    /* 窗口消息转发 */
    void OnStateTick();
    void OnHotkeyPressed();
    void OnTrayMessage(LPARAM lparam);
    void OnWindowDestroyed();

private:
    void ShowTrayMenu();
    void OnTrayMenuCommand(int cmd);
    void ApplyHotkey(const Config& cfg, bool announce);
    void ApplySettings(const Config& next);
    void ApplyAndSave(const Config& next);
    void ReloadConfig(bool announce);
    void UpdateVisual(AutoPickupController::RunState s);
    void UpdateTooltip(AutoPickupController::RunState s, int rounds, const std::wstring& reason);
    HICON MakeStateIcon(int state);
    void EnsureTrayIcon();
    void RemoveTrayIcon();

    AutoPickupController& ctrl_;
    HINSTANCE hInst_;
    MainWindow* window_ = nullptr;
    HANDLE showEvent_ = nullptr;
    std::thread listener_;
    std::atomic<bool> exiting_{false};
    bool smoke_ = false;
    bool hotkeyRegistered_ = false;
    std::string effectiveHotkey_;
    HICON icons_[3] = {nullptr, nullptr, nullptr};
    std::wstring lastTooltip_;
    int lastSeq_ = -1;
    AutoPickupController::RunState lastState_ = AutoPickupController::Stopped;
    int lastVisualState_ = -1;
    std::chrono::steady_clock::time_point lastTrim_{};
    NOTIFYICONDATAW nid_{};
    bool trayAdded_ = false;
};

/* 供 --selftest 做不显示窗口的主界面构建冒烟测试 */
bool RunUiSmokeTest(std::wstring* detail);

#endif /* AP_UI_H */