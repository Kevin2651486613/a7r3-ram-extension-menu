/* ILCE-7RM3 v3.10 experiment: layout and read-only view fields from
 * ilce7rm3-ram-research (touch_nav_engine.h). No firmware code hooks. */
#include "a7r3_fn_touch.h"
#include "a7r3_input.h"
#include "a7r3_sys.h"

extern void *dlsym(void *, const char *);
static volatile uint32_t *manager_sym;
static int (*name_to_id)(const char *);
static int fn_id = -1;

static uint32_t word(uintptr_t p)
{
    return *(const volatile uint32_t *)p;
}

static int readable(uintptr_t p, unsigned size)
{
    return p && !(p & 3u) && p <= UINTPTR_MAX - size &&
           a7r3_pm_readable((const void *)p, size);
}

struct fn_layer {
    uintptr_t view;
    uint32_t id;
};

/* Read the top two occupied layers, without retaining a native view object. */
static int fn_layers(struct fn_layer *layers)
{
    uintptr_t mgr, table, entries[2];
    uint32_t count, size;
    unsigned n = 0;
    if (fn_id <= 0) {
        static unsigned last_attempt;
        static int attempted;
        unsigned now = a7r3_now_ms();
        if (attempted && now - last_attempt < 500u) return 0;
        attempted = 1;
        last_attempt = now;
        if (!manager_sym) manager_sym = dlsym(0, "pViewManager");
        if (!name_to_id) name_to_id = (int (*)(const char *))dlsym(0, "_ZN11IdGenerator3GetEPKc");
        if (!manager_sym || !name_to_id || !readable((uintptr_t)manager_sym, 4) || !*manager_sym)
            return 0;
        fn_id = name_to_id("view/FNMENU");
        if (fn_id <= 0) return 0;
    }
    if (!readable((uintptr_t)manager_sym, 4)) return 0;
    mgr = *manager_sym;
    if (!readable(mgr, 0x24)) return 0;
    size = count = word(mgr);
    table = word(mgr + 0x20);
    if (!count || count > 64 || !readable(table, count * 16u)) return 0;
    while (count && n < 2u) {
        uintptr_t entry = table + (--count * 16u);
        uintptr_t view = word(entry + 4u);
        if (view) {
            entries[n] = entry;
            layers[n].view = view;
            layers[n++].id = word(entry + 8u);
        }
    }
    if (*manager_sym != mgr || word(mgr) != size || word(mgr + 0x20) != table)
        return 0;
    for (unsigned i = 0; i < n; ++i)
        if (word(entries[i] + 4u) != layers[i].view || word(entries[i] + 8u) != layers[i].id)
            return 0;
    return (int)n;
}

/* The view-manager table can be momentarily inconsistent while a child view
 * is being (re)created. Retry instead of treating one failed snapshot as
 * "no child" -- that used to drop every tap on id 0x19 children. */
static int fn_layers_retry(struct fn_layer *layers)
{
    for (unsigned i = 0; i < 4u; ++i) {
        int n = fn_layers(layers);
        if (n > 0) return n;
        a7r3_nanosleep_ms(2u);
    }
    return 0;
}

static uintptr_t fn_top(void)
{
    struct fn_layer layers[2];
    return fn_layers_retry(layers) && layers[0].id == (unsigned)fn_id ? layers[0].view : 0;
}

static int fn_read(uintptr_t view, unsigned target, unsigned *cursor, unsigned *slots)
{
    unsigned mode, i, mask = 0;
    if (fn_top() != view || !readable(view, 0x364)) return 0;
    mode = word(view + 0x360);
    if (mode > 1u) return 0; /* no parameter strip/unknown modes */
    *cursor = word(view + 0x14c);
    for (i = 0; i < 12; i++) {
        if (word(view + 0x298 + i * 8u) != (uint32_t)-225) mask |= 1u << i;
    }
    *slots = mask;
    return *cursor < 12 && (mask & (1u << *cursor)) && (mask & (1u << target));
}

static unsigned distance(unsigned slot, unsigned target, unsigned mask, unsigned delta)
{
    unsigned steps = 0;
    while (slot != target) {
        slot = (slot + delta) % 12u;
        if (mask & (1u << slot)) steps++;
    }
    return steps;
}

/* Only accept a child observed immediately after a confirmed grid tap. */
static struct fn_layer child, under_child;
static int fn_child_active;

void a7r3_fn_touch_reset(void)
{
    child.view = 0;
    fn_child_active = 0;
}

static int same_layer(struct fn_layer a, struct fn_layer b)
{
    return a.view == b.view && a.id == b.id;
}

static int child_transition(const struct fn_layer before[2], int bn,
                            const struct fn_layer after[2], int an)
{
    if (bn < 1 || an < 1 || after[0].id == before[0].id ||
        (bn == 2 && same_layer(after[0], before[1]))) return 0;
    /* Overlay, or replacement with the same lower layer (including none). */
    return (an == 2 && same_layer(after[1], before[0])) ||
           (bn == an && (an == 1 || same_layer(after[1], before[1])));
}

