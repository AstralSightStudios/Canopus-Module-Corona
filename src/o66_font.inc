/* O66NFC 3.1.28 managed v9 font transaction. Native factories and cache
 * releases preserve wrapper addresses, fallbacks and backing ownership. */

#define FAMILIES 32u
#define BACKINGS 256u
#define WRAPPERS 4096u
#define HISTORY 64u
#define MAGIC 0x5f5f4654u
#define SERVICE_SLOT 0x200a25d4u
#define MANAGER_SLOT (rd(SERVICE_SLOT)+28u)
#define ENGINE_SLOT 0x200a25c8u
#ifdef RH_O66_FONT_TEST
extern uint32_t rh_o66_fr_read(uint32_t, unsigned);
extern void rh_o66_fr_write(uint32_t, uint32_t, unsigned);
extern uint32_t rh_o66_fr_call(uint32_t, uintptr_t, uintptr_t, uintptr_t);
#define rd(p) rh_o66_fr_read((p), 4)
#define rb(p) rh_o66_fr_read((p), 1)
#define wr(p,v) rh_o66_fr_write((p),(v),4)
#define wb(p,v) rh_o66_fr_write((p),(v),1)
#define call(a,b,c,d) rh_o66_fr_call((a),(uintptr_t)(b),(uintptr_t)(c),(uintptr_t)(d))
#else
static uint32_t rd(uint32_t p) { return *(volatile const uint32_t *)(uintptr_t)p; }
static uint32_t rb(uint32_t p) { return *(volatile const uint8_t *)(uintptr_t)p; }
static void wr(uint32_t p, uint32_t v) { *(volatile uint32_t *)(uintptr_t)p = v; }
static void wb(uint32_t p, uint32_t v) { *(volatile uint8_t *)(uintptr_t)p = (uint8_t)v; }
#define call(a,b,c,d) (((uint32_t (*)(uintptr_t,uintptr_t,uintptr_t))(uintptr_t)((a)|1u)) \
    ((uintptr_t)(b),(uintptr_t)(c),(uintptr_t)(d)))
