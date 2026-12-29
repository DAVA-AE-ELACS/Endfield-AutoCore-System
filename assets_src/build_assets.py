import json, os, requests, io
from PIL import Image, ImageDraw, ImageFont

base = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
raw = json.load(open(os.path.join(base, 'assets_src', 'items_raw.json'), encoding='utf-8'))
outdir = os.path.join(base, 'assets', 'icons')
os.makedirs(outdir, exist_ok=True)

# category mapping: 0=采集 1=打开 2=触碰 3=查看 4=收集
# Website categories: 自然资源 + 珍贵材料 -> 采集; 采集材料 -> 收集
ordered = []
for it in raw['natural']:
    ordered.append(dict(it, cat=0))
for it in raw['precious']:
    ordered.append(dict(it, cat=0))
for it in raw['drops']:
    ordered.append(dict(it, cat=4))

names = {}
for idx, it in enumerate(ordered):
    fn = f'item_{idx:03d}.png'
    path = os.path.join(outdir, fn)
    if not os.path.exists(path):
        r = requests.get(it['img'], timeout=30, headers={'User-Agent': 'Mozilla/5.0', 'Referer': 'https://wiki.skland.com/'})
        r.raise_for_status()
        im = Image.open(io.BytesIO(r.content)).convert('RGBA')
        # trim transparent border if any, then fit into 96x96 canvas
        bbox = im.getbbox()
        if bbox: im = im.crop(bbox)
        im.thumbnail((88, 88), Image.LANCZOS)
        canvas = Image.new('RGBA', (96, 96), (0, 0, 0, 0))
        canvas.alpha_composite(im, ((96 - im.width)//2, (96 - im.height)//2))
        canvas.save(path)
    it['file'] = fn
    it['res'] = 3000 + idx
    it['id'] = idx

# action icons (5) + legacy action icons (4)
font_path = '/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc'
def glyph_icon(fn, char, bg):
    im = Image.new('RGBA', (96, 96), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((4, 4, 92, 92), radius=20, fill=bg)
    try:
        font = ImageFont.truetype(font_path, 48, index=2)
    except Exception:
        font = ImageFont.truetype(font_path, 48)
    bbox = d.textbbox((0, 0), char, font=font)
    w, h = bbox[2]-bbox[0], bbox[3]-bbox[1]
    d.text(((96-w)/2 - bbox[0], (96-h)/2 - bbox[1]), char, font=font, fill=(255,255,255,255))
    im.save(os.path.join(outdir, fn))

actions = [
    ('action_gather.png', '采', (34, 150, 110, 255)),
    ('action_open.png',   '开', (205, 140, 40, 255)),
    ('action_touch.png',  '触', (90, 110, 200, 255)),
    ('action_view.png',   '查', (70, 140, 190, 255)),
    ('action_collect.png','收', (150, 95, 190, 255)),
    ('action_pickup.png', '拾', (40, 130, 190, 255)),
    ('action_chest.png',  '宝', (190, 120, 40, 255)),
    ('action_skip.png',   '剧', (120, 120, 130, 255)),
]
for fn, ch, bg in actions:
    glyph_icon(fn, ch, bg)

# write items_data.h / cpp / rc
h = []
h.append('// 自动生成：终末地集成工业辅助系统 BETA 2.8.0 物品配置数据（图标来源：森空岛终末地 WIKI）')
h.append('#pragma once')
h.append('')
h.append('struct ApItemInfo {')
h.append('    int id;')
h.append('    int category; /* 0=采集 1=打开 2=触碰 3=查看 4=收集 */')
h.append('    const wchar_t* name;')
h.append('    int iconRes;')
h.append('};')
h.append('')
h.append(f'extern const ApItemInfo kItemInfos[{len(ordered)}];')
h.append(f'constexpr int kItemCount = {len(ordered)};')
h.append('extern const wchar_t* const kExploreActionNames[5];')
h.append('constexpr int kExploreActionRes[5] = {2210, 2211, 2212, 2213, 2214};')
h.append('constexpr int kLegacyActionRes[4] = {2215, 2214, 2216, 2217};')
h.append('')
h.append('bool ItemMaskGet(const char* mask, int id);')
h.append('void ItemMaskSet(char* mask, int size, int id, bool on);')
h.append('')
open(os.path.join(base, 'src', 'items_data.h'), 'w', encoding='utf-8').write('\n'.join(h) + '\n')

cpp = ['// 自动生成：物品配置数据与位图资源编号', '#include "items_data.h"', '#include <cstring>', '#include <cstdio>', '']
cpp.append('const wchar_t* const kExploreActionNames[5] = {L"采集", L"打开", L"触碰", L"查看", L"收集"};')
cpp.append('')
cpp.append(f'const ApItemInfo kItemInfos[{len(ordered)}] = {{')
for it in ordered:
    nm = it['name'].replace('\\', '\\\\').replace('"', '\\"')
    cpp.append(f'    {{{it["id"]}, {it["cat"]}, L"{nm}", {it["res"]}}},')
cpp.append('};')
cpp.append('')
cpp.append('''bool ItemMaskGet(const char* mask, int id)
{
    if (!mask || id < 0 || id >= kItemCount) return false;
    int nib = id / 4;
    int shift = (id % 4) * 4;
    for (int i = 0; i < (int)strlen(mask); ++i) {
        if (i != nib) continue;
        char c = mask[i];
        int v = 0;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        else return false;
        return ((v >> shift) & 1) != 0;
    }
    return false;
}

void ItemMaskSet(char* mask, int size, int id, bool on)
{
    if (!mask || size <= 0 || id < 0 || id >= kItemCount) return;
    int nib = id / 4;
    int shift = (id % 4) * 4;
    if ((int)strlen(mask) < nib + 1) {
        int old = (int)strlen(mask);
        if (old + (nib + 1 - old) >= size) return;
        for (int i = old; i < nib + 1; ++i) mask[i] = '0';
        mask[nib + 1] = 0;
    }
    char c = mask[nib];
    int v = 0;
    if (c >= '0' && c <= '9') v = c - '0';
    else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
    if (on) v |= (1 << shift);
    else v &= ~(1 << shift);
    mask[nib] = (v < 10) ? (char)('0' + v) : (char)('a' + v - 10);
}
''')
open(os.path.join(base, 'src', 'items_data.cpp'), 'w', encoding='utf-8').write('\n'.join(cpp))

rc = []
for it in ordered:
    rc.append(f'{it["res"]} RCDATA "assets/icons/{it["file"]}"')
for i, fn in enumerate(['action_gather.png','action_open.png','action_touch.png','action_view.png','action_collect.png','action_pickup.png','action_chest.png','action_skip.png']):
    rc.append(f'{2210 + i} RCDATA "assets/icons/{fn}"')
open(os.path.join(base, 'src', 'items_res.rc'), 'w', encoding='utf-8').write('\n'.join(rc) + '\n')
print('items', len(ordered), 'cat0', sum(1 for x in ordered if x['cat']==0), 'cat4', sum(1 for x in ordered if x['cat']==4))
