/* O66 3.1.28 native surfaces and event-driven blur, adapted from Magic
 * 6ac3b1a (AGPL-3.0). Configuration and file handles belong to Corona. */
#define VIEW_W 212u
#define VIEW_H 520u
enum o66_surface { RH_O66_LAUNCHER, RH_O66_CONTROL, RH_O66_NOTIFICATIONS, RH_O66_WIDGETS };
/* Exact little-endian style entry: pointer32 + selector24 + flags8.
 * Move our external style only; preserve native transitions and relative order. */
static inline int o66_bg_style_priority(uint32_t *entries, unsigned count, unsigned at) {
    unsigned first, i;
    uint32_t a, b;
    if (!entries || count > 63u || at >= count) return 0;
    for (first = 0; first < at && ((entries[first * 2u + 1u] >> 24) & 2u); first++) {}
    if (at <= first) return 0;
    a = entries[at * 2u]; b = entries[at * 2u + 1u];
    for (i = at; i > first; i--) {
        entries[i * 2u] = entries[i * 2u - 2u];
        entries[i * 2u + 1u] = entries[i * 2u - 1u];
    }
    entries[first * 2u] = a; entries[first * 2u + 1u] = b;
    return 1;
}
struct o66_bg_guard {
    void (*deleted)(void *, void *);
    void *cookie;
};
enum { RH_BG_FACE_DRAWN = 1, RH_BG_PANEL_MOVED = 2 };
#define O66_BLUR_WIDTH 48u
#define O66_BLUR_HEIGHT 123u
#define O66_BLUR_SCRATCH_BYTES (O66_BLUR_WIDTH * O66_BLUR_HEIGHT * 6u)

_Static_assert(O66_BLUR_WIDTH * O66_BLUR_HEIGHT * 3u >= 256u * 7u * sizeof(uint16_t),
               "box-pass scratch must fit two expanded rows and the coordinate map");

