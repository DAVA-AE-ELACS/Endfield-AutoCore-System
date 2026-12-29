/*
 * 终末地集成工业辅助系统 BETA 3.0.0 —— C 语言核心模块实现（C11）
 * 作者：大卫在塔卫二养鳄鱼
 * 该软件为开源项目
 */
#include "core_c.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* 小工具                                                              */
/* ------------------------------------------------------------------ */

static void ap_copy(char* dst, size_t cap, const char* src)
{
    if (!dst || cap == 0) return;
    if (!src) src = "";
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static char* ap_trim(char* s)
{
    if (!s) return s;
    while (*s && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
    return s;
}

static int ap_ieq(const char* a, const char* b)
{
    if (!a || !b) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int ap_clamp(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int ap_parse_int(const char* s, int* out)
{
    if (!s || !*s) return 0;
    char* end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s) return 0;
    while (*end && isspace((unsigned char)*end)) end++;
    if (*end != '\0') return 0;
    *out = (int)v;
    return 1;
}

static int ap_parse_bool(const char* s)
{
    return ap_ieq(s, "true") || ap_ieq(s, "1");
}

static void ap_warn_append(char* warn, size_t cap, int* count, const char* fmt, ...)
{
    if (count) (*count)++;
    if (!warn || cap == 0) return;
    size_t used = strlen(warn);
    if (used + 2 >= cap) return;
    if (used > 0) {
        warn[used++] = ';';
        warn[used++] = ' ';
        warn[used] = '\0';
    }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(warn + used, cap - used, fmt, ap);
    va_end(ap);
}

/* ------------------------------------------------------------------ */
/* 快捷键 / 拾取键映射                                                  */
/* ------------------------------------------------------------------ */

unsigned short ap_hotkey_vk(const char* name)
{
    if (!name) return 0;
    char buf[16];
    ap_copy(buf, sizeof(buf), name);
    char* s = ap_trim(buf);
    if (s[0] != 'F' && s[0] != 'f') return 0;
    if (s[1] == '\0') return 0;
    int idx = 0;
    if (!ap_parse_int(s + 1, &idx)) return 0;
    if (idx < 1 || idx > 12) return 0;
    return (unsigned short)(0x70 + idx - 1);
}

unsigned short ap_pickup_key_vk(const char* name)
{
    if (!name) return 0;
    char buf[16];
    ap_copy(buf, sizeof(buf), name);
    char* s = ap_trim(buf);
    if (strlen(s) != 1) return 0;
    switch (toupper((unsigned char)s[0])) {
    case 'F': return 0x46;
    case 'E': return 0x45;
    case 'Q': return 0x51;
    case 'R': return 0x52;
    case 'T': return 0x54;
    case 'G': return 0x47;
    case 'X': return 0x58;
    case 'C': return 0x43;
    default: return 0;
    }
}

void ap_pickup_key_normalize(const char* in, char* out, size_t cap)
{
    if (!out || cap == 0) return;
    char buf[16];
    ap_copy(buf, sizeof(buf), in);
    char* s = ap_trim(buf);
    if (ap_pickup_key_vk(s) != 0) {
        out[0] = (char)toupper((unsigned char)s[0]);
        out[1] = '\0';
    } else {
        ap_copy(out, cap, "F");
    }
}

/* ------------------------------------------------------------------ */
/* 默认配置 / INI 解析 / 序列化                                          */
/* ------------------------------------------------------------------ */

void ap_config_defaults(ApConfigC* cfg)
{
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->holdMs = 1800;
    cfg->intervalMs = 250;
    ap_copy(cfg->pickupKey, sizeof(cfg->pickupKey), "F");
    ap_copy(cfg->hotkey, sizeof(cfg->hotkey), "F9");
    cfg->autoStart = 0;
    cfg->escBeforeStart = 0;
    cfg->sound = 1;
    cfg->soundVolume = 50;
    cfg->hotkeyGameOnly = 1;
    cfg->startMinimized = 0;
    cfg->notify = 1;
    cfg->memoryTrim = 1;
    cfg->trimIntervalSec = 30;
    cfg->exitOnClose = 0;
    cfg->maxRounds = 0;
    cfg->preventSleep = 0;
    cfg->autoPickup = 1;
    cfg->autoCollect = 0;
    cfg->autoChest = 0;
    cfg->autoSkipStory = 0;
    cfg->ocrKeywords[0] = '\0';
    ap_copy(cfg->itemMask, sizeof(cfg->itemMask), "7fffffffffffffffffffffffffffffff");
    cfg->exploreGather = 0;
    cfg->exploreOpen = 0;
    cfg->exploreTouch = 0;
    cfg->exploreView = 0;
    cfg->exploreCollect = 0;
    cfg->pressCount = 10;
    cfg->devMode = 1;
    cfg->dryRun = 0;
    ap_copy(cfg->theme, sizeof(cfg->theme), "light");
    ap_copy(cfg->language, sizeof(cfg->language), "zh-CN");
}

int ap_config_parse(const char* text, ApConfigC* cfg, char* warn, size_t warnCap)
{
    int warnCount = 0;
    if (!cfg) return 0;
    ap_config_defaults(cfg);
    if (warn && warnCap > 0) warn[0] = '\0';
    if (!text) return 0;

    const char* p = text;
    /* 跳过 UTF-8 BOM */
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;

    char line[1024];
    while (*p) {
        const char* nl = p;
        while (*nl && *nl != '\n' && *nl != '\r') nl++;
        size_t len = (size_t)(nl - p);
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        /* 前进到下一行 */
        while (*nl == '\r' || *nl == '\n') {
            nl++;
            if (nl[-1] == '\n') break;
        }
        p = nl;

        char* s = ap_trim(line);
        if (*s == '\0' || *s == ';' || *s == '#' || *s == '[') continue;
        char* eq = strchr(s, '=');
        if (!eq || eq == s) continue;
        *eq = '\0';
        char* key = ap_trim(s);
        char* value = ap_trim(eq + 1);

        if (ap_ieq(key, "HoldMs")) {
            int v;
            if (ap_parse_int(value, &v)) cfg->holdMs = ap_clamp(v, 200, 10000);
            else ap_warn_append(warn, warnCap, &warnCount, "配置 HoldMs 无效，使用默认值 1800");
        } else if (ap_ieq(key, "IntervalMs")) {
            int v;
            if (ap_parse_int(value, &v)) cfg->intervalMs = ap_clamp(v, 100, 5000);
            else ap_warn_append(warn, warnCap, &warnCount, "配置 IntervalMs 无效，使用默认值 250");
        } else if (ap_ieq(key, "PickupKey")) {
            if (ap_pickup_key_vk(value) != 0) {
                ap_pickup_key_normalize(value, cfg->pickupKey, sizeof(cfg->pickupKey));
            } else {
                ap_warn_append(warn, warnCap, &warnCount, "配置 PickupKey 无效（仅支持 F/E/Q/R/T/G/X/C），使用默认值 F");
                ap_copy(cfg->pickupKey, sizeof(cfg->pickupKey), "F");
            }
        } else if (ap_ieq(key, "Hotkey")) {
            if (ap_ieq(value, "NONE")) {
                ap_copy(cfg->hotkey, sizeof(cfg->hotkey), "NONE");
            } else if (ap_hotkey_vk(value) != 0) {
                char up[16];
                ap_copy(up, sizeof(up), value);
                for (char* q = up; *q; q++) *q = (char)toupper((unsigned char)*q);
                ap_copy(cfg->hotkey, sizeof(cfg->hotkey), up);
            } else {
                ap_warn_append(warn, warnCap, &warnCount, "配置 Hotkey 无效（仅支持 F1 ~ F12 或 NONE），使用默认值 F9");
                ap_copy(cfg->hotkey, sizeof(cfg->hotkey), "F9");
            }
        } else if (ap_ieq(key, "AutoStart")) {
            cfg->autoStart = ap_parse_bool(value);
        } else if (ap_ieq(key, "EscBeforeStart")) {
            cfg->escBeforeStart = ap_parse_bool(value);
        } else if (ap_ieq(key, "Sound")) {
            cfg->sound = ap_parse_bool(value);
        } else if (ap_ieq(key, "SoundVolume")) {
            int v;
            if (ap_parse_int(value, &v)) cfg->soundVolume = ap_clamp(v, 0, 100);
        } else if (ap_ieq(key, "HotkeyGameOnly")) {
            cfg->hotkeyGameOnly = ap_parse_bool(value);
        } else if (ap_ieq(key, "StartMinimized")) {
            cfg->startMinimized = ap_parse_bool(value);
        } else if (ap_ieq(key, "Notify")) {
            cfg->notify = ap_parse_bool(value);
        } else if (ap_ieq(key, "MemoryTrim")) {
            cfg->memoryTrim = ap_parse_bool(value);
        } else if (ap_ieq(key, "TrimIntervalSec")) {
            int v;
            if (ap_parse_int(value, &v)) cfg->trimIntervalSec = ap_clamp(v, 5, 600);
        } else if (ap_ieq(key, "ExitOnClose")) {
            cfg->exitOnClose = ap_parse_bool(value);
        } else if (ap_ieq(key, "MaxRounds")) {
            int v;
            if (ap_parse_int(value, &v)) cfg->maxRounds = ap_clamp(v, 0, 9999);
            else ap_warn_append(warn, warnCap, &warnCount, "配置 MaxRounds 无效，使用默认值 0（无限）");
        } else if (ap_ieq(key, "PreventSleep")) {
            cfg->preventSleep = ap_parse_bool(value);
        } else if (ap_ieq(key, "AutoPickup")) {
            cfg->autoPickup = ap_parse_bool(value);
        } else if (ap_ieq(key, "AutoCollect")) {
            cfg->autoCollect = ap_parse_bool(value);
        } else if (ap_ieq(key, "AutoChest")) {
            cfg->autoChest = ap_parse_bool(value);
        } else if (ap_ieq(key, "AutoSkipStory")) {
            cfg->autoSkipStory = ap_parse_bool(value);
        } else if (ap_ieq(key, "OcrKeywords")) {
            ap_copy(cfg->ocrKeywords, sizeof(cfg->ocrKeywords), value);
        } else if (ap_ieq(key, "ItemMask")) {
            ap_copy(cfg->itemMask, sizeof(cfg->itemMask), value);
            for (int i = 0; i < 32; ++i) {
                char c = cfg->itemMask[i];
                if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
                    ap_copy(cfg->itemMask, sizeof(cfg->itemMask), "7fffffffffffffffffffffffffffffff");
                    break;
                }
            }
            cfg->itemMask[32] = '\0';
        } else if (ap_ieq(key, "ExploreGather")) {
            cfg->exploreGather = ap_parse_bool(value);
        } else if (ap_ieq(key, "ExploreOpen")) {
            cfg->exploreOpen = ap_parse_bool(value);
        } else if (ap_ieq(key, "ExploreTouch")) {
            cfg->exploreTouch = ap_parse_bool(value);
        } else if (ap_ieq(key, "ExploreView")) {
            cfg->exploreView = ap_parse_bool(value);
        } else if (ap_ieq(key, "ExploreCollect")) {
            cfg->exploreCollect = ap_parse_bool(value);
        } else if (ap_ieq(key, "PressCount")) {
            int v;
            if (ap_parse_int(value, &v)) cfg->pressCount = ap_clamp(v, 1, 30);
            else ap_warn_append(warn, warnCap, &warnCount, "配置 PressCount 无效，使用默认值 10");
        } else if (ap_ieq(key, "DevMode")) {
            cfg->devMode = ap_parse_bool(value);
        } else if (ap_ieq(key, "DryRun")) {
            cfg->dryRun = ap_parse_bool(value);
        } else if (ap_ieq(key, "Theme")) {
            if (ap_ieq(value, "dark")) ap_copy(cfg->theme, sizeof(cfg->theme), "dark");
            else ap_copy(cfg->theme, sizeof(cfg->theme), "light");
        } else if (ap_ieq(key, "Language")) {
            if (ap_ieq(value, "en-US")) ap_copy(cfg->language, sizeof(cfg->language), "en-US");
            else if (ap_ieq(value, "zh-TW")) ap_copy(cfg->language, sizeof(cfg->language), "zh-TW");
            else ap_copy(cfg->language, sizeof(cfg->language), "zh-CN");
        }
    }
    return warnCount;
}

typedef struct ApOut {
    char* buf;
    size_t cap;
    size_t used;
    int overflow;
} ApOut;

static void ap_out_str(ApOut* o, const char* s)
{
    size_t n = strlen(s);
    if (o->used + n + 1 > o->cap) {
        o->overflow = 1;
        return;
    }
    memcpy(o->buf + o->used, s, n);
    o->used += n;
    o->buf[o->used] = '\0';
}

static void ap_out_fmt(ApOut* o, const char* fmt, ...)
{
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n >= sizeof(tmp)) n = (int)sizeof(tmp) - 1;
    tmp[n] = '\0';
    ap_out_str(o, tmp);
}

static const char* ap_b(const int v) { return v ? "true" : "false"; }

int ap_config_serialize(const ApConfigC* cfg, char* out, size_t cap, size_t* outLen)
{
    if (!cfg || !out || cap == 0) return -1;
    ApOut o;
    o.buf = out;
    o.cap = cap;
    o.used = 0;
    o.overflow = 0;
    out[0] = '\0';

    ap_out_str(&o, "; 终末地集成工业辅助系统 BETA 3.0.0 配置文件（作者：大卫在塔卫二养鳄鱼）\r\n");
    ap_out_str(&o, "; 可在此修改，或在主界面 / 托盘菜单中修改\r\n");
    ap_out_str(&o, "[auto-pickup]\r\n");
    ap_out_str(&o, "; 每轮长按拾取键的时长，单位毫秒（200 ~ 10000）\r\n");
    ap_out_fmt(&o, "HoldMs=%d\r\n", cfg->holdMs);
    ap_out_str(&o, "; 两轮之间的等待时间，单位毫秒（100 ~ 5000）\r\n");
    ap_out_fmt(&o, "IntervalMs=%d\r\n", cfg->intervalMs);
    ap_out_str(&o, "; 长按的拾取键：F / E / Q / R / T / G / X / C（默认 F）\r\n");
    ap_out_fmt(&o, "PickupKey=%s\r\n", cfg->pickupKey);
    ap_out_str(&o, "; 全局开关快捷键：F1 ~ F12，或 NONE 表示不注册快捷键\r\n");
    ap_out_fmt(&o, "Hotkey=%s\r\n", cfg->hotkey);
    ap_out_str(&o, "; 程序启动后是否立即开始自动拾取（true / false）\r\n");
    ap_out_fmt(&o, "AutoStart=%s\r\n", ap_b(cfg->autoStart));
    ap_out_str(&o, "; 开始前是否先按一次 Esc 返回大世界（从协议终端 / 档案界面启动时用，true / false）\r\n");
    ap_out_fmt(&o, "EscBeforeStart=%s\r\n", ap_b(cfg->escBeforeStart));
    ap_out_str(&o, "; 状态切换时是否播放提示音（true / false）\r\n");
    ap_out_fmt(&o, "Sound=%s\r\n", ap_b(cfg->sound));
    ap_out_str(&o, "; 提示音音量 0 ~ 100\r\n");
    ap_out_fmt(&o, "SoundVolume=%d\r\n", cfg->soundVolume);
    ap_out_str(&o, "; 仅当终末地或本程序位于前台时才响应全局快捷键（true / false）\r\n");
    ap_out_fmt(&o, "HotkeyGameOnly=%s\r\n", ap_b(cfg->hotkeyGameOnly));
    ap_out_str(&o, "; 启动时最小化到托盘（下次启动生效，true / false）\r\n");
    ap_out_fmt(&o, "StartMinimized=%s\r\n", ap_b(cfg->startMinimized));
    ap_out_str(&o, "; 状态切换时是否弹出托盘气泡通知（true / false）\r\n");
    ap_out_fmt(&o, "Notify=%s\r\n", ap_b(cfg->notify));
    ap_out_str(&o, "; 空闲时是否自动回收内存（内存回退，true / false）\r\n");
    ap_out_fmt(&o, "MemoryTrim=%s\r\n", ap_b(cfg->memoryTrim));
    ap_out_str(&o, "; 空闲内存回收间隔，单位秒（5 ~ 600）\r\n");
    ap_out_fmt(&o, "TrimIntervalSec=%d\r\n", cfg->trimIntervalSec);
    ap_out_str(&o, "; 点击主窗口关闭按钮时：false = 最小化到托盘，true = 直接退出软件\r\n");
    ap_out_fmt(&o, "ExitOnClose=%s\r\n", ap_b(cfg->exitOnClose));
    ap_out_str(&o, "; 轮次上限：完成设定轮数后自动停止（0 = 无限循环，1 ~ 9999）\r\n");
    ap_out_fmt(&o, "MaxRounds=%d\r\n", cfg->maxRounds);
    ap_out_str(&o, "; 运行期间是否阻止系统自动休眠 / 熄屏（true / false）\r\n");
    ap_out_fmt(&o, "PreventSleep=%s\r\n", ap_b(cfg->preventSleep));
    ap_out_str(&o, "; —— 识别模块（自动拾取物品配置中勾选，true = 启用）——\r\n");
    ap_out_str(&o, "; 自动拾取：循环长按拾取键收取周围掉落物\r\n");
    ap_out_fmt(&o, "AutoPickup=%s\r\n", ap_b(cfg->autoPickup));
    ap_out_str(&o, "; 自动采集：识别交互提示后连按拾取键采集\r\n");
    ap_out_fmt(&o, "AutoCollect=%s\r\n", ap_b(cfg->autoCollect));
    ap_out_str(&o, "; 自动开启探索宝箱：识别交互提示后连按拾取键开启\r\n");
    ap_out_fmt(&o, "AutoChest=%s\r\n", ap_b(cfg->autoChest));
    ap_out_str(&o, "; 自动跳过剧情：识别剧情画面（HUD 隐藏）后按 Esc\r\n");
    ap_out_fmt(&o, "AutoSkipStory=%s\r\n", ap_b(cfg->autoSkipStory));
    ap_out_str(&o, "; OCR 附加画面文字关键词（UTF-8，逗号分隔，可留空；已勾选的物品和综合探索会自动追加）\r\n");
    ap_out_fmt(&o, "OcrKeywords=%s\r\n", cfg->ocrKeywords);
    ap_out_str(&o, "; 自动拾取物品配置（127 项选中位图，32 位十六进制；由界面勾选自动维护）\r\n");
    ap_out_fmt(&o, "ItemMask=%s\r\n", cfg->itemMask);
    ap_out_str(&o, "; 综合探索：采 / 打开 / 触碰 / 查看 / 收集（按画面文字匹配，true / false）\r\n");
    ap_out_fmt(&o, "ExploreGather=%s\r\n", ap_b(cfg->exploreGather));
    ap_out_fmt(&o, "ExploreOpen=%s\r\n", ap_b(cfg->exploreOpen));
    ap_out_fmt(&o, "ExploreTouch=%s\r\n", ap_b(cfg->exploreTouch));
    ap_out_fmt(&o, "ExploreView=%s\r\n", ap_b(cfg->exploreView));
    ap_out_fmt(&o, "ExploreCollect=%s\r\n", ap_b(cfg->exploreCollect));
    ap_out_str(&o, "; 识别到交互提示（采集 / 宝箱）后连按拾取键的次数（1 ~ 30，默认 10）\r\n");
    ap_out_fmt(&o, "PressCount=%d\r\n", cfg->pressCount);
    ap_out_str(&o, "\r\n");
    ap_out_str(&o, "; —— 开发者选项（BETA 3.0.0 起直接显示在「设置」页底部）——\r\n");
    ap_out_fmt(&o, "DevMode=%s\r\n", ap_b(cfg->devMode));
    ap_out_str(&o, "; 演练模式：只识别游戏窗口 / 前台，不发送任何按键（true / false）\r\n");
    ap_out_fmt(&o, "DryRun=%s\r\n", ap_b(cfg->dryRun));
    ap_out_str(&o, "; 界面主题：light（浅色）/ dark（深色，Win11 风格，BETA）\r\n");
    ap_out_fmt(&o, "Theme=%s\r\n", cfg->theme);
    ap_out_str(&o, "; 界面语言：zh-CN（简体中文）/ zh-TW（繁體中文，BETA）/ en-US（English，BETA）\r\n");
    ap_out_fmt(&o, "Language=%s\r\n", cfg->language);

    if (o.overflow) return -1;
    if (outLen) *outLen = o.used;
    return (int)o.used;
}


/* ------------------------------------------------------------------ */
/* 轻量视觉识别核心                                                     */
/* ------------------------------------------------------------------ */
static int ap_abs_i(int v) { return v < 0 ? -v : v; }

void ap_vision_analyze_bgra(const unsigned char* bgra, int w, int h, ApVisionResult* out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!bgra || w <= 0 || h <= 0 || w > AP_VISION_W || h > AP_VISION_H) {
        out->sceneDark = 1;
        return;
    }
    unsigned char gray[AP_VISION_W * AP_VISION_H];
    const int n = w * h;
    int darkPixels = 0;
    for (int i = 0; i < n; i++) {
        const unsigned char b = bgra[i * 4 + 0];
        const unsigned char g = bgra[i * 4 + 1];
        const unsigned char r = bgra[i * 4 + 2];
        const int y = (r * 77 + g * 150 + b * 29) >> 8;
        gray[i] = (unsigned char)y;
        if (y < 25) darkPixels++;
    }

    /* 1) 交互提示 ROI：中下（约 28%~72% x / 50%~78% y）与右侧（54%~82% x / 48%~80% y） */
    struct Roi { int x0, x1, y0, y1; };
    const struct Roi centerRoi = { (w * 28) / 100, (w * 72) / 100, (h * 50) / 100, (h * 78) / 100 };
    const struct Roi rightRoi = { (w * 54) / 100, (w * 82) / 100, (h * 48) / 100, (h * 80) / 100 };
    int centerEdges = 0, rightEdges = 0;
    for (int roiIdx = 0; roiIdx < 2; roiIdx++) {
        const struct Roi* roi = (roiIdx == 0) ? &centerRoi : &rightRoi;
        int edges = 0;
        for (int y = roi->y0; y < roi->y1 - 1 && y + 1 < h; y++) {
            const unsigned char* row = gray + y * w;
            const unsigned char* rowNext = row + w;
            for (int x = roi->x0; x < roi->x1 - 1; x++) {
                const int c = row[x];
                if (ap_abs_i((int)c - (int)row[x + 1]) > 55 || ap_abs_i((int)c - (int)rowNext[x]) > 55) edges++;
            }
        }
        if (roiIdx == 0) centerEdges = edges;
        else rightEdges = edges;
    }
    out->edgeCount = centerEdges + rightEdges;
    out->promptCenterScore = centerEdges * 100 / 220; if (out->promptCenterScore > 100) out->promptCenterScore = 100;
    out->promptRightScore = rightEdges * 100 / 180; if (out->promptRightScore > 100) out->promptRightScore = 100;
    out->hasPrompt = (centerEdges >= 100 || rightEdges >= 100) ? 1 : 0;

    /* 2) 探索 HUD：底部中间血条为亮青/蓝色横条，剧情/过场时通常隐藏 */
    int cyan = 0;
    const int hx0 = (w * 34) / 100, hx1 = (w * 66) / 100;
    const int hy0 = (h * 90) / 100, hy1 = (h * 99) / 100;
    for (int y = hy0; y < hy1 && y < h; y++) {
        for (int x = hx0; x < hx1 && x < w; x++) {
            const unsigned char* p = bgra + (y * w + x) * 4;
            const int b = p[0], g = p[1], r = p[2];
            if (b > 125 && g > 105 && b > r + 28 && g > r + 12) cyan++;
        }
    }
    out->cyanCount = cyan;
    out->hasHud = (cyan >= 10) ? 1 : 0;
    out->hudScore = cyan * 100 / 60;
    if (out->hudScore > 100) out->hudScore = 100;

    /* 3) 上下黑边（过场/剧情）与全黑画面（加载/切场景） */
    const int topH = (h * 12) / 100, botY = (h * 88) / 100;
    int topDark = 0, botDark = 0, topN = 0, botN = 0;
    for (int y = 0; y < topH; y++) {
        for (int x = 0; x < w; x++) {
            topN++;
            if (gray[y * w + x] < 25) topDark++;
        }
    }
    for (int y = botY; y < h; y++) {
        for (int x = 0; x < w; x++) {
            botN++;
            if (gray[y * w + x] < 25) botDark++;
        }
    }
    out->hasLetterbox = (topN > 0 && botN > 0 && topDark * 100 >= topN * 86 && botDark * 100 >= botN * 86) ? 1 : 0;
    out->sceneDark = (darkPixels * 100 >= n * 90) ? 1 : 0;
}

