// 自动生成：终末地集成工业辅助系统 BETA 2.8.2 物品配置数据（图标来源：森空岛终末地 WIKI）
#pragma once

struct ApItemInfo {
    int id;
    int category; /* 0=采集 1=打开 2=触碰 3=查看 4=收集 */
    const wchar_t* name;
    int iconRes;
};

extern const ApItemInfo kItemInfos[127];
constexpr int kItemCount = 127;
extern const wchar_t* const kExploreActionNames[5];
constexpr int kExploreActionRes[5] = {2210, 2211, 2212, 2213, 2214};
constexpr int kLegacyActionRes[4] = {2215, 2214, 2216, 2217};

bool ItemMaskGet(const char* mask, int id);
void ItemMaskSet(char* mask, int size, int id, bool on);