/* Sliding windows preserve the old three box passes and edge rounding. */
static void box_line(const uint8_t *in, uint8_t *out, unsigned n, unsigned step) {
    unsigned sum[3], count = 3u, i, c;
    for (c = 0; c < 3u; c++) sum[c] = in[c] + in[step + c] + in[2u * step + c];
    for (i = 0; i < n; i++) {
        for (c = 0; c < 3u; c++) out[i * step + c] = (uint8_t)((sum[c] + count / 2u) / count);
        if (i >= 2u) {
            for (c = 0; c < 3u; c++) sum[c] -= in[(i - 2u) * step + c];
            count--;
        }
        if (i + 3u < n) {
            for (c = 0; c < 3u; c++) sum[c] += in[(i + 3u) * step + c];
            count++;
        }
    }
}
static void blur_rgb888(uint8_t *src, uint8_t *tmp) {
    unsigned pass, x, y;
    for (pass = 0; pass < 3u; pass++) {
        for (y = 0; y < O66_BLUR_HEIGHT; y++)
            box_line(src + y * O66_BLUR_WIDTH * 3u, tmp + y * O66_BLUR_WIDTH * 3u, O66_BLUR_WIDTH, 3u);
        for (x = 0; x < O66_BLUR_WIDTH; x++)
            box_line(tmp + x * 3u, src + x * 3u, O66_BLUR_HEIGHT, O66_BLUR_WIDTH * 3u);
    }
}
static void expand_row(const uint8_t *in, uint16_t *out, const uint16_t *map, unsigned width) {
    unsigned x, c;
    for (x = 0; x < width; x++) {
        unsigned x0 = map[x] >> 8, dx = map[x] & 255u;
        unsigned x1 = x0 + (x0 + 1u < O66_BLUR_WIDTH);
        for (c = 0; c < 3u; c++) out[x * 3u + c] = (uint16_t)(
            in[x0 * 3u + c] * (256u - dx) + in[x1 * 3u + c] * dx);
    }
}
static int o66_blur_rgb565_update(uint16_t *pixels, unsigned stride, unsigned width,
                         unsigned height, void *scratch,
                         uint64_t *signature, const uint64_t *previous) {
    enum { W = O66_BLUR_WIDTH, H = O66_BLUR_HEIGHT };
    uint8_t *low = scratch, *tmp = low + W * H * 3u;
    uint16_t *rows[2] = {(uint16_t *)tmp, (uint16_t *)tmp + width * 3u};
    uint16_t *map = rows[1] + width * 3u;
    unsigned cached[2] = {H, H};
    unsigned x, y, left = (width - VIEW_W) / 2u, top = (height - VIEW_H) / 2u;
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        unsigned xx, yy, sum[3] = {0}, count = 0;
        for (yy = y * VIEW_H / H; yy < (y + 1u) * VIEW_H / H; yy++)
            for (xx = x * VIEW_W / W; xx < (x + 1u) * VIEW_W / W; xx++) {
                unsigned p = pixels[(top + yy) * stride + left + xx];
                unsigned r = p >> 11, g = (p >> 5) & 63u, b = p & 31u;
                sum[0] += (r << 3) | (r >> 2);
                sum[1] += (g << 2) | (g >> 4);
                sum[2] += (b << 3) | (b >> 2);
                count++;
            }
        for (xx = 0; xx < 3u; xx++) low[(y * W + x) * 3u + xx] =
            (uint8_t)((sum[xx] + count / 2u) / count);
    }
    if (signature) {
        uint64_t hash = UINT64_C(14695981039346656037) ^ ((width << 16) | height);
        for (x = 0; x < W * H * 3u; x++)
            hash = (hash ^ low[x]) * UINT64_C(1099511628211);
        *signature = hash;
        if (previous && *previous == hash) return 2;
    }
    blur_rgb888(low, tmp);
    /* Reuse the finished box-pass scratch. Horizontal interpolation is shared
     * across output scanlines; rounding still occurs only after both axes. */
    for (x = 0; x < width; x++) {
        unsigned sx = x < left ? 0u : x - left;
        int fx;
        if (sx >= VIEW_W) sx = VIEW_W - 1u;
        fx = (int)((sx * 2u + 1u) * W * 128u / VIEW_W) - 128;
        if (fx < 0) fx = 0;
        if (fx > (W - 1) * 256) fx = (W - 1) * 256;
        map[x] = (uint16_t)fx;
    }
    for (y = 0; y < height; y++) {
        unsigned sy = y < top ? 0u : y - top, y0, y1, dy, a, b;
        int fy;
        if (sy >= VIEW_H) sy = VIEW_H - 1u;
        fy = (int)((sy * 2u + 1u) * H * 128u / VIEW_H) - 128;
        if (fy < 0) fy = 0;
        if (fy > (H - 1) * 256) fy = (H - 1) * 256;
        y0 = (unsigned)fy >> 8; y1 = y0 + (y0 + 1u < H); dy = (unsigned)fy & 255u;
        if (cached[0] != y0 && cached[1] != y0) {
            unsigned slot = cached[0] == y1 ? 1u : 0u;
            expand_row(low + y0 * W * 3u, rows[slot], map, width); cached[slot] = y0;
        }
        if (cached[0] != y1 && cached[1] != y1) {
            unsigned slot = cached[0] == y0 ? 1u : 0u;
            expand_row(low + y1 * W * 3u, rows[slot], map, width); cached[slot] = y1;
        }
        a = cached[0] == y0 ? 0u : 1u; b = cached[0] == y1 ? 0u : 1u;
        for (x = 0; x < width; x++) {
            unsigned c, rgb[3];
            for (c = 0; c < 3u; c++) {
                unsigned value = (rows[a][x * 3u + c] * (256u - dy) +
                                  rows[b][x * 3u + c] * dy + 32768u) >> 16;
                rgb[c] = (value * 60u + 50u) / 100u;
            }
            pixels[y * stride + x] = (uint16_t)(
                (((rgb[0] * 31u + 127u) / 255u) << 11) |
                (((rgb[1] * 63u + 127u) / 255u) << 5) |
                ((rgb[2] * 31u + 127u) / 255u));
        }
    }
    return 1;
}

/* O66NFC 3.1.28 LVGL v9. Draw on the current layer with 32-bit screen
 * coordinates; snapshots and styles retain their native owners until fenced. */

