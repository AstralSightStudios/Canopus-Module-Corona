/* Exact P65 live background ownership; included by platform.c. Native snapshot
 * allocation/deletion remains native-owned. Module events draw before children
 * and temporarily show live foreground during native widget/notify swipes. */
#include "resource_hook_p65_background.h"
#ifndef P65_BG_NATIVE
#define P65_BG_NATIVE(address) (address)
#endif
#ifndef P65_BG_U32
#define P65_BG_U32(address) (*(volatile uint32_t *)(uintptr_t)(address))
#endif
#ifndef P65_BG_U8
#define P65_BG_U8(address) (*(volatile unsigned char *)(uintptr_t)(address))
#endif
#ifndef P65_BG_CALLBACK
#define P65_BG_CALLBACK(callback) ((uint32_t)(uintptr_t)(callback))
#endif
struct p65_bg_surface {
    uint32_t root_slot, image_slot, native_scroll;
    uint32_t root, owner, page, generation;
    unsigned swapped, busy;
    uint32_t panels[8];
    unsigned scan_ticks, entry_ticks;
    uint32_t seen_snapshot;
    int32_t phone_rect[4];
    unsigned phone_pending;
    char path[2][RH_PATH];
    unsigned path_index;
};
static struct p65_bg_surface p65_bg_surfaces[4] = {
    {.root_slot=RH_P65_BG_LAUNCHER_ROOT},
    {.root_slot=RH_P65_BG_CONTROL_ROOT},
    {.root_slot=RH_P65_BG_NOTIFY_ROOT,.image_slot=RH_P65_BG_NOTIFY_IMAGE,.native_scroll=RH_P65_BG_NOTIFY_SCROLL},
    {.root_slot=RH_P65_BG_WIDGET_ROOT,.image_slot=RH_P65_BG_WIDGET_IMAGE,.native_scroll=RH_P65_BG_WIDGET_SCROLL}
};
static unsigned p65_bg_busy,p65_bg_serial,p65_bg_wake;
static void p65_bg_event(void *event);
static void p65_bg_notify_scroll(void *event);
static void p65_bg_widget_scroll(void *event);
struct p65_bg_membership { uint32_t wanted,found,count; };
static int p65_bg_find(uint32_t object,void *cookie) {
    struct p65_bg_membership *m=cookie;
    if(++m->count>RH_RELOAD_LIMIT) return 2;
    if(object==m->wanted) {m->found=1;return 2;} return 0;
}
static int p65_bg_live(uint32_t object) {
    struct p65_bg_membership m={object,0,0};
    if(!object) return 0;
    ((void (*)(uint32_t,int (*)(uint32_t,void *),void *))(uintptr_t)
        P65_BG_NATIVE(RH_FW_OBJECT_TREE_WALK))(0,p65_bg_find,&m);
    return m.found!=0;
}
static uint32_t p65_bg_parent(uint32_t object) {
    return ((uint32_t (*)(uint32_t))(uintptr_t)P65_BG_NATIVE(RH_P65_BG_PARENT))(object);
}
static unsigned p65_bg_count(uint32_t object) {
    return ((uint32_t (*)(uint32_t))(uintptr_t)P65_BG_NATIVE(RH_P65_BG_EVENT_COUNT))(object);
}
static uint32_t *p65_bg_descriptor(uint32_t object,unsigned index) {
    return ((uint32_t *(*)(uint32_t,unsigned))(uintptr_t)P65_BG_NATIVE(RH_P65_BG_EVENT_GET))(object,index);
}
static uint32_t p65_bg_scroll_callback(struct p65_bg_surface *s) {
    return P65_BG_CALLBACK(s==&p65_bg_surfaces[2]?p65_bg_notify_scroll:p65_bg_widget_scroll);
}
static uint32_t *p65_bg_add(uint32_t object,uint32_t callback,unsigned filter,uint32_t generation) {
    return ((uint32_t *(*)(uint32_t,uint32_t,unsigned,uint32_t))(uintptr_t)
        P65_BG_NATIVE(RH_P65_BG_EVENT_ADD))(object,callback,filter,generation);
}
static void p65_bg_remove(uint32_t object,uint32_t callback) {
    unsigned n=0;
    while(n++<64 && ((int (*)(uint32_t,uint32_t))(uintptr_t)
        P65_BG_NATIVE(RH_P65_BG_EVENT_REMOVE))(object,callback)) {}
}
static int p65_bg_hidden(uint32_t object) {
    return ((int (*)(uint32_t,uint32_t))(uintptr_t)P65_BG_NATIVE(RH_P65_BG_HAS_FLAG))(object,1);
}
static void p65_bg_hide(uint32_t object,unsigned hide) {
    if(p65_bg_live(object) && !!p65_bg_hidden(object)!=!!hide)
        ((void (*)(uint32_t,uint32_t))(uintptr_t)
            P65_BG_NATIVE(hide?RH_P65_BG_ADD_FLAG:RH_P65_BG_CLEAR_FLAG))(object,1);
}
/* A module-owned blur provider uses native drawing allocations (not ctx->mem).
 * It is supplied before the surface functions and never accesses native pools. */