static void capture_child(const struct fn_layer before[2], int bn)
{
    struct fn_layer layers[2];
    for (unsigned i = 0; i < 35; ++i) {
        int n = fn_layers_retry(layers);
        if (child_transition(before, bn, layers, n)) {
            child = layers[0];
            under_child = n == 2 ? layers[1] : (struct fn_layer){0, 0};
            a7r3_log_hex("SDK_FN_CHILD_VIEW=", child.id);
            a7r3_log_hex("SDK_FN_CHILD_UNDER=", under_child.id);
            return;
        }
        if (n && !same_layer(layers[0], before[0])) break;
        a7r3_nanosleep_ms(10u);
    }
    a7r3_log_str("SDK_FN_CHILD_NOT_SEEN\n");
}

static int back_hit(int x, int y)
{
    return x >= 440 && x < 640 && y >= 426 && y < 480;
}

void a7r3_fn_touch_refresh(void)
{
    /* Pure positional mode: keep child handling alive regardless of which
     * view object/id is currently on top. Drop it only when the Fn grid
     * itself is back on top (handled in a7r3_fn_touch_tap). */
    (void)0;
}

static unsigned child_key(int x, int y)
{
    /* Fixed positional mapping: any left-side secondary menu reached from
     * the Fn grid is driven by the same UP/DOWN/ENTER strip. */
    if (x < 0 || x >= 220 || y < 60 || y >= 430) return 0;
    return y < 195 ? A7R3_KEY_UP : y >= 280 ? A7R3_KEY_DOWN : A7R3_KEY_ENTER;
}

static int child_tap(int x, int y)
{
    unsigned key;
    if (!fn_child_active) return -1;
    key = back_hit(x, y) ? A7R3_KEY_FN : child_key(x, y);
    if (!key) return 0;
    /* Only the back gesture ends the child context; selecting an option may
     * keep the same secondary menu open. */
    if (key == A7R3_KEY_FN) a7r3_fn_touch_reset();
    if (a7r3_input_send_key_click(key, 20u)) return 0;
    a7r3_log_hex("SDK_FN_CHILD_KEY=", key);
    return 1;
}

int a7r3_fn_touch_tap(int x, int y)
{
    uintptr_t view = fn_top();
    unsigned target, cur, mask, original_mask, col, step;
    if (!view) return child_tap(x, y);
    a7r3_fn_touch_reset();
    if (back_hit(x, y)) {
        if (fn_top() != view || a7r3_input_send_key_click(A7R3_KEY_FN, 20u)) return 0;
        a7r3_log_str("SDK_FN_GRID_BACK\n");
        return 1;
    }
    if (x < 0 || x >= 640 || y < 280 || y >= 426) return 0;
    col = x < 20 ? 0 : (unsigned)(x - 20) / 100u;
    target = (y < 358 ? 0u : 6u) + (col > 5 ? 5u : col);
    if (!fn_read(view, target, &cur, &original_mask)) return 0;

    /* Immediate jump: the cursor is a plain RW field in the live view object.
     * Writing it here is pure-RAM only (no .text patch, no firmware storage).
     * Fall back to the original one-step-at-a-time key walk if it does not stick. */
    if (cur != target && a7r3_pm_readable((const void *)(view + 0x14cu), 4u)) {
        unsigned probe_cur = 0, probe_mask = 0;
        *(volatile uint32_t *)(view + 0x14cu) = target;
        if (fn_read(view, target, &probe_cur, &probe_mask) &&
            probe_mask == original_mask && probe_cur == target) {
            cur = probe_cur;
            mask = probe_mask;
            a7r3_log_hex("SDK_FN_DIRECT=", target);
        }
    }

    for (step = 0; step < 7u; ++step) {
        unsigned old = cur, key, tries;
        if (!fn_read(view, target, &cur, &mask) || mask != original_mask || cur != old) return 0;
        if (cur == target) {
            struct fn_layer before[2];
            int n = fn_layers(before);
            if (n < 1 || before[0].view != view || before[0].id != (unsigned)fn_id) return 0;
            if (a7r3_input_send_key_click(A7R3_KEY_ENTER, 20u)) return 0;
            a7r3_log_hex("SDK_FN_CONFIRMED=", target);
            capture_child(before, n);
            fn_child_active = 1;
            return 1;
        }
        key = distance(cur, target, mask, 1u) <= distance(cur, target, mask, 11u)
            ? A7R3_KEY_RIGHT : A7R3_KEY_LEFT;
        if (a7r3_input_send_key_click(key, 18u)) return 0;
        for (tries = 0; tries < 12u; ++tries) {
            if (!fn_read(view, target, &cur, &mask) || mask != original_mask) return 0;
            if (cur != old) break;
            a7r3_nanosleep_ms(8u);
        }
        if (cur == old) return 0;
    }
    return 0;
}
