#include "a7r3_glyph.h"
#include "a7r3_sys.h"

#include <stdint.h>

/* Host-side overrides, written to /tmp_bt before dlopen (see deploy_ram.py --glyphs). */
#define GLYPH_FLAG_JIS "/tmp_bt/addon_glyph_jis"
#define GLYPH_FLAG_GB  "/tmp_bt/addon_glyph_gb"

#define GLYPH_SRC_DEFAULT 0u
#define GLYPH_SRC_FLAG    1u
#define GLYPH_SRC_AUTO    2u

/* Longest converted UI string today is 90 bytes; dynamic names are <= 32 bytes. */
#define GLYPH_SLOTS 192u
#define GLYPH_BUF   128u

struct glyph_map {
    uint16_t from;
    uint16_t to[3]; /* 0-terminated when shorter than 3 code points */
};

/*
 * Every character used by the Tab 7 UI strings that is outside JIS X 0208,
 * mapped to its Japanese kanji form (卡 has none, so it becomes カード).
 * Sorted by `from` for binary search.
 */
static const struct glyph_map k_glyph_map[] = {
    { 0x4e3au, { 0x70bau, 0u, 0u } }, /* 为 -> 為 */
    { 0x4e49u, { 0x7fa9u, 0u, 0u } }, /* 义 -> 義 */
    { 0x4ec5u, { 0x50c5u, 0u, 0u } }, /* 仅 -> 僅 */
    { 0x4eeau, { 0x5100u, 0u, 0u } }, /* 仪 -> 儀 */
    { 0x4f20u, { 0x4f1du, 0u, 0u } }, /* 传 -> 伝 */
    { 0x507fu, { 0x511fu, 0u, 0u } }, /* 偿 -> 償 */
    { 0x5173u, { 0x95a2u, 0u, 0u } }, /* 关 -> 関 */
    { 0x51fbu, { 0x6483u, 0u, 0u } }, /* 击 -> 撃 */
    { 0x52a1u, { 0x52d9u, 0u, 0u } }, /* 务 -> 務 */
    { 0x52a8u, { 0x52d5u, 0u, 0u } }, /* 动 -> 動 */
    { 0x5355u, { 0x5358u, 0u, 0u } }, /* 单 -> 単 */
    { 0x5361u, { 0x30abu, 0x30fcu, 0x30c9u } }, /* 卡 -> カード */
    { 0x538bu, { 0x5727u, 0u, 0u } }, /* 压 -> 圧 */
    { 0x53d1u, { 0x767au, 0u, 0u } }, /* 发 -> 発 */
    { 0x53e0u, { 0x7573u, 0u, 0u } }, /* 叠 -> 畳 */
    { 0x542fu, { 0x5553u, 0u, 0u } }, /* 启 -> 啓 */
    { 0x56feu, { 0x56f3u, 0u, 0u } }, /* 图 -> 図 */
    { 0x5757u, { 0x584au, 0u, 0u } }, /* 块 -> 塊 */
    { 0x589eu, { 0x5897u, 0u, 0u } }, /* 增 -> 増 */
    { 0x590du, { 0x5fa9u, 0u, 0u } }, /* 复 -> 復 */
    { 0x5b9eu, { 0x5b9fu, 0u, 0u } }, /* 实 -> 実 */
    { 0x5bf9u, { 0x5bfeu, 0u, 0u } }, /* 对 -> 対 */
    { 0x5e93u, { 0x5eabu, 0u, 0u } }, /* 库 -> 庫 */
    { 0x5e94u, { 0x5fdcu, 0u, 0u } }, /* 应 -> 応 */
    { 0x5f00u, { 0x958bu, 0u, 0u } }, /* 开 -> 開 */
    { 0x5f3au, { 0x5f37u, 0u, 0u } }, /* 强 -> 強 */
    { 0x5f55u, { 0x9332u, 0u, 0u } }, /* 录 -> 録 */
    { 0x626bu, { 0x6383u, 0u, 0u } }, /* 扫 -> 掃 */
    { 0x626cu, { 0x63dau, 0u, 0u } }, /* 扬 -> 揚 */
    { 0x62e8u, { 0x64a5u, 0u, 0u } }, /* 拨 -> 撥 */
    { 0x62e9u, { 0x629eu, 0u, 0u } }, /* 择 -> 択 */
    { 0x6362u, { 0x63dbu, 0u, 0u } }, /* 换 -> 換 */
    { 0x65f6u, { 0x6642u, 0u, 0u } }, /* 时 -> 時 */
    { 0x663eu, { 0x9855u, 0u, 0u } }, /* 显 -> 顕 */
    { 0x6682u, { 0x66abu, 0u, 0u } }, /* 暂 -> 暫 */
    { 0x6784u, { 0x69cbu, 0u, 0u } }, /* 构 -> 構 */
    { 0x6807u, { 0x6a19u, 0u, 0u } }, /* 标 -> 標 */
    { 0x6837u, { 0x69d8u, 0u, 0u } }, /* 样 -> 様 */
    { 0x6b65u, { 0x6b69u, 0u, 0u } }, /* 步 -> 歩 */
    { 0x6d4bu, { 0x6e2cu, 0u, 0u } }, /* 测 -> 測 */
    { 0x6ee4u, { 0x6ffeu, 0u, 0u } }, /* 滤 -> 濾 */
    { 0x70edu, { 0x71b1u, 0u, 0u } }, /* 热 -> 熱 */
    { 0x7535u, { 0x96fbu, 0u, 0u } }, /* 电 -> 電 */
    { 0x76d8u, { 0x76e4u, 0u, 0u } }, /* 盘 -> 盤 */
    { 0x786eu, { 0x78bau, 0u, 0u } }, /* 确 -> 確 */
    { 0x7ea7u, { 0x7d1au, 0u, 0u } }, /* 级 -> 級 */
    { 0x7eafu, { 0x7d14u, 0u, 0u } }, /* 纯 -> 純 */
    { 0x7ebfu, { 0x7ddau, 0u, 0u } }, /* 线 -> 線 */
    { 0x7ec8u, { 0x7d42u, 0u, 0u } }, /* 终 -> 終 */
    { 0x7eeau, { 0x7dd2u, 0u, 0u } }, /* 绪 -> 緒 */
    { 0x7f29u, { 0x7e2eu, 0u, 0u } }, /* 缩 -> 縮 */
    { 0x80f6u, { 0x81a0u, 0u, 0u } }, /* 胶 -> 膠 */
    { 0x8282u, { 0x7bc0u, 0u, 0u } }, /* 节 -> 節 */
    { 0x8425u, { 0x55b6u, 0u, 0u } }, /* 营 -> 営 */
    { 0x8865u, { 0x88dcu, 0u, 0u } }, /* 补 -> 補 */
    { 0x8ba4u, { 0x8a8du, 0u, 0u } }, /* 认 -> 認 */
    { 0x8bbeu, { 0x8a2du, 0u, 0u } }, /* 设 -> 設 */
    { 0x8bd5u, { 0x8a66u, 0u, 0u } }, /* 试 -> 試 */
    { 0x8c03u, { 0x8abfu, 0u, 0u } }, /* 调 -> 調 */
    { 0x8f6eu, { 0x8f2au, 0u, 0u } }, /* 轮 -> 輪 */
    { 0x8f7du, { 0x8f09u, 0u, 0u } }, /* 载 -> 載 */
    { 0x8f93u, { 0x8f38u, 0u, 0u } }, /* 输 -> 輸 */
    { 0x8fb9u, { 0x8fbau, 0u, 0u } }, /* 边 -> 辺 */
    { 0x8fc7u, { 0x904eu, 0u, 0u } }, /* 过 -> 過 */
    { 0x8fd0u, { 0x904bu, 0u, 0u } }, /* 运 -> 運 */
    { 0x8fdbu, { 0x9032u, 0u, 0u } }, /* 进 -> 進 */
    { 0x9009u, { 0x9078u, 0u, 0u } }, /* 选 -> 選 */
    { 0x9501u, { 0x9396u, 0u, 0u } }, /* 锁 -> 鎖 */
    { 0x955cu, { 0x93e1u, 0u, 0u } }, /* 镜 -> 鏡 */
    { 0x957fu, { 0x9577u, 0u, 0u } }, /* 长 -> 長 */
    { 0x95e8u, { 0x9580u, 0u, 0u } }, /* 门 -> 門 */
    { 0x95edu, { 0x9589u, 0u, 0u } }, /* 闭 -> 閉 */
    { 0x95f4u, { 0x9593u, 0u, 0u } }, /* 间 -> 間 */
    { 0x9634u, { 0x9670u, 0u, 0u } }, /* 阴 -> 陰 */
    { 0x9875u, { 0x9801u, 0u, 0u } }, /* 页 -> 頁 */
    { 0x9879u, { 0x9805u, 0u, 0u } }, /* 项 -> 項 */
    { 0x98ceu, { 0x98a8u, 0u, 0u } }, /* 风 -> 風 */
    { 0x9971u, { 0x98fdu, 0u, 0u } }, /* 饱 -> 飽 */
    { 0x9ed1u, { 0x9ed2u, 0u, 0u } }, /* 黑 -> 黒 */
};