#ifdef P65_BG_TEST_BLUR
#include P65_BG_TEST_BLUR
#else
static uint32_t p65_bg_watchface(void) {
    uint32_t root=P65_BG_U32(RH_P65_BG_WATCHFACE_ROOT);
    return p65_bg_live(root)?root:0;
}
#define P65_BLUR_WATCHFACE() p65_bg_watchface()
#include "p65_blur_native.inc"
#endif
static const char *p65_bg_path(struct p65_bg_surface *s) {return s->path[s->path_index];}
static int p65_bg_pair(struct p65_bg_surface *s) {
    uint32_t image=P65_BG_U32(s->image_slot);
    return s->root && s->page && P65_BG_U32(s->root_slot)==s->root &&
        p65_bg_live(s->root) && p65_bg_live(s->page) && p65_bg_live(image) &&
        P65_BG_U32(image)==RH_FW_IMAGE_OBJECT_CLASS &&
        p65_bg_parent(image)==s->page && p65_bg_parent(s->root)==s->page;
}
static void p65_bg_native_foreground(struct p65_bg_surface *s) {
    uint32_t image;
    if(!s->swapped) return;
    if(p65_bg_pair(s)) {
        image=P65_BG_U32(s->image_slot);
        p65_bg_hide(image,0);
        if(p65_bg_pair(s) && image==P65_BG_U32(s->image_slot)) p65_bg_hide(s->root,1);
    }
    s->swapped=0;
}
static void p65_bg_live_foreground(struct p65_bg_surface *s) {
    uint32_t image;
    if(!p65_bg_pair(s)) {s->swapped=0;return;}
    image=P65_BG_U32(s->image_slot);
    if(p65_bg_hidden(s->root)) {
        p65_bg_hide(image,1);
        if(p65_bg_pair(s) && image==P65_BG_U32(s->image_slot)) {
            p65_bg_hide(s->root,0);
            if(p65_bg_pair(s)) s->swapped=1;
        }
    }
}
static int p65_bg_scroll_descriptors(struct p65_bg_surface *s,uint32_t from,uint32_t to) {
    unsigned n=p65_bg_count(s->owner),i,found=0;
    if(n>64) return 0;
    for(i=0;i<n;++i) {
        uint32_t *d=p65_bg_descriptor(s->owner,i);
        if(d && d[0]==from) {
            /* Original native callback has one descriptor per event filter. */
            if(d[1]!=s->page || (d[2]!=9 && d[2]!=11 && d[2]!=12 && d[2]!=19)) return 0;
            ++found;
        }
    }
    if(!found) return 0;
    for(i=0;i<n;++i) {uint32_t *d=p65_bg_descriptor(s->owner,i);if(d && d[0]==from) d[0]=to;}
    return 1;
}
#include "p65_status.inc"

/* A full-page list may paint black over the root. Only repaint the plain
 * backing of a container with children, before those children are drawn.
 * No widget style, image pixels or foreground state is rewritten. */