#endif
struct digest { uint32_t a, b, size; };
struct family {
    uint32_t node, name_ptr, path_ptr, stock_ptr, hashed, implicit;
    char name[RH_PATH], stock[RH_PATH], current[RH_PATH];
    struct digest stock_hash, current_hash;
};
static struct {
    uint32_t initialized, disabled, busy, manager, engine, face_cache, count, history_count;
    struct family family[FAMILIES];
    struct { char path[RH_PATH]; struct digest hash; } history[HISTORY];
} state;
static int eq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void copy(char *d, const char *s) { while ((*d++ = *s++) != 0) {} }
static void zero(void *p, unsigned n) { uint8_t *s = p; while (n--) *s++ = 0; }
static int ram(uint32_t p, uint32_t n) {
    return (p >= 0x20000000u && p < 0x20160000u && n <= 0x20160000u - p) ||
        (p >= 0x3c000000u && p < 0x3d000000u && n <= 0x3d000000u - p);
}
static int readable(uint32_t p) {
    return ram(p, 1) || (p >= 0x0c0a0000u && p < 0x0c7cae00u) ||
        (p >= 0x2c0a0000u && p < 0x2c7cae00u);
}
static int string(uint32_t p, char out[RH_PATH]) {
    unsigned i;
    for (i = 0; i < RH_PATH; i++) {
        if (!readable(p + i)) return -1;
        out[i] = (char)rb(p + i);
        if (!out[i]) return 0;
    }
    return -1;
}
static int native_eq(uint32_t p, const char *s) {
    char text[RH_PATH]; return !string(p, text) && eq(text, s);
}
static uint32_t alloc(unsigned size) {
    uint32_t p = call(0x0c32e250u, size, 0, 0);
    unsigned i;
    if (p) for (i = 0; i < size; i++) wb(p + i, 0);
    return p;
}
static void free_native(uint32_t p) { if (p) (void)call(0x0c327eb4u, p, 0, 0); }
static uint32_t duplicate(const char *s) {
    unsigned n = 0, i; uint32_t p;
    while (s[n]) n++;
    p = alloc(n + 1);
    if (p) for (i = 0; i <= n; i++) wb(p + i, (uint8_t)s[i]);
    return p;
}
static int list(uint32_t head, unsigned size, uint32_t *out, unsigned max, unsigned *count) {
    uint32_t p, prev = 0; unsigned n = 0;
    if (!ram(head, 12) || rd(head) != size) return -1;
    for (p = rd(head + 4); p; p = rd(p + size + 4)) {
        if ((p & 3u) || !ram(p, size + 8) || n == max || rd(p + size) != prev) return -1;
        if (out) out[n] = p;
        n++; prev = p;
    }
    if (rd(head + 8) != prev) return -1;
    *count = n; return 0;
}
static int fingerprint(const char *path, struct digest *out) {
    uint8_t buffer[1024]; unsigned i; int fd, n;
    struct digest h = {2166136261u, 0x9e3779b9u, 0};
    fd = rh_platform_open(path, RH_FILE_READ);
    if (fd < 0) return -2210;
    while ((n = rh_platform_read(fd, buffer, sizeof(buffer))) > 0) {
        if (n > (int)sizeof(buffer) || h.size > 32u * 1024u * 1024u - (unsigned)n) {
            rh_platform_close(fd); return -2211;
        }
        for (i = 0; i < (unsigned)n; i++) {
            h.a = (h.a ^ buffer[i]) * 16777619u;
            h.b = ((h.b << 5) | (h.b >> 27)) ^ buffer[i]; h.b += h.a;
        }
        h.size += (unsigned)n;
    }
    rh_platform_close(fd);
    if (n < 0 || !h.size) return -2210;
    *out = h; return 0;
}
static int same_hash(struct digest a, struct digest b) { return a.a == b.a && a.b == b.b && a.size == b.size; }
void rh_font_reload_disable(void) { state.disabled = 1; }
static int registry(void) {
    static const char *const defaults[] = {
        "MiSans-Demibold", "MiSans-Medium", "MiSans-Regular", "MiSans-Semibold"
    };
    uint32_t service, mgr, engine, cache, nodes[FAMILIES]; unsigned n, i, j, expected = 0;
    char name[RH_PATH], path[RH_PATH];
    if (state.disabled) return -2201;
    service=rd(SERVICE_SLOT);
    if (!service) return state.initialized ? -2201 : 1;
    if ((service&3u) || !ram(service,32)) return -2201;
    mgr=rd(service+28); engine=rd(ENGINE_SLOT);
    if ((engine&3u) || !ram(engine,32)) return -2201;
    cache=rd(engine+28);
    if ((cache&3u) || !ram(cache,60)) return -2201;
    if (!mgr) return state.initialized ? -2201 : 1;
    if (!ram(mgr, 560) || (state.initialized && mgr != state.manager) ||
        list(mgr + 24u, 8, nodes, FAMILIES, &n)) return -2201;
    for (i = 0; i < n; i++) {
        struct family *f;
        if (state.initialized) {
            for (j = 0; j < state.count && state.family[j].node != nodes[i]; j++) {}
            if (j == state.count) return -2202;
            f = &state.family[j];
        } else f = &state.family[i];
        if (string(rd(nodes[i]), name) || string(rd(nodes[i] + 4), path) || !name[0] || path[0] != '/') return -2202;
        if (state.initialized) {
            if (nodes[i] != f->node || rd(nodes[i]) != f->name_ptr || rd(nodes[i] + 4) != f->path_ptr ||
                !eq(name, f->name) || !eq(path, f->current)) return -2202;
        } else {
            for (j = 0; j < i; j++) if (eq(state.family[j].name, name)) return -2202;
            f->node = nodes[i]; f->name_ptr = rd(nodes[i]); f->path_ptr = rd(nodes[i] + 4);
            f->stock_ptr = f->path_ptr;
            copy(f->name, name); copy(f->stock, path); copy(f->current, path);
        }
    }
    if (state.initialized && (rd(ENGINE_SLOT) != state.engine || rd(state.engine + 28u) != state.face_cache)) return -2201;
    if (state.initialized) {
        for (i = 0; i < state.count; i++) if (state.family[i].node) expected++;
        if (n != expected) return -2202;
    } else {
        /* 0x0c350148 formats "%s/%s.ttf" from manager+0x24 for names
         * absent from its explicit list. Model only the known system faces. */
        if (string(mgr + 36u, path)) return -2202;
        if (eq(path, "//font") || eq(path, "/font")) {
            for (i = 0; i < sizeof(defaults)/sizeof(defaults[0]); i++) {
                struct family *f;
                unsigned end = eq(path, "//font") ? 6u : 5u, len;
                for (j = 0; j < n && !eq(state.family[j].name, defaults[i]); j++) {}
                if (j < n) continue;
                if (n == FAMILIES) return -2202;
                f = &state.family[n++];
                zero(f, sizeof(*f)); f->implicit = 1;
                copy(f->name, defaults[i]); copy(f->stock, path);
                f->stock[end++] = '/'; copy(f->stock + end, f->name);
                for (len = end; f->stock[len]; len++) {}
                copy(f->stock + len, ".ttf"); copy(f->current, f->stock);
            }
        }
        state.count = n;
    }
    state.manager = mgr; state.engine = engine; state.face_cache = cache;
    state.initialized = 1;
    return 0;
}
struct replacement { uint32_t node, font, fresh, family, idle, key, refs; };
struct transaction {
    unsigned count, resources, wrappers;
    unsigned dirty[FAMILIES];
    char target[FAMILIES][RH_PATH];
    struct digest hash[FAMILIES];
    uint32_t paths[FAMILIES], nodes[FAMILIES], names[FAMILIES];
    struct replacement res[BACKINGS * 2u];
    struct { uint32_t pointer, record; } wrapper[WRAPPERS];
};
static int descriptor(uint32_t font, const char *path, uint32_t key) {
    uint32_t d, payload, entry;
    if (!ram(font, 36) || rd(font) != 0x0c2f3dbdu || rd(font+4) != 0x0c2f4025u) return -2206;
    d=rd(font+24);
    if (!ram(d,64) || font!=d+4 || rd(d)!=MAGIC || rd(d+48)!=state.engine ||
        rd(d+40)!=(key&65535u) || (rd(d+44)&65535u)!=(key>>16) ||
        ((rd(d+44)>>16)&65535u)!=1u || !native_eq(rd(d+60),path)) return -2206;
    payload=rd(d+52);entry=rd(d+56);
    if (!ram(payload,40) || entry!=payload+24 || rd(entry)!=state.face_cache ||
        !rd(entry+4) || rd(entry+8)!=24 || rb(entry+12) ||
        !native_eq(rd(payload),path) || (rd(payload+4)&65535u)!=(key>>16) ||
        (rd(payload+4)>>16)!=1u || !ram(rd(payload+12),92) ||
        !ram(rd(payload+16),60) || !ram(rd(payload+20),60)) return -2206;
    return 0;
}
static int family_id(uint32_t name) {
    unsigned i;
    for (i = 0; i < state.count; i++) if (native_eq(name, state.family[i].name)) return (int)i;
    return -1;
}
static int resources(struct transaction *t) {
    uint32_t nodes[BACKINGS], p, idle; unsigned n, i, j, k, count;
    if (list(state.manager, 48, nodes, BACKINGS, &n)) return -2206;
    for (i = 0; i < n; i++) {
        int f = family_id(rd(nodes[i] + 4));
        if (f < 0 || !t->dirty[f]) continue;
        p = nodes[i];
        if (rd(p + 4) != p + 12 || !rd(p + 44) || descriptor(rd(p), state.family[f].current, rd(p + 8))) return -2206;
        t->res[t->resources++] = (struct replacement){p, rd(p), 0, (unsigned)f, 0, rd(p + 8), rd(p + 44)};
    }
    if (list(state.manager + 12, 40, 0, WRAPPERS, &n)) return -2206;
    for (p = rd(state.manager + 16), i = 0; i < n; i++, p = rd(p + 44)) {
        for (j = 0; j < t->resources; j++) if (rd(p + 36) == t->res[j].node) {
            for (k = 0; k < 28u; k += 4u) if (rd(p + k) != rd(t->res[j].font + k)) return -2206;
            t->wrapper[t->wrappers].pointer = p; t->wrapper[t->wrappers++].record = rd(p + 36);
            break;
        }
    }
    for (i = 0; i < t->resources; i++) {
        count = 0;
        for (j = 0; j < t->wrappers; j++) if (t->wrapper[j].record == t->res[i].node) count++;
        if (count != t->res[i].refs) return -2206;
    }
    idle = rd(state.manager + 556);
    if (idle) {
        if (list(idle, 44, nodes, BACKINGS, &n)) return -2206;
        for (i = 0; i < n; i++) {
            int f = family_id(rd(nodes[i])); p = nodes[i];
            if (f < 0 || !t->dirty[f]) continue;
            if (descriptor(rd(p + 40), state.family[f].current, rd(p + 4))) return -2206;
            t->res[t->resources++] = (struct replacement){p, rd(p + 40), 0, (unsigned)f, 1, rd(p + 4), 0};
        }
    }
    for (i = 0; i < t->resources; i++) for (j = 0; j < i; j++)
        if (t->res[i].font == t->res[j].font) return -2206;
    return 0;
}
static void destroy(uint32_t font) {
    uint32_t d=font-4u, entry=rd(d+56), payload=rd(d+52);
    /* Preflight rejects already invalid entries. This is the same serialized
     * release/drop/path sequence used by 48E9D0, without retaining an idle font. */
    (void)call(0x0c4f5714u,state.face_cache,entry,0);
    if (!rd(entry+4)) (void)call(0x0c4f541cu,state.face_cache,payload,0);
    (void)call(0x0c2f63e0u,state.engine,rd(d+60),0);
    for (unsigned i=0;i<64;i++) wb(d+i,0);
    free_native(d);
}
/* Reuse the exact factory with a private temporary manager. Its empty backing
 * lists defeat old-family/idle reuse. The single registry entry supplies the
 * new immutable file. No global manager/registry pointer is changed to stage.
 * Detach only the two private bookkeeping allocations; retain the backing. */