/* ------------------------------------------------------------------ */
/* 状态提示音 WAV 合成                                                   */
/* ------------------------------------------------------------------ */

#define AP_SAMPLE_RATE 22050

static int ap_tone_samples(int ms)
{
    return (int)(AP_SAMPLE_RATE * (ms / 1000.0));
}

static int ap_cue_sample_count(int kind)
{
    switch (kind) {
    case AP_CUE_START:  return ap_tone_samples(70) + ap_tone_samples(15) + ap_tone_samples(90);
    case AP_CUE_RESUME: return ap_tone_samples(80);
    case AP_CUE_PAUSE:  return ap_tone_samples(90);
    default:            return ap_tone_samples(70) + ap_tone_samples(15) + ap_tone_samples(90);
    }
}

int ap_cue_wav_expected_size(int kind)
{
    return 44 + 2 * ap_cue_sample_count(kind);
}

static void ap_put_u16(unsigned char* p, unsigned int v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
}

static void ap_put_u32(unsigned char* p, unsigned int v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
    p[2] = (unsigned char)((v >> 16) & 0xFF);
    p[3] = (unsigned char)((v >> 24) & 0xFF);
}

typedef struct ApWavCursor {
    unsigned char* out;
    int sampleCount;
} ApWavCursor;

static void ap_append_pcm16(ApWavCursor* c, int index, short sample)
{
    unsigned char* p = c->out + 44 + index * 2;
    ap_put_u16(p, (unsigned short)sample);
}