#define GLYPH_MAP_COUNT (sizeof(k_glyph_map) / sizeof(k_glyph_map[0]))

static int g_glyph_mode = A7R3_GLYPH_MODE_GB;
static const char *g_slot_src[GLYPH_SLOTS];
static char g_slot_buf[GLYPH_SLOTS][GLYPH_BUF];

static const struct glyph_map *glyph_lookup(unsigned cp)
{
    unsigned lo = 0u, hi = (unsigned)GLYPH_MAP_COUNT;

    if (cp < k_glyph_map[0].from || cp > k_glyph_map[GLYPH_MAP_COUNT - 1u].from)
        return 0;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2u;
        if (k_glyph_map[mid].from == cp)
            return &k_glyph_map[mid];
        if (k_glyph_map[mid].from < cp)
            lo = mid + 1u;
        else
            hi = mid;
    }
    return 0;
}

/* Decode one 3-byte UTF-8 sequence at s (all mapped characters are 3-byte BMP). */
static int utf8_cp3(const unsigned char *s, unsigned *cp)
{
    if ((s[0] & 0xf0u) != 0xe0u || (s[1] & 0xc0u) != 0x80u || (s[2] & 0xc0u) != 0x80u)
        return 0;
    *cp = ((unsigned)(s[0] & 0x0fu) << 12) | ((unsigned)(s[1] & 0x3fu) << 6) | (unsigned)(s[2] & 0x3fu);
    return 1;
}