static uint32_t prepare(const char *name, const char *path, uint32_t key) {
    uint32_t mgr = alloc(560), entry = alloc(16), wrapper = 0, record, font = 0;
    uint32_t native_key[2];
    if (!mgr || !entry) goto done;
    wr(mgr, 48); wr(mgr + 12, 40); wr(mgr + 24, 8);
    wr(mgr + 28, entry); wr(mgr + 32, entry);
    /* name/path/key are module-owned for the duration of the native leaf. */
    wr(entry, (uint32_t)(uintptr_t)name); wr(entry + 4, (uint32_t)(uintptr_t)path);
    native_key[0] = (uint32_t)(uintptr_t)name; native_key[1] = key;
    wrapper = call(0x0c355040u, mgr, native_key, 0);
    if (!wrapper) goto done;
    record = rd(wrapper + 36); font = rd(record);
    if (descriptor(font, path, key)) { font = 0; goto done; }
    free_native(wrapper); free_native(record); wrapper = 0;
done:
    /* A failed factory never publishes anything. A malformed native result
     * disables further attempts rather than freeing uncertain ownership. */
    if (wrapper) rh_font_reload_disable();
    free_native(entry); free_native(mgr); return font;
}
static int refresh_screens(void) {
    uint32_t displays[4]; unsigned n,i;
    if (list(0x200a23f4u,784,displays,4,&n)) return -2207;
    for (i=0;i<n;i++) {
        uint32_t d=displays[i], screens=rd(d+684), count=rd(d+712);
        if (count>64u || (count && !ram(screens,count*4u))) return -2207;
        for (unsigned j=0;j<count;j++) {
            uint32_t screen=rd(screens+4*j);
            if (screen && ram(screen,52) && !(rb(screen+51)&16u))
                (void)call(0x0c2bbe6cu,screen,0x000f0000u,255);
            if (!ram(rd(SERVICE_SLOT),32) || rd(MANAGER_SLOT)!=state.manager) return -2201;
            /* Revalidate because style callbacks may replace screens. */
            unsigned live_n;uint32_t live[4];
            if (list(0x200a23f4u,784,live,4,&live_n)) return -2207;
            unsigned k;for(k=0;k<live_n && live[k]!=d;k++) {}
            if(k==live_n) break;
            screens=rd(d+684);count=rd(d+712);
            if(count>64u || (count && !ram(screens,count*4u))) return -2207;
        }
    }
    return 0;
}
int rh_font_reload(const struct rh_mapping_view *view, uint32_t *changed) {
    struct transaction *t; unsigned i, j, k, dirty = 0, needed = 0, matched = 0; int rc;
    int exact_font_rule = 0;
    if (!changed || rh_validate_view(view)) return -2203;
    if (!rh_o66_guard()) return -2201;
    *changed = 0;
    if (state.busy) return 1;
    /* Ordinary image/background reloads must not wait for the font service.
     * Directory rules may cover fonts too, so do not guess from extensions. */
    {
        int possible = 0;
        for (i = 0; i < view->count; i++) {
            const char *source;
            if (view->snapshot) {
                const struct rh_snapshot *s = view->snapshot;
                source = (const char *)(s->rules + s->count) + s->rules[i].source_offset;
            } else source = view->rules[i].source;
            unsigned n = 0;
            int system = view->snapshot ? (view->snapshot->rules[i].flags & RH_INDEX_SYSTEM) != 0 :
                eq(view->rules[i].destination, RH_SYSTEM_DESTINATION);
            while (source[n]) n++;
            if (!system && n > 4u && source[0] == '/' &&
                (eq(source + n - 4u, ".ttf") || eq(source + n - 4u, ".otf"))) {
                exact_font_rule = 1;
                possible = 1;
            }
            /* Match either side of the known font directory boundaries. */
            for (j = 0; j < 3; j++) {
                const char *a = source, *b = j == 0 ? "/resource/fonts/" : j == 1 ? "/font/" : "/resource/font/";
                while (*a && *b && *a == *b) { a++; b++; }
                if (!*b || (!*a && a > source && a[-1] == '/')) possible = 1;
            }
        }
        if (!possible && !state.initialized) return 0;
    }
    rc = registry(); if (rc) return rc;
    if (rd(0x0c355040u) != 0x4ff0e92du ||
        rd(0x0c52e9d0u) != 0x4ff0e92du ||
        rd(0x0c351658u) != 0x41f0e92du ||
        rd(0x0c55ad24u) != 0x4c17b510u) return -2201;
    t = rh_platform_alloc(sizeof(*t)); if (!t) return -2205;
    zero(t, sizeof(*t)); state.busy = 1;
    for (i = 0; i < state.count; i++) {
        struct family *f = &state.family[i];
        const char *key = f->stock;
        /* The firmware can register //font/<family>.ttf. Normalize only
         * the lookup key; native descriptors and I/O retain the stock path. */
        while (key[0] == '/' && key[1] == '/') key++;
        rc = rh_resolve_view(view, key, t->target[i]);
        if (rc < 0) goto done;
        if (rc == 1) matched++;
        else copy(t->target[i], f->stock);
        if (!eq(t->target[i], f->current)) { t->dirty[i] = 1; t->count++; }
    }
    if (exact_font_rule && !matched) { rc = -2214; goto done; }
    if (!t->count) { rc = 0; goto done; }
    if (call(0x0c55ad24u, 0, 0, 0)) { rc = 1; goto done; }
    rc = resources(t); if (rc) goto done;
    for (i = 0; i < state.count; i++) if (t->dirty[i]) {
        struct family *f = &state.family[i]; struct digest current;
        if (!f->hashed) {
            rc = fingerprint(f->stock, &f->stock_hash); if (rc) goto done;
            f->current_hash = f->stock_hash; f->hashed = 1;
        }
        rc = fingerprint(f->current, &current); if (rc) goto done;
        if (!same_hash(current, f->current_hash)) { rc = -2213; goto done; }
        rc = fingerprint(t->target[i], &t->hash[i]); if (rc) goto done;
        if (eq(t->target[i], f->stock)) {
            if (!same_hash(t->hash[i], f->stock_hash)) { rc = -2213; goto done; }
        } else {
            for (j = 0; j < state.history_count; j++) if (eq(t->target[i], state.history[j].path)) break;
            if (j < state.history_count) {
                if (!same_hash(t->hash[i], state.history[j].hash)) { rc = -2213; goto done; }
            } else needed++;
            for (j = 0; j < state.count; j++) if (eq(t->target[i], state.family[j].stock)) { rc = -2213; goto done; }
        }
        if (!f->implicit || !eq(t->target[i], f->stock)) {
            t->paths[i] = duplicate(t->target[i]);
            if (!t->paths[i]) { rc = -2205; goto done; }
        }
        if (f->implicit && !f->node && t->paths[i]) {
            t->nodes[i] = alloc(16);
            t->names[i] = duplicate(f->name);
            if (!t->nodes[i] || !t->names[i]) { rc = -2205; goto done; }
        }
    }
    if (needed > HISTORY - state.history_count) { rc = -2212; goto done; }
    for (i = 0; i < t->resources; i++) {
        struct replacement *r = &t->res[i];
        r->fresh = prepare(state.family[r->family].name, t->target[r->family], r->key);
        if (!r->fresh) { rc = -2208; goto done; }
    }
    /* Unused outline families still need file/engine validation before their
     * registry is published. Emoji factories without a native outline refuse. */
    for (i = 0; i < state.count; i++) if (t->dirty[i]) {
        uint32_t probe;
        for (j = 0; j < t->resources && t->res[j].family != i; j++) {}
        if (j < t->resources) continue;
        probe = prepare(state.family[i].name, t->target[i], 18u);
        if (!probe) { rc = -2208; goto done; }
        destroy(probe);
    }
    rc = registry(); if (rc) goto done;
    if (call(0x0c55ad24u, 0, 0, 0)) { rc = 1; goto done; }
    /* Factory leaves don't dispatch UI callbacks. Before commit confirm every
     * captured record/wrapper still has its exact owner and copied descriptor. */
    for (i = 0; i < t->resources; i++) {
        struct replacement *r = &t->res[i];
        if (rd(r->node + (r->idle ? 40u : 0u)) != r->font ||
            descriptor(r->font, state.family[r->family].current, r->key)) { rc = -2206; goto done; }
    }
    for (i = 0; i < t->wrappers; i++) if (rd(t->wrapper[i].pointer + 36) != t->wrapper[i].record) { rc = -2206; goto done; }
    /* No allocation or UI callbacks during publication. Preserve every native
     * wrapper address, fallback (+28), user data (+32), record (+36) and links. */
    for (i = 0; i < t->resources; i++) if (!t->res[i].idle) {
        struct replacement *r = &t->res[i]; wr(r->node, r->fresh);
        for (j = 0; j < t->wrappers; j++) if (t->wrapper[j].record == r->node)
            for (k = 0; k < 28u; k += 4u) wr(t->wrapper[j].pointer + k, rd(r->fresh + k));
    }
    for (i = 0; i < state.count; i++) if (t->dirty[i]) {
        struct family *f = &state.family[i]; uint32_t old = f->path_ptr;
        if (t->nodes[i]) {
            uint32_t head = state.manager + 24u, tail = rd(head + 8u);
            f->node = t->nodes[i]; t->nodes[i] = 0;
            f->name_ptr = t->names[i]; t->names[i] = 0;
            wr(f->node, f->name_ptr);
            wr(f->node + 4u, t->paths[i]);
            wr(f->node + 8u, tail);
            if (tail) wr(tail + 12u, f->node);
            else wr(head + 4u, f->node);
            wr(head + 8u, f->node);
        } else if (!t->paths[i]) {
            uint32_t head = state.manager + 24u, node = f->node;
            uint32_t prev = rd(node + 8u), next = rd(node + 12u);
            if (prev) wr(prev + 12u, next);
            else wr(head + 4u, next);
            if (next) wr(next + 8u, prev);
            else wr(head + 8u, prev);
            free_native(node); free_native(f->name_ptr);
            f->node = f->name_ptr = 0;
        } else {
            wr(f->node + 4u, t->paths[i]);
        }
        f->path_ptr = t->paths[i]; t->paths[i] = 0;
        copy(f->current, t->target[i]); f->current_hash = t->hash[i];
        if (!eq(f->current, f->stock)) {
            for (j = 0; j < state.history_count; j++) if (eq(f->current, state.history[j].path)) break;
            if (j == state.history_count) {
                copy(state.history[j].path, f->current); state.history[j].hash = f->current_hash;
                state.history_count++;
            }
        }
        /* Keep the original registry allocation alive: registration may lend
         * ROM/startup storage on this v9 build. Only our duplicates are freed. */
        if (old != f->stock_ptr) free_native(old);
        (*changed)++;
    }
    for (i = 0; i < t->resources; i++) {
        struct replacement *r = &t->res[i];
        if (r->idle) {
            (void)call(0x0c31f3ceu, rd(state.manager + 556), r->node, 0); free_native(r->node);
            destroy(r->fresh);
        }
        destroy(r->font); r->fresh = 0;
    }
    rc = refresh_screens();
    if (rc) rh_font_reload_disable();
done:
    for (i = t->resources; i > 0; i--) if (t->res[i - 1].fresh) destroy(t->res[i - 1].fresh);
    for (i = 0; i < state.count; i++) {
        free_native(t->paths[i]); free_native(t->nodes[i]); free_native(t->names[i]);
        dirty += t->dirty[i];
    }
    (void)dirty;
    rh_platform_free(t); state.busy = 0; return rc;
}