static unsigned p65_bg_panel_kind(struct p65_bg_surface *s,uint32_t obj) {
    uint32_t p=obj;
    for(unsigned depth=0;depth<4 && p && p!=s->root;++depth) p=p65_bg_parent(p);
    if(!s->root || p!=s->root || obj==s->root || P65_BG_U32(obj)==RH_FW_IMAGE_OBJECT_CLASS) return 0;
    int64_t w=(int32_t)P65_BG_U32(obj+36u)-(int64_t)(int32_t)P65_BG_U32(obj+28u)+1;
    int64_t h=(int32_t)P65_BG_U32(obj+40u)-(int64_t)(int32_t)P65_BG_U32(obj+32u)+1;
    int list=w>=360 && w<=432 && h>=300 && h<=4096;
    /* Rectangular Bluetooth, battery and bottom button wrappers in the
     * 432x514 control center. Leave round tiles and leaf icons alone. */
    int bar=s==&p65_bg_surfaces[1] && ((w==48 && h==48) || (w==64 && h==40) ||
            (w==240 && h>=48 && h<=160));
    if(!list && !bar) return 0;
    uint32_t (*style)(uint32_t,uint32_t,uint32_t)=
        (uint32_t (*)(uint32_t,uint32_t,uint32_t))(uintptr_t)P65_BG_NATIVE(RH_FW_OBJECT_STYLE_GET);
    return (style(obj,0,28)&0xffffffu)==0 && (style(obj,0,29)&255u)==255u &&
           !style(obj,0,12) && !style(obj,0,40);
}
struct p65_panel_scan {struct p65_bg_surface *s;unsigned visited,count;uint32_t found[8];};
static int p65_bg_candidate(uint32_t obj,void *cookie) {
    struct p65_panel_scan *scan=cookie;
    if(++scan->visited>RH_RELOAD_LIMIT || scan->count==8) return 2;
    if(obj==scan->s->root) return 0;
    if(p65_status_image(scan->s,obj)) {
        scan->found[scan->count++]=obj;
        return 0;
    }
    uint32_t p=p65_bg_parent(obj);
    if(!p || p==scan->s->root) return 0;
    for(unsigned i=0;i<scan->count;++i) if(scan->found[i]==p) return 0;
    if(p65_bg_panel_kind(scan->s,p)) scan->found[scan->count++]=p;
    return 0;
}
static void p65_bg_panels(struct p65_bg_surface *s) {
    if(!s->root || s==&p65_bg_surfaces[0] || !rh_background_is_blur(p65_bg_path(s))) return;
    if(s->scan_ticks) {--s->scan_ticks;return;}
    struct p65_panel_scan scan={.s=s};
    ((void (*)(uint32_t,int (*)(uint32_t,void *),void *))(uintptr_t)
        P65_BG_NATIVE(RH_FW_OBJECT_TREE_WALK))(s->root,p65_bg_candidate,&scan);
    s->scan_ticks=scan.count?7:2;
    for(unsigned j=0;j<scan.count;++j) {
        unsigned free_slot=8,i;
        for(i=0;i<8;++i) {
            if(s->panels[i]==scan.found[j]) break;
            if(!s->panels[i]) free_slot=i;
        }
        if(i<8 || free_slot==8) continue;
        if(p65_bg_add(scan.found[j],P65_BG_CALLBACK(p65_bg_event),0,s->generation)) {
            s->panels[free_slot]=scan.found[j];p65_bg_wake=1;
        }
    }
}
static void p65_bg_detach(struct p65_bg_surface *s) {
    uint32_t root=s->root,owner=s->owner;
    for(unsigned i=0;i<8;++i) {
        if(s->panels[i] && p65_bg_live(s->panels[i])) p65_bg_remove(s->panels[i],P65_BG_CALLBACK(p65_bg_event));
        s->panels[i]=0;
    }
    s->scan_ticks=s->entry_ticks=s->seen_snapshot=s->phone_pending=0;
    p65_bg_native_foreground(s);
    if(owner && p65_bg_live(owner)) {
        p65_bg_scroll_descriptors(s,p65_bg_scroll_callback(s),s->native_scroll);
        p65_bg_remove(owner,P65_BG_CALLBACK(p65_bg_event));
    }
    if(root && p65_bg_live(root)) p65_bg_remove(root,P65_BG_CALLBACK(p65_bg_event));
    s->root=s->owner=s->page=0;s->swapped=0;s->generation=++p65_bg_serial;
}
static void p65_bg_submit(uint32_t layer,const uint32_t *descriptor,const int32_t *area,
                          const int32_t *clip,int32_t x1,int32_t y1,int32_t x2,int32_t y2) {
    if(x1<clip[0]) x1=clip[0];
    if(y1<clip[1]) y1=clip[1];
    if(x2>clip[2]) x2=clip[2];
    if(y2>clip[3]) y2=clip[3];
    if(x1>x2 || y1>y2) return;
    P65_BG_U32(layer+24u)=(uint32_t)x1; P65_BG_U32(layer+28u)=(uint32_t)y1;
    P65_BG_U32(layer+32u)=(uint32_t)x2; P65_BG_U32(layer+36u)=(uint32_t)y2;
    ((void (*)(uint32_t,const void *,const int32_t *))(uintptr_t)
        P65_BG_NATIVE(RH_P65_BG_DRAW_IMAGE))(layer,descriptor,area);
}
static void p65_bg_draw_rect(struct p65_bg_surface *s,const int32_t rect[4],uint32_t layer,enum p65_status_kind status) {
    uint32_t source,descriptor[23],header[3]={0,0,0};
    int32_t area[4],saved[4],clip[4];unsigned i,w,h;
    const char *path=p65_bg_path(s);
    source=(uint32_t)p65_blur_source(path);
    if(!source || !layer || !s->root || P65_BG_U32(s->root_slot)!=s->root) return;
    if(((int (*)(uintptr_t,void *))(uintptr_t)P65_BG_NATIVE(RH_FW_IMAGE_GET_INFO))(source,header)!=1) return;
    w=header[1]&0xffffu;h=header[1]>>16;
    if(!w || !h || w>4096 || h>4096) return;
    for(i=0;i<4;++i) {
        int32_t bound=rect[i];
        int32_t screen=i==2?431:i==3?513:0;
        saved[i]=(int32_t)P65_BG_U32(layer+24u+4u*i);
        clip[i]=i<2?(saved[i]>bound?saved[i]:bound):(saved[i]<bound?saved[i]:bound);
        if(i<2 && clip[i]<screen) clip[i]=screen;
        if(i>=2 && clip[i]>screen) clip[i]=screen;
    }
    if(clip[0]>clip[2] || clip[1]>clip[3]) return;
    ((void (*)(void *))(uintptr_t)P65_BG_NATIVE(RH_P65_BG_IMAGE_DSC_INIT))(descriptor);
    descriptor[7]=source;
    descriptor[12]=432u*256u/w;descriptor[13]=514u*256u/h;
    descriptor[16]=descriptor[17]=0;
    area[0]=area[1]=0;area[2]=(int32_t)w-1;area[3]=(int32_t)h-1;
    if(!status) {
        p65_bg_submit(layer,descriptor,area,clip,clip[0],clip[1],clip[2],clip[3]);
    } else {
        int32_t x=rect[0],y=rect[1];
        int rows=status==P65_BUBBLE?100:48;
        for(int row=0;row<rows;) {
            int l,r,end=row+1;
            p65_status_span(status,row,&l,&r);
            while(end<rows) {
                int next_l,next_r;p65_status_span(status,end,&next_l,&next_r);
                if(next_l!=l || next_r!=r) break;
                ++end;
            }
            if(l>r) p65_bg_submit(layer,descriptor,area,clip,clip[0],y+row,clip[2],y+end-1);
            else {
                p65_bg_submit(layer,descriptor,area,clip,clip[0],y+row,x+l-1,y+end-1);
                p65_bg_submit(layer,descriptor,area,clip,x+r+1,y+row,clip[2],y+end-1);
            }
            row=end;
        }
    }
    for(i=0;i<4;++i) P65_BG_U32(layer+24u+4u*i)=(uint32_t)saved[i];
}
static void p65_bg_draw(struct p65_bg_surface *s,uint32_t obj,uint32_t layer,enum p65_status_kind status) {
    int32_t rect[4];
    for(unsigned i=0;i<4;++i) rect[i]=(int32_t)P65_BG_U32(obj+28u+4u*i);
    if(s==&p65_bg_surfaces[1] && obj!=s->root && rh_background_is_blur(p65_bg_path(s))) {
        /* Capture coordinates, never a borrowed widget or layer pointer.
         * A cached header can draw the battery without a phone image event. */
        int32_t x=rect[0],y=rect[1];
        int64_t w=(int64_t)rect[2]-x+1,h=(int64_t)rect[3]-y+1;
        int battery=(x==212 && w==64 && ((h==40 && !status) || (h==48 && status==P65_BATTERY))) ||
                    (x==196 && w==96 && h==48 && status==P65_CHARGING);
        if(battery && y>=-47 && y<=517) {
            x-=56;
            if(h==40) y-=4;
            s->phone_rect[0]=x;s->phone_rect[1]=y;
            s->phone_rect[2]=x+47;s->phone_rect[3]=y+47;
            s->phone_pending=1;
        }
    }
    p65_bg_draw_rect(s,rect,layer,status);
}
/* Queue a bounded burst on the owner timer. Never traverse the tree inside
 * a child/scroll notification. The root often outlives the notification list. */
