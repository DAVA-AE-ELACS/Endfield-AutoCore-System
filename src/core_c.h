/*
 * 终末地集成工业辅助系统 BETA 3.0.0 —— C 语言核心模块
 * 作者：大卫在塔卫二养鳄鱼
 * 该软件为开源项目
 *
 * 这里放纯 C（C11）实现的热点/无依赖逻辑：
 *   1. 配置结构、默认值、INI 解析与序列化
 *   2. 快捷键 / 拾取键虚拟键码映射
 *   3. 状态提示音 WAV 的实时合成（不依赖任何外部音频文件）
 * C++ 侧（app.cpp / ui.cpp）通过 extern "C" 调用这些接口。
 */
#ifndef AP_CORE_C_H
#define AP_CORE_C_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ApConfigC {
    int holdMs;
    int intervalMs;
    char pickupKey[8];
    char hotkey[8];
    int autoStart;
    int escBeforeStart;
    int sound;
    int soundVolume;
    int hotkeyGameOnly;
    int startMinimized;
    int notify;
    int memoryTrim;
    int trimIntervalSec;
    int exitOnClose;
    int maxRounds;
    int preventSleep;
    int autoPickup;
    int autoCollect;
    int autoChest;
    int autoSkipStory;
    char ocrKeywords[256];   /* OCR 附加关键词（UTF-8，逗号分隔，可留空） */
    char itemMask[40];       /* 自动拾取物品配置选中位图（32 位十六进制） */
    int exploreGather;       /* 综合探索：采集 */
    int exploreOpen;         /* 综合探索：打开 */
    int exploreTouch;        /* 综合探索：触碰 */
    int exploreView;         /* 综合探索：查看 */
    int exploreCollect;      /* 综合探索：收集 */
    int pressCount;
    int devMode;
    int dryRun;
    char theme[16];          /* 界面主题：light / dark */
    char language[16];       /* 界面语言：zh-CN / zh-TW / en-US */
} ApConfigC;

/* 填充默认配置（与 BETA 2.0 的默认值完全一致）。 */
void ap_config_defaults(ApConfigC* cfg);

/* 解析一整份 INI 文本。cfg 会先被重置为默认值；warn 收集解析警告（UTF-8）。
 * 返回值：解析警告条数。 */
int ap_config_parse(const char* text, ApConfigC* cfg, char* warn, size_t warnCap);

/* 序列化为 INI 文本（UTF-8，不带 BOM）。返回值：写入的字节数（不含结尾 NUL），
 * 空间不足时返回 -1。 */
int ap_config_serialize(const ApConfigC* cfg, char* out, size_t cap, size_t* outLen);

/* 全局快捷键名（F1 ~ F12，忽略大小写）→ 虚拟键码；无效返回 0。 */
unsigned short ap_hotkey_vk(const char* name);

/* 拾取键名（F / E / Q / R / T / G / X / C，忽略大小写）→ 虚拟键码；无效返回 0。 */
unsigned short ap_pickup_key_vk(const char* name);

/* 规范化拾取键名并写入 out（无效时回退为 "F"）。 */
void ap_pickup_key_normalize(const char* in, char* out, size_t cap);

/* 状态提示音种类 */
#define AP_CUE_START  0
#define AP_CUE_STOP   1
#define AP_CUE_PAUSE  2
#define AP_CUE_RESUME 3

/* 合成提示音 WAV（22050Hz / 16bit / 单声道）。
 * 返回写入 out 的字节数；out 容量不足返回 0。volume 0~100。 */
int ap_build_cue_wav(int kind, int volume, unsigned char* out, int cap);

/* 给定提示音种类时 WAV 的预期字节数（供调用方分配缓冲区）。 */
int ap_cue_wav_expected_size(int kind);

/* ------------------------------------------------------------------ */
/* 轻量视觉识别核心（C11，纯内存计算，无外部依赖）                      */
/* ------------------------------------------------------------------ */
#define AP_VISION_W 320
#define AP_VISION_H 180

typedef struct ApVisionResult {
    int hasHud;            /* 探索界面 HUD 存在（底部血条等） */
    int hasPrompt;         /* 检测到交互提示（右侧/中下提示面板） */
    int hasLetterbox;      /* 上下黑边（过场/剧情特征） */
    int sceneDark;         /* 整帧接近全黑（加载/切场景，不触发跳过） */
    int hudScore;          /* 0..100 */
    int promptCenterScore; /* 0..100 */
    int promptRightScore;  /* 0..100 */
    int edgeCount;         /* 提示 ROI 中的强边缘总数（调试用） */
    int cyanCount;         /* 底部血条青色像素数（调试用） */
} ApVisionResult;

/* 分析一帧 32 位 BGRA 画面（从上到下），输出识别结果。 */
void ap_vision_analyze_bgra(const unsigned char* bgra, int w, int h, ApVisionResult* out);

#ifdef __cplusplus
}
#endif

#endif /* AP_CORE_C_H */