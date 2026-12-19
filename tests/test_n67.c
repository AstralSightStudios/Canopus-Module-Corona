/* Production module, SDK pointer service, mocked LVGL 8 callback tables. */
#include "canopus_abi.h"
#include "canopus_hook.h"
#include "manager_state.h"
#include "../src/platform.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern char fixture_config[],fixture_calendar[];
extern unsigned fixture_calls,fixture_registered,fixture_blocks,fixture_fail_timer;
extern const struct canopus_context_v1 fixture_context;
extern struct canopus_module_descriptor_v1 canopus_module_descriptor;
extern int fixture_activate(unsigned),fixture_reload(unsigned);
extern int fixture_refresh(void);
extern void rh_module_entry(const struct canopus_context_v1 *);
#define MEMBER "/system/image/launcher/"
#define OLD "S:" MEMBER "alarm.bin\tthemes/old/alarm.bin\n"
#define NEW MEMBER "\tthemes/new/\n" MEMBER "keep.bin\t@system\n"
#define POSIX_PATH "data/canopus/m.corona/themes/"
static unsigned locked,open_count,stock_calls;
struct n_cache_list test_cache={N_CACHE_BODY,0,0,0,N_CACHE_LIMIT};
uintptr_t test_cache_api[3]={RH_N67_CACHE_OPEN,RH_N67_CACHE_RESIZE,RH_N67_CACHE_INVALIDATE};
static unsigned invalidations,ignore_invalidate;
static uint32_t snapshot[]={5u | 96u<<10 | 96u<<21, 0x90c0u, 1u};
const uint32_t *test_calendar_slot;
int test_calendar_signature=1;
static unsigned renders,fail_render;
static void cache_insert(const char *name) {
    size_t n=name ? strlen(name)+1:0;
    struct n_cache_entry *p=calloc(1,sizeof(*p)+n);
    assert(p && test_cache.count<N_CACHE_LIMIT);
    if (name) {
        p->src=memcpy(p+1,name,n);
        p->src_type=N_SRC_FILE;
    } else p->src=(const char *)(uintptr_t)1; /* non-file descriptor */
    p->next=test_cache.head;
    if (p->next) ((struct n_cache_entry *)p->next)->prev=p;
    else test_cache.tail=p;
    test_cache.head=p;
    test_cache.count++;
}
static int cache_has(const char *name) {
    for (const struct n_cache_entry *p=test_cache.head;p;p=p->next)
        if (p->src_type==N_SRC_FILE && !strcmp(name,p->src)) return 1;
    return 0;
}
void test_calendar_update(void) {
    assert(!locked && !cache_has("S:" RH_N67_CALENDAR_PATH));
    assert(rh_module_request_reload(98)==CANOPUS_SVC_ERR_BUSY);
    renders++;
    test_calendar_slot=fail_render ? 0:snapshot;
}
void test_invalidate(const char *name) {
    assert(!locked && name && *name && cache_has(name));
    invalidations++;
    if (ignore_invalidate) return;
    const struct n_cache_entry *next;
    for (const struct n_cache_entry *p=test_cache.head;p;p=next) {
        next=p->next;
        if (p->src_type!=N_SRC_FILE || strcmp(name,p->src)) continue;
        assert(name!=p->src);
        if (p->prev) ((struct n_cache_entry *)p->prev)->next=next;
        else test_cache.head=next;
        if (next) ((struct n_cache_entry *)next)->prev=p->prev;
        else test_cache.tail=p->prev;
        free((void *)p);
        test_cache.count--;
    }
    assert(rh_n67_cache_ready());
}
static int io_fault;
struct n_driver test_posix,test_archive;
char test_version[]="3.1.190",test_build[]=RH_N67_BUILD_ID;
static int slot_used[24];
static unsigned cursor[24];
static unsigned char bins[24][8];
static int stock_handle;
static const uintptr_t stock=(uintptr_t)&stock_handle;
uint32_t rh_platform_lock(void) { assert(!locked);locked=1;return 0; }
void rh_platform_unlock(uint32_t irq) { assert(locked && !irq);locked=0; }
static int posix_open(void *d,const char *path,int mode) {
    assert(!locked && d==&test_posix && path[0]!='/');
    if (mode!=2 || strncmp(path,POSIX_PATH,strlen(POSIX_PATH))) return 0;
    if (strstr(path,"missing")) return 0;
    for(unsigned i=1;i<24;i++) if(!slot_used[i]) {
        slot_used[i]=1;open_count++;cursor[i]=0;
        uint32_t header=strstr(path,"v9") ? 0x00000a19u : 5u|(1u<<10)|(1u<<21);
        memcpy(bins[i],&header,4);bins[i][4]=strstr(path,"old/")?1:2;
        return (int)i;
    }
    return 0;
}
static int posix_close(void *d,uintptr_t fd) {
    assert(!locked && d==&test_posix && fd<24 && slot_used[fd]);
    slot_used[fd]=0;open_count--;return 0;
}
static int posix_read(void *d,uintptr_t fd,void *out,uint32_t len,uint32_t *got) {
    assert(!locked && d==&test_posix && fd<24 && slot_used[fd]);
    if(io_fault==1) return 3;
    *got=8u-cursor[fd];if (*got>len) *got=len;
    memcpy(out,bins[fd]+cursor[fd],*got);cursor[fd]+=*got;return 0;
}
static int posix_seek(void *d,uintptr_t fd,uint32_t offset,int origin) {
    assert(!locked && d==&test_posix && fd<24 && slot_used[fd]);
    if(io_fault==2) return 3;
    unsigned pos=(origin==2 ? 8u : origin==1 ? cursor[fd] : 0u)+offset;
    if(pos>8u) return 3;
    cursor[fd]=pos;return 0;
}
static int posix_tell(void *d,uintptr_t fd,uint32_t *size) {
    assert(!locked && d==&test_posix && fd<24 && slot_used[fd]);
    if(io_fault==3) return 3;
    *size=cursor[fd];return 0;
}
static uintptr_t original_open(void *d,const char *name,int mode) {
    assert(!locked && d==&test_archive && name && mode);
    stock_calls++;
    return stock;
}
static int original_close(void *d,uintptr_t handle) {
    assert(d==&test_archive && handle==stock);return 41;
}
static int original_read(void *d,uintptr_t handle,void *out,uint32_t n,uint32_t *got) {
    assert(d==&test_archive && handle==stock && out && n && got);return 42;
}
static int original_seek(void *d,uintptr_t handle,uint32_t n,int from) {
    assert(d==&test_archive && handle==stock && !n && !from);return 43;
}
static int original_tell(void *d,uintptr_t handle,uint32_t *n) {
    assert(d==&test_archive && handle==stock && n);return 44;
}
uintptr_t native_posix[N_METHODS]={
    (uintptr_t)posix_open,(uintptr_t)posix_close,(uintptr_t)posix_read,1,
    (uintptr_t)posix_seek,(uintptr_t)posix_tell,
};
uintptr_t native_archive[N_METHODS]={
    (uintptr_t)original_open,(uintptr_t)original_close,(uintptr_t)original_read,3,
    (uintptr_t)original_seek,(uintptr_t)original_tell,
};
#define OP(fn,idx) ((fn)test_archive.method[idx])
static uintptr_t open_image(const char *key) { return OP(n_open_fn,N_OPEN)(&test_archive,key,2); }
static int close_image(uintptr_t h) { return OP(n_close_fn,N_CLOSE)(&test_archive,h); }
static void check_image(uintptr_t h,unsigned value) {
    uint32_t size=0,got=0;unsigned char data[9]={0};
    assert(h && h!=stock);
    assert(!OP(n_tell_fn,N_TELL)(&test_archive,h,&size) && size==8);
    assert(!OP(n_seek_fn,N_SEEK)(&test_archive,h,4,0));
    assert(!OP(n_read_fn,N_READ)(&test_archive,h,data,4,&got) && got==4 && data[0]==value);
    assert(!OP(n_seek_fn,N_SEEK)(&test_archive,h,0,0));
    assert(OP(n_read_fn,N_READ)(&test_archive,h,data,9,&got)==12 && got==4);
    assert(!close_image(h));
    assert(close_image(h)==11);
}
static void activation(void) {
    canopus_hook_engine_init();
    test_posix.header=0x1000002fu;test_archive.header='S';
    memcpy(test_posix.method,native_posix,sizeof(native_posix));
    memcpy(test_archive.method,native_archive,sizeof(native_archive));
    assert(rh_platform_driver_valid());
    strcpy(fixture_config,OLD);
    rh_module_entry(&fixture_context);
    assert(fixture_registered==1);
    test_version[0]='4';assert(fixture_activate(0)==-2008);test_version[0]='3';
    test_build[0]='X';assert(fixture_activate(0)==-2008);test_build[0]='C';
    test_archive.header='T';assert(fixture_activate(0)==-2008);test_archive.header='S';
    test_posix.ready=1;assert(fixture_activate(0)==-2008);test_posix.ready=0;
    for (unsigned i=0;i<N_METHODS;i++) {
        test_posix.method[i]^=8;
        assert(fixture_activate(0)==(i==N_OPEN ? -2009:-2008));
        test_posix.method[i]^=8;
        test_archive.method[i]^=8;assert(fixture_activate(0)==-2008);test_archive.method[i]^=8;
        assert(!fixture_calls && !fixture_blocks);
    }
    for(unsigned fail=1;fail<=6;fail++) {
        assert(fixture_activate(fail)==-2010);
        assert(fixture_calls==fail && !fixture_blocks && !installed);
        assert(!memcmp(test_posix.method,native_posix,sizeof(native_posix)));
        assert(!memcmp(test_archive.method,native_archive,sizeof(native_archive)));
    }
    fixture_fail_timer=50;
    assert(fixture_activate(0)==-2011 && !fixture_calls && !fixture_blocks);
    fixture_fail_timer=0;
    cache_insert("S:" MEMBER "alarm.bin");
    cache_insert("S:" MEMBER "keep.bin");
    cache_insert(0);
    cache_insert("S:" MEMBER "alarm.bin");
    cache_insert(MEMBER "alarm.bin");
    cache_insert("S:/system/image/other/alarm.bin");
    assert(!fixture_activate(0) && fixture_calls==6 && fixture_blocks==1);
    assert(!fixture_activate(0) && !fixture_calls && rh_platform_driver_valid());
    assert(!invalidations && fixture_refresh()==0 && fixture_refresh()==-1);
    assert(invalidations==2 && test_cache.count==3 && cache_has("S:" MEMBER "keep.bin"));
    assert(test_archive.method[N_WRITE]==native_archive[N_WRITE]);
}
static void replacements(void) {
    unsigned char bytes[12];uint32_t n=0;uintptr_t h[16];
    uintptr_t a=open_image(MEMBER "alarm.bin");
    assert(a!=stock && open_count==1);
    assert(open_image(MEMBER "other.bin")==stock);
    assert(OP(n_open_fn,N_OPEN)(&test_archive,MEMBER "alarm.bin",1)==stock);
    assert(OP(n_read_fn,N_READ)(&test_archive,stock,bytes,8,&n)==42);
    assert(OP(n_seek_fn,N_SEEK)(&test_archive,stock,0,0)==43);
    assert(OP(n_tell_fn,N_TELL)(&test_archive,stock,&n)==44);
    assert(close_image(stock)==41);
    strcpy(fixture_config,NEW);
    cache_insert("S:" MEMBER "sleep.rle");
    cache_insert("S:" MEMBER "folder/oxygen.rle");
    cache_insert("S:" MEMBER "font.ttf");
    for (unsigned i=0;i<3;i++) {
        test_cache_api[i]^=2;
        assert(fixture_reload(10+i)==-2015 && invalidations==2);
        test_cache_api[i]^=2;
    }
    test_cache.size++;
    assert(fixture_reload(13)==-2015 && invalidations==2);
    test_cache.size--;
    test_cache.count--;
    assert(fixture_reload(14)==-2015 && invalidations==2);
    test_cache.count++;
    assert(open_image(MEMBER "sleep.rle")==stock);
    assert(!fixture_reload(1));
    assert(invalidations==4 && !cache_has("S:" MEMBER "sleep.rle") &&
           !cache_has("S:" MEMBER "folder/oxygen.rle"));
    assert(cache_has("S:" MEMBER "keep.bin") && cache_has("S:" MEMBER "font.ttf"));
    cache_insert("S:" MEMBER "sleep.rle");
    ignore_invalidate=1;
    assert(fixture_reload(15)==-2015 && invalidations==5);
    ignore_invalidate=0;
    assert(!fixture_reload(16) && invalidations==6 && !cache_has("S:" MEMBER "sleep.rle"));
    check_image(a,1);
    check_image(open_image(MEMBER "alarm.bin"),2);
    assert(open_image(MEMBER "keep.bin")==stock && open_image(MEMBER "font.ttf")==stock);
    assert(open_image(MEMBER "missing.bin")==stock && open_image(MEMBER "v9.bin")==stock);
    assert(open_image(MEMBER "wrong.rle")==stock && !open_count);
    for(io_fault=1;io_fault<=3;io_fault++) assert(open_image(MEMBER "alarm.bin")==stock && !open_count);
    io_fault=0;
    for(unsigned i=0;i<16;i++) { h[i]=open_image(MEMBER "other.bin");assert(h[i]!=stock); }
    assert(open_image(MEMBER "other.bin")==stock && open_count==16);
    for(unsigned i=0;i<16;i++) check_image(h[i],2);
    assert(!open_count);
    int fd=(*rh_platform_slot())(&test_posix,"system/image/launcher/alarm.bin",2);
    assert(fd>0 && !posix_close(&test_posix,(uintptr_t)fd));
    assert(!(*rh_platform_slot())(&test_posix,"system/image/launcher/v9.bin",2));
    assert(!(*rh_platform_slot())(&test_posix,"system/image/launcher/alarm.bin",1));
    assert(!open_count);
    cache_insert("S:" MEMBER "alarm.bin");
    strcpy(fixture_config,OLD MEMBER "alarm.bin\t@system\n");
    assert(fixture_reload(2)==-2103);
    strcpy(fixture_config,"@quickapp-icon/a.b\tthemes/x.bin\n");
    assert(fixture_reload(3)==-2103);
    strcpy(fixture_config,"/font.ttf\tthemes/a.ttf\n");
    assert(fixture_reload(4)==-2103);
    assert(invalidations==6 && cache_has("S:" MEMBER "alarm.bin"));
    check_image(open_image(MEMBER "alarm.bin"),2);
    strcpy(fixture_config,"# system defaults\n");
    assert(!fixture_reload(5));
    assert(invalidations==7 && !cache_has("S:" MEMBER "alarm.bin"));
    assert(test_cache.count==4 && cache_has("S:/system/image/other/alarm.bin"));
    while (test_cache.head) {
        const struct n_cache_entry *p=test_cache.head;
        test_cache.head=p->next;
        free((void *)p);
    }
    test_cache.tail=0;
    test_cache.count=0;
    assert(open_image(MEMBER "alarm.bin")==stock && !fixture_blocks && !open_count);
    assert(!renders);
    test_calendar_slot=snapshot;
    strcpy(fixture_config,OLD);
    assert(!fixture_reload(20) && !renders);
    strcpy(fixture_config,"S:" RH_N67_CALENDAR_PATH "\tthemes/new/cal.bin\n");
    cache_insert("S:" RH_N67_CALENDAR_PATH);
    assert(!fixture_reload(21) && renders==1 && !test_cache.count);
    assert(open_image(RH_N67_CALENDAR_PATH)==stock && !open_count); /* 1x1 is too small */
    assert(!fixture_reload(22) && renders==2);
    strcpy(fixture_config,NEW RH_N67_CALENDAR_PATH "\t@system\n");
    assert(!fixture_reload(23) && renders==3);
    assert(!fixture_reload(24) && renders==3);
    strcpy(fixture_config,NEW);
    test_calendar_signature=0;
    assert(fixture_reload(25)==-2154 && renders==3);
    test_calendar_signature=1;
    snapshot[0]^=1u;
    assert(fixture_reload(26)==-2154 && renders==3);
    snapshot[0]^=1u;
    assert(!fixture_reload(27) && renders==4);
    strcpy(fixture_config,"# system defaults\n");
    fail_render=1;
    assert(fixture_reload(28)==-2156 && renders==5);
    fail_render=0;
    assert(!fixture_reload(29) && renders==6);
    assert(!fixture_reload(30) && renders==6 && !fixture_blocks);
    assert(canopus_module_descriptor.stop(&fixture_context)==CANOPUS_RESULT_REBOOT_REQUIRED);
    assert(stock_calls>=11 && !locked);
}
static void calendar_config(void) {
    struct rh_calendar_config *c=0,*previous=0;
    strcpy(fixture_calendar,"version=1\n"
           "day\ttext\tcenter\t0\t9\t32\t1C2630\t0\n"
           "weekday\ttext\tcenter\t0\t-23\t16\t00B7FF\t7\n周一\n周二\n周三\n周四\n周五\n周六\n周日\n");
    assert(!rh_calendar_stage(&c) && c && c->custom && fixture_blocks==1);
    assert(!strcmp(rh_calendar_context(c,2,4),"周五"));
    assert(!rh_calendar_exchange(c,&previous) && !previous && rh_calendar_pending());
    *strstr(fixture_calendar,"32")='4';
    assert(rh_calendar_stage(&c)==-2157 && !c && fixture_blocks==1 && rh_calendar_pending());
    strcpy(fixture_calendar,"version=1\n");
    assert(!rh_calendar_stage(&c) && !c->custom && fixture_blocks==2);
    assert(!rh_calendar_exchange(c,&previous) && previous && !rh_calendar_pending());
    assert(fixture_blocks==1 && !strcmp(rh_calendar_context(previous,2,6),"周日"));
    assert(!rh_calendar_exchange(previous,&c) && !c && rh_calendar_pending());
    assert(!rh_calendar_exchange(0,&previous) && previous && !rh_calendar_pending());
    rh_calendar_discard(previous);
    assert(!fixture_blocks);
}
int main(void) {
    activation(); replacements(); calendar_config();
    puts("N67 host PASS: identity, rollback, UI timer, LRU, dynamic calendar restore and retry");
    return 0;
}