#define N(a,t) ((t)(uintptr_t)(a))
#define CONTROL_CENTER_SLOT RH_LB_CONTROL_PRESENTER_SLOT
#define WIDGET_PAGE_CLASS RH_LB_FONT_FALLBACK
#define WIDGET_PAGE_ALT_CLASS RH_LB_OBJECT_CLASS
static uint32_t object_word(const void *p,unsigned n) { return *(const volatile uint32_t *)((const uint8_t *)p+n); }
static void *ptr(const void *p,unsigned n) { return (void *)(uintptr_t)object_word(p,n); }
static void *native_slot(uint32_t a) { return *(void *volatile *)(uintptr_t)a; }
static int deleting(void *p) { return ((const uint8_t *)p)[51]&16u; }
static unsigned children(void *p) {
    const uint8_t *s=ptr(p,8);
    unsigned n=s ? *(const uint16_t *)(s+44) : 0;
    return n<=1024u ? n : 0;
}
static void *child(void *p,unsigned n) { return N(RH_LB_OBJECT_GET_CHILD,void *(*)(void *,int))(p,(int)n); }
static int visible(void *p) {
    for(unsigned i=0;p && i<32;i++,p=ptr(p,4))
        if(deleting(p) || (object_word(p,44)&1u)) return 0;
    return !p;
}
static int full(void *p) {
    const int32_t *a=(const int32_t *)((const uint8_t *)p+28);
    return a[2]-a[0]+1==212 && a[3]-a[1]+1==520;
}
static void deleted(void *e) {
    struct o66_bg_guard *g=ptr(e,12);
    if((*(const uint16_t *)((const uint8_t *)e+8)&0x7fffu)==35u &&
        ptr(e,0)==ptr(e,4) && g && g->deleted) g->deleted(g->cookie,ptr(e,0));
}
static int o66_bg_guard(void *p,struct o66_bg_guard *g) {
    return N(RH_LB_OBJECT_EVENT_ADD,void *(*)(void *,void (*)(void *),unsigned,void *))(p,deleted,35u,g)!=0;
}
static void *watched_face,*identity_face;
static uintptr_t identity_engine,identity_selection;
static uint32_t epoch;
static unsigned activity, snapshotting;
static void *live_face;
static void face_deleted(void *cookie,void *p) {
    (void)cookie;
    if(watched_face==p) watched_face=0;
    if(identity_face==p) identity_face=0;
    if(live_face==p) live_face=0;
}
static void face_event(void *e) {
    void *p=ptr(e,0);
    unsigned code=*(const uint16_t *)((const uint8_t *)e+8)&0x7fffu;
    if(p!=watched_face || p!=ptr(e,4)) return;
    if(code==35) {
        face_deleted(0,p);
        activity&=~RH_BG_FACE_DRAWN;
    } else if(code==23 && !snapshotting) activity|=RH_BG_FACE_DRAWN;
}
static unsigned budget;
static void scan(void *p,unsigned depth,void (*found)(void *,unsigned)) {
    uint32_t cls;
    if(!p || depth>24 || !budget || deleting(p)) return;
    budget--;
    if(p==native_slot(RH_LB_WATCHFACE_ROOT)) {
        live_face=p;
        if(watched_face!=p &&
           N(RH_LB_OBJECT_EVENT_ADD,void *(*)(void *,void (*)(void *),unsigned,void *))(p,face_event,0,0))
            watched_face=p;
    }
    if(p==native_slot(RH_LB_MAIN_ROOT_SLOT) || p==native_slot(RH_LB_MORE_ROOT_SLOT)) found(p,RH_O66_LAUNCHER);
    else if(p==native_slot(RH_LB_MAIN_OWNER)) found(p,RH_O66_NOTIFICATIONS);
    else if(p==native_slot(CONTROL_CENTER_SLOT)) found(p,RH_O66_CONTROL);
    else {
        cls=object_word(p,0);
        if((cls==WIDGET_PAGE_CLASS || cls==WIDGET_PAGE_ALT_CLASS) && full(p))
            found(p,RH_O66_WIDGETS);
    }
    for(unsigned i=0;i<children(p) && budget;i++) scan(child(p,i),depth+1,found);
}
static void o66_bg_discover(void (*found)(void *,unsigned)) {
    uint32_t d,prev=0;unsigned count=0;
    live_face=0;
    /* The LVGL list stores node size, head and tail in consecutive words.
     * Derive the head from the same list as the font reload boundary. */
    if(word(RH_FW_FR_DISPLAY_LIST)!=RH_FW_DISPLAY_NODE_SIZE) return;
    budget=4096;
    for(d=word(RH_FW_FR_DISPLAY_LIST+4u);d && count++<4 && budget;
        prev=d,d=word(d+RH_FW_DISPLAY_NODE_SIZE+4u)) {
        if((d&3u) || !ram(d,RH_FW_DISPLAY_NODE_SIZE+8u) ||
           word(d+RH_FW_DISPLAY_NODE_SIZE)!=prev) return;
        uint32_t screens=word(d+684u),n=word(d+712u);
        if(!screens || n>64 || (screens&3u) || !ram(screens,n*4u)) continue;
        for(unsigned i=0;i<n && budget;i++) {
            uint32_t root=word(screens+i*4u);
            if(!(root&3u) && ram(root,52u)) scan((void *)(uintptr_t)root,0,found);
        }
    }
}
static void cover_scan(void *p,unsigned depth,unsigned *left,void (*visit)(void *)) {
    if(!p || depth>16 || !*left || deleting(p)) return;
    --*left;
    const int32_t *a=(const int32_t *)((const uint8_t *)p+28);
    if(a[2]-a[0]+1>=196 && a[3]-a[1]+1>=430) visit(p);
    for(unsigned i=0;i<children(p) && *left;i++) cover_scan(child(p,i),depth+1,left,visit);
}
static void o66_bg_covers(void *p,void (*visit)(void *)) {
    unsigned left=512;
    for(unsigned i=0;i<children(p) && left;i++) cover_scan(child(p,i),0,&left,visit);
}
struct token {
    uint32_t style[3];
    void *owner;
    const void *source;
    struct o66_bg_guard *guard;
    unsigned used,dead,fixed,positioned;
    int32_t x,y;
};
static struct token tokens[32];
static uint32_t transparent[3];
static unsigned transparent_ready;
static unsigned styles(void *p) { return (*(const uint16_t *)((const uint8_t *)p+50)>>4)&63u; }
static int attach(void *p,void *style) {
    unsigned n=styles(p),i;uint32_t *e=ptr(p,12);
    for(i=0;i<n && e[i*2]!=(uint32_t)(uintptr_t)style;i++) {}
    if(i==n) {
        if(n>=63) return 0;
        N(RH_LB_OBJECT_ADD_STYLE,void (*)(void *,void *,uint32_t))(p,style,0);
        n=styles(p);e=ptr(p,12);
        for(i=0;i<n && e[i*2]!=(uint32_t)(uintptr_t)style;i++) {}
    }
    if(i==n) return 0;
    if(o66_bg_style_priority(e,n,i)) N(RH_FW_OBJECT_STYLE_REFRESH,void (*)(void *,unsigned,unsigned))(p,0,255);
    return 1;
}
static void draw(void *layer,const void *source,const int32_t *area) {
    int32_t saved[4],clip[4],screen[4]={0,0,211,519};uint32_t dsc[23];
    if(!layer || !source) return;
    for(unsigned i=0;i<4;i++) saved[i]=((int32_t *)layer)[6+i];
    for(unsigned i=0;i<2;i++) {
        clip[i]=saved[i]>area[i] ? saved[i] : area[i];
        if(clip[i]<screen[i]) clip[i]=screen[i];
        clip[i+2]=saved[i+2]<area[i+2] ? saved[i+2] : area[i+2];
        if(clip[i+2]>screen[i+2]) clip[i+2]=screen[i+2];
    }
    if(clip[0]>clip[2] || clip[1]>clip[3]) return;
    N(RH_LB_DRAW_IMAGE_INIT,void (*)(void *))(dsc);
    dsc[7]=(uint32_t)(uintptr_t)source;
    for(unsigned i=0;i<4;i++) ((int32_t *)layer)[6+i]=clip[i];
    N(RH_CN_DRAW_IMAGE,void (*)(void *,const void *,const void *))(layer,dsc,screen);
    for(unsigned i=0;i<4;i++) ((int32_t *)layer)[6+i]=saved[i];
}
static void event(void *e) {
    struct token *t=ptr(e,12);
    unsigned code=*(const uint16_t *)((const uint8_t *)e+8)&0x7fffu;
    if(!t || !t->used || ptr(e,0)!=t->owner || ptr(e,4)!=t->owner) return;
    if(code==20 && t->fixed) { /* v9 cover check: force this ancestor into redraw. */
        uint32_t *cover=ptr(e,16);if(cover) *cover=2;return;
    }
    if(code==23 && t->fixed) {
        const int32_t *a=(const int32_t *)((const uint8_t *)t->owner+28);
        if(t->positioned && (t->x!=a[0] || t->y!=a[1])) activity|=RH_BG_PANEL_MOVED;
        t->positioned=1;t->x=a[0];t->y=a[1];
        draw(ptr(e,16),t->source,a);return;
    }
    if(code!=35) return;
    t->owner=0;t->dead=1;
    if(t->guard && t->guard->deleted) t->guard->deleted(t->guard->cookie,t);
}
static void o66_bg_collect(void) {
    for(unsigned i=0;i<32;i++) if(tokens[i].used && tokens[i].dead) {
        N(RH_LB_STYLE_RESET,void (*)(void *))(tokens[i].style);
        tokens[i].used=tokens[i].dead=0;tokens[i].guard=0;
    }
}
static void o66_bg_delete(void *handle);
static void *o66_bg_image(void *p,const void *source,struct o66_bg_guard *g,int fixed) {
    unsigned i;
    if(styles(p)>=63) return 0;
    for(i=0;i<32 && tokens[i].used;i++) {}
    if(i==32) return 0;
    struct token *t=&tokens[i];t->used=1;t->dead=0;t->owner=p;t->source=source;t->guard=g;t->fixed=fixed;t->positioned=0;
    N(RH_LB_STYLE_INIT,void (*)(void *))(t->style);
    N(RH_LB_STYLE_SET_PROP,void (*)(void *,unsigned,uint32_t))(t->style,40,fixed ? 0u : (uint32_t)(uintptr_t)source);
    N(RH_LB_STYLE_SET_PROP,void (*)(void *,unsigned,uint32_t))(t->style,41,255);
    N(RH_LB_STYLE_SET_PROP,void (*)(void *,unsigned,uint32_t))(t->style,29,0);
    if(!N(RH_LB_OBJECT_EVENT_ADD,void *(*)(void *,void (*)(void *),unsigned,void *))(p,event,0,t)) {
        N(RH_LB_STYLE_RESET,void (*)(void *))(t->style);t->used=0;t->owner=0;return 0;
    }
    if(!attach(p,t->style)) { o66_bg_delete(t);return 0; }
    return t;
}
static void o66_bg_image_update(void *handle,const void *source) {
    struct token *t=handle;
    if(!t->used || !t->owner || !t->fixed) return;
    t->source=source;
    const int32_t *a=(const int32_t *)((const uint8_t *)t->owner+28);
    if(a[0]<212 && a[2]>=0 && a[1]<520 && a[3]>=0 && visible(t->owner))
        N(RH_O66_INVALIDATE,void (*)(void *))(t->owner);
}
static void o66_bg_delete(void *handle) {
    struct token *t=handle;
    if(!t || !t->used) return;
    if(t->owner) {
        N(RH_LB_OBJECT_REMOVE_STYLE,void (*)(void *,void *,uint32_t,uint32_t))(t->owner,t->style,0,0);
        N(RH_LB_OBJECT_EVENT_REMOVE,int (*)(void *,void (*)(void *)))(t->owner,event);
    }
    N(RH_LB_STYLE_RESET,void (*)(void *))(t->style);
    t->owner=0;t->used=t->dead=0;t->guard=0;
}
static void o66_bg_opacity(void *p,int apply) {
    if(!transparent_ready) {
        N(RH_LB_STYLE_INIT,void (*)(void *))(transparent);
        N(RH_LB_STYLE_SET_PROP,void (*)(void *,unsigned,uint32_t))(transparent,29,0);
        N(RH_LB_STYLE_SET_PROP,void (*)(void *,unsigned,uint32_t))(transparent,41,0);
        transparent_ready=1;
    }
    if(apply) (void)attach(p,transparent);
    else N(RH_LB_OBJECT_REMOVE_STYLE,void (*)(void *,void *,uint32_t,uint32_t))(p,transparent,0,0);
}
static int source_visible(void) {
    const int32_t *a;
    if(!live_face || live_face!=watched_face || !visible(live_face) || !full(live_face)) return 0;
    a=(const int32_t *)((const uint8_t *)live_face+28);
    return !a[0] && !a[1];
}
static void *o66_bg_snapshot(void) {
    if(!source_visible()) return 0;
    snapshotting=1;
    void *result=N(RH_CN_SNAPSHOT,void *(*)(void *,unsigned))(live_face,18);
    snapshotting=0;
    return result;
}
static unsigned o66_bg_take_activity(void) {
    unsigned result=activity;
    activity=0;
    return result;
}
static uintptr_t o66_bg_source(void) {
    uintptr_t engine,selection;
    if(!source_visible()) return 0;
    engine=(uintptr_t)native_slot(RH_LB_WATCHFACE_CACHE);selection=(uintptr_t)native_slot(RH_LB_MAIN_LIST);
    if(identity_face!=live_face || identity_engine!=engine || identity_selection!=selection) {
        if(!++epoch) ++epoch;
        identity_face=live_face;identity_engine=engine;identity_selection=selection;
    }
    return epoch;
}
static int o66_bg_fence(void) { return N(RH_CN_GPU_FINISH,int (*)(void))(); }
static void o66_bg_release(void *p) { N(RH_CN_SNAPSHOT_FREE,void (*)(void *))(p); }
static int o66_bg_filter(void *p,uint64_t *signature,const uint64_t *previous) {
    unsigned w=*(const uint16_t *)((const uint8_t *)p+4),h=*(const uint16_t *)((const uint8_t *)p+6);
    unsigned stride=*(const uint16_t *)((const uint8_t *)p+8),size=object_word(p,12);
    uint16_t *pixels=ptr(p,16);void *scratch;
    if((object_word(p,0)&65535u)!=(25u|(18u<<8)) || w<212 || h<520 || w>256 || h>564 ||
        w-212!=h-520 || ((w-212)&1u) || stride<w*2 || stride>512 || size<stride*h || !pixels) return 0;
    scratch=rh_platform_alloc(O66_BLUR_SCRATCH_BYTES);
    if(!scratch) return 0;
    /* Match the native GPU-to-CPU readback boundary before touching pixels. */
    typedef void (*readback_fn)(void *,uint32_t,unsigned,unsigned);
    readback_fn readback=(readback_fn)native_slot(RH_LB_FR_DRAW_SLOT);
    if(readback) readback(pixels,size,18,0);
    int result=o66_blur_rgb565_update(pixels,stride/2,w,h,scratch,signature,previous);
    rh_platform_free(scratch);
    if(result!=1) return result;
    /* Native VG command submission uses this bounded cache operation. */
    for(unsigned offset=0;offset<stride*h;offset+=0x8000u)
        N(RH_CN_VG_CACHE_SUBMIT,void (*)(void *,unsigned))((uint8_t *)pixels+offset,stride*h-offset);
#if defined(__arm__) || defined(__thumb__)
    __asm__ volatile("dsb sy" ::: "memory");
#endif
    return 1;
}

