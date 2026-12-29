/*
 * 终末地集成工业辅助系统 BETA 3.0.0 —— Windows 内置 OCR（WinRT）封装实现
 * 作者：大卫在塔卫二养鳄鱼
 * 该软件为开源项目
 *
 * 直接使用 WinRT ABI（不依赖 C++/WinRT 头文件），MinGW 也能编译。
 * 只用到的接口：
 *   Windows.Globalization.Language
 *   Windows.Storage.Streams.Buffer / IBufferByteAccess
 *   Windows.Graphics.Imaging.SoftwareBitmap
 *   Windows.Media.Ocr.OcrEngine / OcrResult
 */
#include "ocr_winrt.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#ifndef NTDDI_VERSION
#define NTDDI_VERSION 0x0A000000 /* Windows 10，启用 robuffer.h 的 IBufferByteAccess 定义 */
#endif
#include <windows.h>
#include <roapi.h>
#include <hstring.h>
#include <winstring.h>
#include <inspectable.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>

/* 上面注释说明：MinGW 自带 windows.graphics.imaging.h 等头文件，直接使用它们更可靠。 */
#include <windows.foundation.h>
#include <windows.storage.streams.h>
#include <windows.graphics.imaging.h>
#include <windows.globalization.h>
#include <robuffer.h>
#include <wrl/client.h>