static void p65_bg_entry(struct p65_bg_surface *s) {
    if(s!=&p65_bg_surfaces[0] && rh_background_is_blur(p65_bg_path(s)))
        s->entry_ticks=16;
}
static void p65_bg_event(void *event) {
    uint32_t object=*(uint32_t *)event,target=((uint32_t *)event)[1],generation=((uint32_t *)event)[3];
    unsigned code=*(uint16_t *)((char *)event+8)&0x7fffu,i;
    if(object!=target) return;
    for(i=0;i<4;++i) {
        struct p65_bg_surface *s=&p65_bg_surfaces[i];
        if(generation!=s->generation) continue;
        if(code==RH_P65_BG_DELETE && (object==s->root || object==s->owner)) {
            /* DELETE owns object memory; don't unregister the current event. */
            if(object==s->root) s->root=0;
            if(object==s->owner) s->owner=0;
            s->swapped=0;s->generation=++p65_bg_serial;
            return;
        }
        if(object==s->root && (code==9 || code==36 || code==38)) {
            p65_bg_entry(s);return;
        }
        if(s==&p65_bg_surfaces[1] && object==s->root) {
            if(code==RH_P65_BG_DRAW_MAIN_BEGIN || code==RH_P65_BG_DRAW_MAIN_END)
                s->phone_pending=0;
            if(code==27u && s->phone_pending) {
                s->phone_pending=0;
                if(!s->busy && rh_background_is_blur(p65_bg_path(s)))
                    p65_bg_draw_rect(s,s->phone_rect,((uint32_t *)event)[4],P65_PHONE_SLOT);
                return;
            }
        }
        enum p65_status_kind status=P65_NONE;
        if(object!=s->root) {
            unsigned j=0;
            while(j<8 && s->panels[j]!=object) ++j;
            if(j==8 || !object) return;
            if(code==RH_P65_BG_DELETE) {s->panels[j]=0;s->scan_ticks=0;p65_bg_entry(s);return;}
            if(code!=RH_P65_BG_DRAW_MAIN_END && code!=27u) return;
            status=p65_status_image(s,object);
            /* A swipe can capture MAIN_END before POST_END. Treat file-backed
             * phone images like the battery. Only a composite slot needs a
             * second pass after its children; the empty notice is post-only. */
            if(code==27u) {
                if(status==P65_BUBBLE || (status==P65_PHONE_SLOT && !s->busy))
                    p65_bg_draw(s,object,((uint32_t *)event)[4],status);
                return;
            }
            if(status==P65_BUBBLE) return;
            if(code!=RH_P65_BG_DRAW_MAIN_END || (!status && !p65_bg_panel_kind(s,object))) return;
        }
        /* A touch drag can synchronously capture the notification page inside
         * the scroll callback. Do not suppress the already published background
         * during that draw. No screenshot allocation or capture is done here. */
        if(code==RH_P65_BG_DRAW_MAIN_END && p65_bg_path(s)[0] &&
           (!s->busy || (s==&p65_bg_surfaces[2] && rh_background_is_blur(p65_bg_path(s)))))
            p65_bg_draw(s,object,((uint32_t *)event)[4],status);
    }
}
static void p65_bg_scroll(struct p65_bg_surface *s,void *event) {
    unsigned code=*(uint16_t *)((char *)event+8)&0x7fffu;
    uint32_t generation=s->generation;
    if(s->busy || !s->owner || *(uint32_t *)event!=s->owner || ((uint32_t *)event)[3]!=s->page) return;
    s->busy=1;
    if(code==9 || code==11) p65_bg_native_foreground(s);
    ((void (*)(void *))(uintptr_t)P65_BG_NATIVE(s->native_scroll))(event);
    if(generation==s->generation && s->root && P65_BG_U32(s->root_slot)==s->root && p65_bg_path(s)[0])
        p65_bg_live_foreground(s);
    if(generation==s->generation && (code==9 || code==11)) p65_bg_entry(s);
    if(code==9 && rh_background_is_blur(p65_bg_path(s)) &&
       (s!=&p65_bg_surfaces[2] || !p65_blur_source(p65_bg_path(s)))) p65_blur_reset();
    s->busy=0;
}
static void p65_bg_notify_scroll(void *event) {p65_bg_scroll(&p65_bg_surfaces[2],event);}
static void p65_bg_widget_scroll(void *event) {p65_bg_scroll(&p65_bg_surfaces[3],event);}
static int p65_bg_registered(struct p65_bg_surface *s) {
    unsigned i,n=p65_bg_count(s->root),found=0;
    if(n>64) return 0;
    for(i=0;i<n;++i) {
        uint32_t *d=p65_bg_descriptor(s->root,i);
        if(d && d[0]==P65_BG_CALLBACK(p65_bg_event) && d[1]==s->generation && d[2]==0) ++found;
    }
    return found==1;
}
static void p65_bg_bind(struct p65_bg_surface *s) {
    uint32_t root=P65_BG_U32(s->root_slot),page,owner,generation;uint32_t *e;
    if(!p65_bg_path(s)[0]) {if(s->root||s->owner)p65_bg_detach(s);return;}
    if(!root || root!=s->root || !p65_bg_live(root) || !p65_bg_registered(s)) {
        unsigned attached=s->root || s->owner;
        for(unsigned i=0;i<8;++i) attached|=s->panels[i]!=0;
        if(attached) p65_bg_detach(s);
        if(!p65_bg_live(root)) return;
        s->root=root;s->generation=++p65_bg_serial;generation=s->generation;
        e=p65_bg_add(root,P65_BG_CALLBACK(p65_bg_event),0,s->generation);
        if(!e || s->root!=root || s->generation!=generation || P65_BG_U32(s->root_slot)!=root || !p65_bg_live(root)) {p65_bg_detach(s);return;}
        p65_bg_entry(s);
    }
    /* Keep root/list rendering independent of optional native swipe support.
     * A late-created page or unavailable scroll binding is retried next poll. */
    if(!s->native_scroll || s->owner) return;
    page=p65_bg_parent(root);if(!p65_bg_live(page)) return;
    owner=p65_bg_parent(page);if(!p65_bg_live(owner)) return;
    s->page=page;s->owner=owner;
    if(!p65_bg_add(owner,P65_BG_CALLBACK(p65_bg_event),RH_P65_BG_DELETE,s->generation) ||
       !p65_bg_scroll_descriptors(s,s->native_scroll,p65_bg_scroll_callback(s))) {
        p65_bg_remove(owner,P65_BG_CALLBACK(p65_bg_event));
        s->page=s->owner=0;
    }
}
void rh_p65_surface_tick(void) {
    static uint32_t attempted[4];
    if(p65_bg_busy) return;
    p65_bg_busy=1;
    for(unsigned i=0;i<4;++i) {
        struct p65_bg_surface *s=&p65_bg_surfaces[i];
        if(!p65_bg_path(s)[0] || s->busy) continue;
        uint32_t root=P65_BG_U32(s->root_slot);
        if(!root) {attempted[i]=0;continue;}
        if(root==s->root) {
            attempted[i]=0;
            if(i==2 && rh_background_is_blur(p65_bg_path(s))) {
                /* Touch animation can create its snapshot after SCROLL_BEGIN.
                 * The crown path has no snapshot; don't perturb that path. */
                uint32_t image=P65_BG_U32(s->image_slot);
                if(image!=s->seen_snapshot) {
                    s->seen_snapshot=image;p65_bg_entry(s);
                    if(!image) {s->swapped=0;p65_bg_wake=1;}
                }
                if(image && s->entry_ticks && !s->swapped && s->owner &&
                   p65_blur_source(p65_bg_path(s))) {
                    p65_bg_live_foreground(s);
                    if(s->swapped) p65_bg_wake=1;
                }
            }
            if(s->entry_ticks) {
                unsigned left=--s->entry_ticks;
                /* Check on arrival, then at 100/200/400/800 ms. No file I/O,
                 * screen capture or ongoing idle scans on the fast path. */
                if(left==15 || left==14 || left==12 || left==8 || left==0) {
                    p65_bg_bind(s);
                    if(s->root==root) {s->scan_ticks=0;p65_bg_panels(s);}
                }
            }
            continue;
        }
        if(root==attempted[i]) continue;
        attempted[i]=root;
        p65_bg_bind(s);
        if(s->root==root) {p65_bg_panels(s);p65_bg_wake=1;}
    }
    if(p65_bg_wake && !rh_platform_request_full_redraw()) p65_bg_wake=0;
    p65_bg_busy=0;
}
void rh_platform_backgrounds_poll(void) {
    unsigned i,demand=0;
    if(p65_bg_busy) return;
    p65_bg_busy=1;
    for(i=0;i<4;++i) demand|=rh_background_is_blur(p65_bg_path(&p65_bg_surfaces[i]));
    /* A snapshot can become ready many ticks after the initial reload redraw.
     * Redraw once on publication or late attachment, never on every poll. */
    uintptr_t previous=p65_blur_source(":blur");
    p65_blur_watch(demand);
    if(previous!=p65_blur_source(":blur")) p65_bg_wake=1;
    for(i=0;i<4;++i) {
        struct p65_bg_surface *s=&p65_bg_surfaces[i];
        uint32_t generation=s->generation;
        p65_bg_bind(s);
        p65_bg_panels(s);
        if(s->root && generation!=s->generation && rh_background_is_blur(p65_bg_path(s))) p65_bg_wake=1;
    }
    if(p65_bg_wake && !rh_platform_request_full_redraw()) p65_bg_wake=0;
    p65_bg_busy=0;
}
int rh_platform_backgrounds_stage(const struct rh_backgrounds *config) {
    const char *paths[4];unsigned i;uint32_t header[3];
    if(!config) return -2142;
    paths[0]=config->launcher;paths[1]=config->control_center;paths[2]=config->notifications;paths[3]=config->widgets;
    for(i=0;i<4;++i) {
        uint32_t cache;int fd;
        if(!paths[i][0]||rh_background_is_blur(paths[i])) continue;
        fd=rh_platform_open(paths[i],RH_FILE_READ);if(fd<0)return -2143;rh_platform_close(fd);
        cache=P65_BG_U32(RH_FW_HEADER_CACHE_SLOT);
        if(cache && (!cache_valid(cache,RH_FW_HEADER_CACHE_CLASS)||retire_cache(cache,0,0,paths[i]))) return -2145;
        cache=P65_BG_U32(RH_FW_IMAGE_CACHE_SLOT);
        if(cache && (!cache_valid(cache,RH_FW_IMAGE_CACHE_CLASS)||retire_cache(cache,4,0,paths[i]))) return -2145;
        header[0]=header[1]=header[2]=0;
        if(((int (*)(uintptr_t,void *))(uintptr_t)P65_BG_NATIVE(RH_FW_IMAGE_GET_INFO))((uintptr_t)paths[i],header)!=1) return -2143;
    }
    return 0;
}
int rh_platform_backgrounds_commit(const struct rh_backgrounds *config) {
    const char *paths[4];unsigned i,j;
    if(!config) return -2142;
    if(p65_bg_busy) return -2145;
    for(i=0;i<4;++i) if(p65_bg_surfaces[i].busy ||
        (p65_bg_surfaces[i].image_slot && P65_BG_U32(p65_bg_surfaces[i].image_slot))) return -2145;
    paths[0]=config->launcher;paths[1]=config->control_center;paths[2]=config->notifications;paths[3]=config->widgets;
    for(i=0;i<4;++i) {
        struct p65_bg_surface *s=&p65_bg_surfaces[i];
        p65_bg_detach(s);s->path_index^=1u;
        for(j=0;j<RH_PATH;++j) {s->path[s->path_index][j]=paths[i][j];if(!paths[i][j])break;}
    }
    p65_blur_reset();p65_bg_wake=1;rh_platform_backgrounds_poll();return 0;
}