#define ROOTS 32u
#define COVERS 192u
struct surface {
    void *root, *image;
    unsigned kind;
    struct o66_bg_guard root_guard, image_guard;
};
struct cover {
    void *object;
    int applied;
    struct o66_bg_guard guard;
};
static struct surface surfaces[ROOTS];
static struct cover covers[COVERS];
static struct rh_backgrounds current;
static void *blur, *retired, *quarantine;
static int screen_state = -1;
static uintptr_t last_source;
static uint64_t last_signature;
static unsigned blur_requested, retry_ticks;
static int face_dirty;

static void copy_config(struct rh_backgrounds *out, const struct rh_backgrounds *in) {
    unsigned i, n;
    char *dest[4] = {out->launcher, out->control_center, out->notifications, out->widgets};
    const char *src[4] = {in->launcher, in->control_center, in->notifications, in->widgets};
    for (i = 0; i < 4u; i++) for (n = 0; n < RH_PATH; n++) {
        dest[i][n] = src[i][n];
        if (!src[i][n]) break;
    }
}

static const char *path_for(const struct rh_backgrounds *c, unsigned kind) {
    switch (kind) {
    case RH_O66_LAUNCHER: return c->launcher;
    case RH_O66_CONTROL: return c->control_center;
    case RH_O66_NOTIFICATIONS: return c->notifications;
    default: return c->widgets;
    }
}
static int read_exact(int fd, void *p, unsigned n) {
    unsigned done = 0;
    while (done < n) {
        int rc = rh_platform_read(fd, (uint8_t *)p + done, n - done);
        if (rc <= 0 || (unsigned)rc > n - done) return -1;
        done += (unsigned)rc;
    }
    return 0;
}
static int validate_image(const char *path) {
    uint8_t data[256];
    uint32_t header, total, remaining;
    int fd, rc;
    if (!path[0] || rh_background_is_blur(path)) return 0;
    fd = rh_platform_open(path, RH_FILE_READ);
    if (fd < 0) return -2220;
    uint32_t v9[3];
    rc=read_exact(fd,v9,sizeof(v9));
    header=rc ? 0u : v9[0];
    if(rc || (header&255u)!=25u || v9[1]!=(212u|(520u<<16)) ||
        ((header>>8)&255u)!=18u || (header>>16) || (v9[2]>>16) ||
        (v9[2]&65535u)<424u || (v9[2]&65535u)>512u || (v9[2]&1u)) {
        rh_platform_close(fd);return -2221;
    }
    total=(v9[2]&65535u)*520u;

    for (remaining = total; remaining; ) {
        unsigned n = remaining < sizeof(data) ? remaining : sizeof(data);
        if (read_exact(fd, data, n)) { rh_platform_close(fd); return -2221; }
        remaining -= n;
    }
    rc = rh_platform_read(fd, data, 1);
    rh_platform_close(fd);
    return rc == 0 ? 0 : -2221;
}
int rh_platform_backgrounds_stage(const struct rh_backgrounds *config) {
    if (!config) return -2143;
    for (unsigned i = 0; i < 4u; i++) {
        int rc = validate_image(path_for(config, i));
        if (rc) return rc;
    }
    return 0;
}
static int configured(const struct rh_backgrounds *c) {
    return c->launcher[0] || c->control_center[0] || c->notifications[0] || c->widgets[0];
}
static void root_deleted(void *cookie, void *object) {
    struct surface *s = cookie;
    if (s->root == object) s->root = 0;
    /* The adapter receives the same root DELETE and clears the style handle. */
}
static void image_deleted(void *cookie, void *object) {
    struct surface *s = cookie;
    if (s->image == object) s->image = 0;
}
static void cover_deleted(void *cookie, void *object) {
    struct cover *c = cookie;
    if (c->object == object) { c->object = 0; c->applied = 0; }
}
static void make_transparent(void *object) {
    unsigned i, free_slot = COVERS;
    for (i = 0; i < COVERS; i++) {
        if (covers[i].object == object) {
            if (!covers[i].applied) o66_bg_opacity(object, 1);
            covers[i].applied = 1; return;
        }
        if (!covers[i].object && free_slot == COVERS) free_slot = i;
    }
    if (free_slot == COVERS) return;
    struct cover *c = &covers[free_slot];
    c->guard.deleted = cover_deleted; c->guard.cookie = c;
    if (!o66_bg_guard(object, &c->guard)) return;
    c->object = object;
    o66_bg_opacity(object, 1); c->applied = 1;
}
static void discover(void *root, unsigned kind) {
    unsigned i, free_slot = ROOTS;
    struct surface *s = 0;
    const char *path;
    if (kind > RH_O66_WIDGETS) return;
    path = path_for(&current, kind);
    for (i = 0; i < ROOTS; i++) {
        if (surfaces[i].root == root) { s = &surfaces[i]; break; }
        if (!surfaces[i].root && !surfaces[i].image && free_slot == ROOTS) free_slot = i;
    }
    if (!s) {
        if (!path[0]) return;
        if (free_slot == ROOTS) return;
        s = &surfaces[free_slot];
        s->root_guard.deleted = root_deleted; s->root_guard.cookie = s;
        s->image_guard.deleted = image_deleted; s->image_guard.cookie = s;
        if (!o66_bg_guard(root, &s->root_guard)) return;
        s->root = root;
    }
    s->kind = kind;
    if (!path[0]) return;
    if (!s->image) {
        const void *source = rh_background_is_blur(path) ? blur : (const void *)path;
        if (!source) return;
        s->image = o66_bg_image(root, source, &s->image_guard, rh_background_is_blur(path));
        if (!s->image) return;
    }
    o66_bg_covers(root, make_transparent);
}
#ifdef RH_O66_PLATFORM_TEST
void rh_o66_test_discover(void) { o66_bg_discover(discover); }
#endif
static void detach(void) {
    unsigned i;
    for (i = 0; i < ROOTS; i++) if (surfaces[i].image) {
        void *image = surfaces[i].image;
        o66_bg_delete(image);
        surfaces[i].image = 0;
    }
    for (i = 0; i < COVERS; i++) if (covers[i].object && covers[i].applied) {
        o66_bg_opacity(covers[i].object, 0); covers[i].applied = 0;
    }
}
static int reap(void) {
    if (!retired && !quarantine) return 1;
    if (o66_bg_fence()) return 0;
    if (retired) o66_bg_release(retired);
    if (quarantine) o66_bg_release(quarantine);
    retired = quarantine = 0;
    return 1;
}
int rh_platform_backgrounds_commit(const struct rh_backgrounds *candidate) {
    unsigned i;
    unsigned needs_blur = 0;
    if (!candidate || !rh_o66_guard()) return -2143;
    o66_bg_collect();
    if (!reap()) return -2252;
    for (i = 0; i < 4u; i++)
        if (rh_background_is_blur(path_for(candidate, i))) needs_blur |= 1u << i;
    /* Applying a package or changing the region mask is not a capture request.
     * Keep the last good snapshot; the UI timer will sample a ready face. */
    detach();
    if (!needs_blur) {
        retired = blur;
        blur = 0;
        last_source = 0;
    }
    blur_requested = needs_blur;
    retry_ticks = 0;
    copy_config(&current, candidate);
    if (configured(&current)) o66_bg_discover(discover);
    (void)reap();
    (void)rh_platform_request_full_redraw();
    return 0;
}
void rh_o66_background_screen(int state) { screen_state = state; }
void rh_platform_backgrounds_poll(void) {
    if (!configured(&current) || !rh_o66_guard()) return;
    (void)reap();
    o66_bg_collect();
    o66_bg_discover(discover);
    unsigned activity = o66_bg_take_activity();
    uintptr_t source;
    void *next;
    uint64_t signature;
    int filtered;
    if (!blur_requested || !screen_state) { face_dirty = 0; return; }
    if (activity & RH_BG_FACE_DRAWN) face_dirty = 1;
    if (retry_ticks) { --retry_ticks; return; }
    if (retired || quarantine || (activity & RH_BG_PANEL_MOVED)) return;
    source = o66_bg_source();
    /* If screen state is unavailable, require a fresh native draw instead
     * of probing a potentially inactive display. Never capture a hidden face. */
    if (!source || (screen_state < 0 && !(activity & RH_BG_FACE_DRAWN)) ||
        (source == last_source && !face_dirty)) return;
    face_dirty = 0;
    next = o66_bg_snapshot();
    if (!next) { face_dirty = 1; retry_ticks = 3; return; }
    if (o66_bg_fence()) { quarantine = next; face_dirty = 1; retry_ticks = 3; return; }
    if (source != o66_bg_source()) { o66_bg_release(next); return; }
    filtered = o66_bg_filter(next, &signature, blur ? &last_signature : 0);
    if (filtered != 1) {
        o66_bg_release(next);
        if (filtered == 2) last_source = source;
        else { face_dirty = 1; retry_ticks = 3; }
        return;
    }
    /* Publish without replacing native styles or callbacks on scroll owners. */
    retired = blur;
    blur = next;
    last_signature = signature;
    last_source = source;
    for (unsigned i = 0; i < ROOTS; i++) {
        struct surface *s = &surfaces[i];
        if (!s->root || !(blur_requested & (1u << s->kind))) continue;
        if (s->image) o66_bg_image_update(s->image, blur);
    }
    /* First publication may have no bindings yet. */
    if (!retired) o66_bg_discover(discover);
}