namespace {

using Microsoft::WRL::ComPtr;

/* ---- 手工补充 MinGW 缺失的 windows.media.ocr.h 接口 ---- */
struct IOcrResult : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Lines(void** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_TextAngle(void** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Text(HSTRING* value) = 0;
};

struct IOcrEngine : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE RecognizeAsync(::ABI::Windows::Graphics::Imaging::ISoftwareBitmap* bitmap,
                                                     void** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RecognizerLanguage(void** value) = 0;
};

struct IOcrEngineStatics : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_MaxImageDimension(UINT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AvailableRecognizerLanguages(void** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsLanguageSupported(::ABI::Windows::Globalization::ILanguage* language,
                                                          boolean* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryCreateFromLanguage(::ABI::Windows::Globalization::ILanguage* language,
                                                            IOcrEngine** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryCreateFromUserProfileLanguages(IOcrEngine** value) = 0;
};

struct IAsyncInfoLite : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Id(UINT32* id) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Status(int* status) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ErrorCode(HRESULT* error) = 0;
    virtual HRESULT STDMETHODCALLTYPE Cancel() = 0;
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;
};

struct IAsyncOperationLite : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE put_Completed(void* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(void** handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(void** results) = 0;
};

constexpr GUID kIID_ILanguageFactory = {0x9b0252ac, 0x0c27, 0x44f8, {0xb7, 0x92, 0x97, 0x93, 0xfb, 0x66, 0xc6, 0x3e}};
constexpr GUID kIID_IBufferFactory = {0x71af914d, 0xc10f, 0x484b, {0xbc, 0x50, 0x14, 0xbc, 0x62, 0x3b, 0x3a, 0x27}};
constexpr GUID kIID_ISoftwareBitmapStatics = {0xdf0385db, 0x672f, 0x4a9d, {0x80, 0x6e, 0xc2, 0x44, 0x2f, 0x34, 0x3e, 0x86}};
constexpr GUID kIID_IOcrEngineStatics = {0x5bffa85a, 0x3384, 0x3540, {0x99, 0x40, 0x69, 0x91, 0x20, 0xd4, 0x28, 0xa8}};
constexpr GUID kIID_IAsyncInfo = {0x00000036, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};

struct EngineState {
    bool attempted = false;
    bool ok = false;
    bool roInited = false;
    std::wstring err;
    ComPtr<IOcrEngine> engine;
    ComPtr<ABI::Windows::Storage::Streams::IBufferFactory> bufferFactory;
    ComPtr<ABI::Windows::Graphics::Imaging::ISoftwareBitmapStatics> bitmapStatics;
};

std::mutex g_mutex;
EngineState g_state;

template <typename T>
void SafeRelease(T*& p)
{
    if (p) {
        p->Release();
        p = nullptr;
    }
}

HRESULT Activate(const wchar_t* cls, REFIID iid, void** out)
{
    HSTRING hs = nullptr;
    UINT32 len = (UINT32)wcslen(cls);
    HRESULT hr = WindowsCreateString(cls, len, &hs);
    if (FAILED(hr)) return hr;
    hr = RoGetActivationFactory(hs, iid, out);
    WindowsDeleteString(hs);
    return hr;
}

std::wstring HResultHex(HRESULT hr)
{
    wchar_t buf[32];
    swprintf(buf, 32, L"0x%08lX", (unsigned long)hr);
    return buf;
}

bool InitLocked(std::wstring* err)
{
    EngineState& st = g_state;
    if (st.attempted) {
        if (err && !st.ok) *err = st.err;
        return st.ok;
    }
    st.attempted = true;
    st.ok = false;

    HRESULT hr = RoInitialize(RO_INIT_MULTITHREADED);
    if (SUCCEEDED(hr)) {
        st.roInited = true;
    } else if (hr == RPC_E_CHANGED_MODE) {
        /* 线程已初始化为 STA：仍可使用 WinRT 激活工厂，不需要 RoUninitialize。 */
    } else {
        st.err = L"WinRT 初始化失败（" + HResultHex(hr) + L"）";
        if (err) *err = st.err;
        return false;
    }

    /* 1. 缓冲区工厂与位图工厂 */
    hr = Activate(L"Windows.Storage.Streams.Buffer", kIID_IBufferFactory, (void**)st.bufferFactory.GetAddressOf());
    if (FAILED(hr) || !st.bufferFactory) {
        st.err = L"无法创建 Buffer 工厂（" + HResultHex(hr) + L"）";
        if (err) *err = st.err;
        return false;
    }
    hr = Activate(L"Windows.Graphics.Imaging.SoftwareBitmap", kIID_ISoftwareBitmapStatics,
                  (void**)st.bitmapStatics.GetAddressOf());
    if (FAILED(hr) || !st.bitmapStatics) {
        st.err = L"无法创建 SoftwareBitmap 工厂（" + HResultHex(hr) + L"）";
        if (err) *err = st.err;
        return false;
    }

    /* 2. OCR 引擎工厂 */
    ComPtr<IOcrEngineStatics> statics;
    hr = Activate(L"Windows.Media.Ocr.OcrEngine", kIID_IOcrEngineStatics, (void**)statics.GetAddressOf());
    if (FAILED(hr) || !statics) {
        st.err = L"系统不支持 Windows OCR（" + HResultHex(hr) + L"）";
        if (err) *err = st.err;
        return false;
    }

    /* 3. 创建中文（简体）OCR 引擎；优先指定语言，其次用户配置语言 */
    ComPtr<ABI::Windows::Globalization::ILanguageFactory> langFactory;
    hr = Activate(L"Windows.Globalization.Language", kIID_ILanguageFactory, (void**)langFactory.GetAddressOf());
    if (SUCCEEDED(hr) && langFactory) {
        HSTRING tag = nullptr;
        if (SUCCEEDED(WindowsCreateString(L"zh-Hans-CN", 11, &tag))) {
            ABI::Windows::Globalization::ILanguage* lang = nullptr;
            hr = langFactory->CreateLanguage(tag, &lang);
            WindowsDeleteString(tag);
            if (SUCCEEDED(hr) && lang) {
                IOcrEngine* eng = nullptr;
                hr = statics->TryCreateFromLanguage(lang, &eng);
                if (SUCCEEDED(hr) && eng) st.engine.Attach(eng);
                else if (eng) eng->Release();
                lang->Release();
            }
        }
    }
    if (!st.engine) {
        IOcrEngine* eng = nullptr;
        hr = statics->TryCreateFromUserProfileLanguages(&eng);
        if (SUCCEEDED(hr) && eng) st.engine.Attach(eng);
    }
    if (!st.engine) {
        st.err = L"系统未安装中文 OCR 语言包：请在「设置 → 时间和语言 → 语言和区域」为简体中文安装 OCR 组件，或运行 PowerShell：Add-WindowsCapability -Online -Name Language.OCR~~~zh-CN~0.0.1.0";
        if (err) *err = st.err;
        return false;
    }

    st.ok = true;
    if (err) err->clear();
    return true;
}

}  // namespace

namespace Ocr {

bool Init(std::wstring* err)
{
    std::lock_guard<std::mutex> lk(g_mutex);
    return InitLocked(err);
}

bool Ready()
{
    std::lock_guard<std::mutex> lk(g_mutex);
    return g_state.ok;
}

bool RecognizeBgra(const uint8_t* bgra, int w, int h, std::wstring& outText, double* elapsedMs)
{
    outText.clear();
    if (!bgra || w <= 0 || h <= 0) return false;
    auto t0 = std::chrono::steady_clock::now();

    std::lock_guard<std::mutex> lk(g_mutex);
    if (!g_state.attempted) {
        std::wstring err;
        if (!InitLocked(&err)) return false;
    }
    if (!g_state.ok || !g_state.engine) return false;

    const UINT32 bytes = (UINT32)((size_t)w * (size_t)h * 4);
    ComPtr<ABI::Windows::Storage::Streams::IBuffer> buffer;
    HRESULT hr = g_state.bufferFactory->Create(bytes, &buffer);
    if (FAILED(hr) || !buffer) return false;
    buffer->put_Length(bytes);

    ComPtr<Windows::Storage::Streams::IBufferByteAccess> byteAccess;
    hr = buffer.As(&byteAccess);
    if (FAILED(hr) || !byteAccess) return false;
    byte* raw = nullptr;
    hr = byteAccess->Buffer(&raw);
    if (FAILED(hr) || !raw) return false;
    /* GDI 截出的 32 位 DIB 的 Alpha 字节为 0，这里统一强制为不透明，避免位图被判为全透明。 */
    {
        const size_t pixels = (size_t)w * (size_t)h;
        for (size_t i = 0; i < pixels; i++) {
            raw[i * 4 + 0] = bgra[i * 4 + 0];
            raw[i * 4 + 1] = bgra[i * 4 + 1];
            raw[i * 4 + 2] = bgra[i * 4 + 2];
            raw[i * 4 + 3] = 255;
        }
    }
    byteAccess.Reset();

    ComPtr<ABI::Windows::Graphics::Imaging::ISoftwareBitmap> bitmap;
    hr = g_state.bitmapStatics->CreateCopyFromBuffer(buffer.Get(), ABI::Windows::Graphics::Imaging::BitmapPixelFormat_Bgra8,
                                                     w, h, &bitmap);
    if (FAILED(hr) || !bitmap) return false;

    IAsyncOperationLite* op = nullptr;
    hr = g_state.engine->RecognizeAsync(bitmap.Get(), (void**)&op);
    if (FAILED(hr) || !op) return false;

    IAsyncInfoLite* info = nullptr;
    hr = op->QueryInterface(kIID_IAsyncInfo, (void**)&info);
    if (FAILED(hr) || !info) {
        op->Release();
        return false;
    }

    /* WinRT 异步调用：轮询状态，超时 800ms 则取消。 */
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(800);
    int status = 0;
    for (;;) {
        hr = info->get_Status(&status);
        if (FAILED(hr)) break;
        if (status != 0) break; /* 0 = Started */
        if (std::chrono::steady_clock::now() >= deadline) {
            info->Cancel();
            status = -1;
            break;
        }
        Sleep(1);
    }
    info->Release();

    bool ok = false;
    if (SUCCEEDED(hr) && status == 1) { /* 1 = Completed */
        IOcrResult* result = nullptr;
        hr = op->GetResults((void**)&result);
        if (SUCCEEDED(hr) && result) {
            HSTRING text = nullptr;
            hr = result->get_Text(&text);
            if (SUCCEEDED(hr) && text) {
                UINT32 len = 0;
                PCWSTR rawText = WindowsGetStringRawBuffer(text, &len);
                if (rawText && len > 0) outText.assign(rawText, len);
                WindowsDeleteString(text);
                ok = true;
            }
            result->Release();
        }
    }
    op->Release();

    if (ok && elapsedMs) {
        *elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }
    return ok;
}

void Shutdown()
{
    std::lock_guard<std::mutex> lk(g_mutex);
    EngineState& st = g_state;
    st.engine.Reset();
    st.bufferFactory.Reset();
    st.bitmapStatics.Reset();
    bool ro = st.roInited;
    st.roInited = false;
    st.ok = false;
    st.attempted = false;
    st.err.clear();
    if (ro) RoUninitialize();
}

}  // namespace Ocr