static void ap_append_tone(ApWavCursor* c, double freq, int ms, double amplitude)
{
    int count = ap_tone_samples(ms);
    int fade = (int)(AP_SAMPLE_RATE * 0.008);
    if (fade < 1) fade = 1;
    for (int i = 0; i < count; i++) {
        double env = 1.0;
        if (i < fade) env = i / (double)fade;
        else if (i > count - fade) env = (count - i) / (double)fade;
        double v = sin(2.0 * 3.14159265358979323846 * freq * i / AP_SAMPLE_RATE) * amplitude * env;
        if (v > 1.0) v = 1.0;
        if (v < -1.0) v = -1.0;
        double scaled = v * 32767.0;
        short s = (short)(scaled >= 0 ? (scaled + 0.5) : (scaled - 0.5));
        ap_append_pcm16(c, c->sampleCount++, s);
    }
}

static void ap_append_silence(ApWavCursor* c, int ms)
{
    int count = ap_tone_samples(ms);
    for (int i = 0; i < count; i++) ap_append_pcm16(c, c->sampleCount++, 0);
}

int ap_build_cue_wav(int kind, int volume, unsigned char* out, int cap)
{
    if (!out || cap <= 0) return 0;
    if (volume < 0) volume = 0;
    if (volume > 100) volume = 100;
    int dataBytes = 2 * ap_cue_sample_count(kind);
    int total = 44 + dataBytes;
    if (cap < total) return 0;

    ApWavCursor c;
    c.out = out;
    c.sampleCount = 0;

    memcpy(out, "RIFF", 4);
    ap_put_u32(out + 4, (unsigned int)(36 + dataBytes));
    memcpy(out + 8, "WAVE", 4);
    memcpy(out + 12, "fmt ", 4);
    ap_put_u32(out + 16, 16);
    ap_put_u16(out + 20, 1);              /* PCM */
    ap_put_u16(out + 22, 1);              /* 单声道 */
    ap_put_u32(out + 24, AP_SAMPLE_RATE);
    ap_put_u32(out + 28, AP_SAMPLE_RATE * 2);
    ap_put_u16(out + 32, 2);
    ap_put_u16(out + 34, 16);
    memcpy(out + 36, "data", 4);
    ap_put_u32(out + 40, (unsigned int)dataBytes);

    double amplitude = 0.28 * (volume / 100.0);
    if (kind == AP_CUE_START) {
        ap_append_tone(&c, 880.0, 70, amplitude);
        ap_append_silence(&c, 15);
        ap_append_tone(&c, 1318.5, 90, amplitude);
    } else if (kind == AP_CUE_RESUME) {
        ap_append_tone(&c, 1046.5, 80, amplitude);
    } else if (kind == AP_CUE_PAUSE) {
        ap_append_tone(&c, 440.0, 90, amplitude);
    } else {
        ap_append_tone(&c, 659.25, 70, amplitude);
        ap_append_silence(&c, 15);
        ap_append_tone(&c, 440.0, 90, amplitude);
    }
    return 44 + c.sampleCount * 2;
}