static int needs_fold(const unsigned char *s)
{
    unsigned cp;

    for (; *s; s++) {
        if (*s >= 0xe0u && *s < 0xf0u && utf8_cp3(s, &cp) && glyph_lookup(cp))
            return 1;
    }
    return 0;
}

/* Convert src into dst (cap bytes incl. NUL). Returns 0 if it does not fit. */
static int fold_into(const unsigned char *src, char *dst, unsigned cap)
{
    unsigned n = 0u;

    while (*src) {
        unsigned cp;
        const struct glyph_map *m = 0;

        if (*src >= 0xe0u && *src < 0xf0u && utf8_cp3(src, &cp))
            m = glyph_lookup(cp);
        if (m) {
            unsigned i;
            for (i = 0u; i < 3u && m->to[i]; i++) {
                unsigned t = m->to[i];
                if (n + 3u >= cap)
                    return 0;
                dst[n++] = (char)(0xe0u | (t >> 12));
                dst[n++] = (char)(0x80u | ((t >> 6) & 0x3fu));
                dst[n++] = (char)(0x80u | (t & 0x3fu));
            }
            src += 3;
        } else {
            if (n + 1u >= cap)
                return 0;
            dst[n++] = (char)*src++;
        }
    }
    dst[n] = '\0';
    return 1;
}

static int glyph_detect_auto(void)
{
    return -1; /* unknown: keep the Chinese default */
}

void a7r3_glyph_init(void)
{
    unsigned src = GLYPH_SRC_DEFAULT;
    int mode = A7R3_GLYPH_MODE_GB;

    if (a7r3_file_exists(GLYPH_FLAG_JIS)) {
        mode = A7R3_GLYPH_MODE_JIS;
        src = GLYPH_SRC_FLAG;
    } else if (a7r3_file_exists(GLYPH_FLAG_GB)) {
        src = GLYPH_SRC_FLAG;
    } else {
        int detected = glyph_detect_auto();
        if (detected >= 0) {
            mode = detected;
            src = GLYPH_SRC_AUTO;
        }
    }
    g_glyph_mode = mode;
    a7r3_log_hex("SDK_GLYPH_MODE=", (unsigned long)mode);
    a7r3_log_hex("SDK_GLYPH_SRC=", (unsigned long)src);
}

int a7r3_glyph_mode(void)
{
    return g_glyph_mode;
}

const char *a7r3_glyph_adapt(const char *utf8)
{
    unsigned h, i;

    if (g_glyph_mode != A7R3_GLYPH_MODE_JIS || !utf8 || !needs_fold((const unsigned char *)utf8))
        return utf8;

    /* One stable buffer per source pointer: re-folded on every call so buffers that
     * the menu code rewrites in place (scan results, popups) stay current. */
    h = (unsigned)(((uintptr_t)utf8 >> 2) * 2654435761u) % GLYPH_SLOTS;
    for (i = 0u; i < GLYPH_SLOTS; i++) {
        unsigned slot = (h + i) % GLYPH_SLOTS;
        if (g_slot_src[slot] == utf8 || !g_slot_src[slot]) {
            if (!fold_into((const unsigned char *)utf8, g_slot_buf[slot], GLYPH_BUF))
                return utf8; /* too long: show the original rather than a truncated string */
            g_slot_src[slot] = utf8;
            return g_slot_buf[slot];
        }
    }
    return utf8; /* table full: degrade to the original string */
}
