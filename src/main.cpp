/*
 * 终末地集成工业辅助系统 BETA 3.0.0 —— 程序入口
 * 作者：大卫在塔卫二养鳄鱼
 * 该软件为开源项目
 */
#include "app.h"
#include "ui.h"

#include <shellapi.h>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int)
{
    bool startNow = false, dryRun = false, noHotkey = false, selfTest = false;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; i++) {
        std::wstring a = LowerAscii(TrimWs(argv[i]));
        if (a == L"--start") startNow = true;
        else if (a == L"--dry-run") dryRun = true;
        else if (a == L"--no-hotkey") noHotkey = true;
        else if (a == L"--selftest") selfTest = true;
    }
    if (argv) LocalFree(argv);

    if (selfTest) return RunSelfTest();

    Program::CliDryRun = dryRun;
    Program::CliNoHotkey = noHotkey;

    /* 单实例：与 1.0（AutoPickup_Endfield）、2.0（AutoPickup_Endfield_Beta2）隔离，可并存 */
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\AutoPickup_Endfield_Beta300");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HANDLE ev = OpenEventW(EVENT_MODIFY_STATE, FALSE, L"Local\\AutoPickup_Endfield_Beta300_Show");
        if (ev) {
            SetEvent(ev);
            CloseHandle(ev);
        }
        CloseHandle(mutex);
        return 0;
    }

    Logger::Init();
    Config config = LoadConfig();
    bool effectiveDryRun = dryRun || config.dryRun;
    Logger::Info(Format(L"程序启动 %s（作者：%s，C/C++ 原生版）%s", Program::Version, Program::Author,
                        effectiveDryRun ? L"（演练模式：只识别、不发送任何按键）" : L""));

    HANDLE showEvent = CreateEventW(nullptr, FALSE, FALSE, L"Local\\AutoPickup_Endfield_Beta300_Show");
    {
        AutoPickupController controller(config, effectiveDryRun);
        {
            TrayApp app(controller, hInstance, config, false, showEvent);
            if (startNow || config.autoStart) {
                controller.Toggle();
                app.OnStateTick();
            }
            MSG msg;
            while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        controller.StopAndWait();
    }
    if (showEvent) CloseHandle(showEvent);
    if (mutex) {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    Logger::Info(L"程序退出");
    return 0;
}