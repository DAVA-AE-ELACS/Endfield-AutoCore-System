/*
 * 终末地集成工业辅助系统 BETA 3.0.0 —— Windows 内置 OCR（WinRT）封装
 * 作者：大卫在塔卫二养鳄鱼
 * 该软件为开源项目
 *
 * 不打包任何模型文件，直接调用 Windows 10/11 自带的 Windows.Media.Ocr
 * 中文引擎（需要系统已安装「中文(简体)」OCR 语言组件）。
 * 输入一帧 BGRA 画面，输出识别出的全部文字（可能带空格/换行）。
 */
#ifndef AP_OCR_WINRT_H
#define AP_OCR_WINRT_H

#include <cstdint>
#include <string>

namespace Ocr {
/* 在当前线程初始化 OCR 引擎；失败时 err 说明原因。重复调用安全。 */
bool Init(std::wstring* err);
/* 识别一帧 BGRA（w*h*4 字节）画面中的文字；成功返回 true。 */
bool RecognizeBgra(const uint8_t* bgra, int w, int h, std::wstring& outText,
                   double* elapsedMs = nullptr);
/* 释放 OCR 引擎并平衡本线程的 WinRT 初始化。 */
void Shutdown();
bool Ready();
}  // namespace Ocr

#endif  // AP_OCR_WINRT_H