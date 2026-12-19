/* Supervisor test double shared by the sanitized host suite and Cortex-M33
 * runner. Supervisor files supply mappings and the matching calendar layout,
 * while replacement reads use LVGL's native driver. */
#include "canopus_abi.h"
#include "canopus_services.h"
#include "canopus_hook.h"
#include "canopus_memory.h"
#include "resource_hook.h"
#include "resource_hook_calendar.h"
#include "manager_state.h"
#ifdef CANOPUS_HOST
#include "manager_ui.h"
#include <stdlib.h>
#endif

char fixture_config[RH_CONFIG_BYTES+1];
char fixture_calendar[RH_CALENDAR_CONFIG_BYTES+1];
unsigned fixture_fail, fixture_calls, fixture_blocks, fixture_registered;
static unsigned cursor;
static int32_t open_config(const struct canopus_context_v1 *ctx,const char *name,uint32_t flags) {
    (void)ctx;
    if (flags != CANOPUS_FS_READ) return -2;
    cursor=0;
    if (!canopus_strcmp(name,RH_CONFIG_PATH)) return 1;
    if (fixture_calendar[0] && !canopus_strcmp(name,RH_CALENDAR_CONFIG_PATH)) return 2;
    return -2;
}
static int32_t read_config(const struct canopus_context_v1 *ctx,int32_t fd,void *buf,uint32_t len) {
    (void)ctx;
    if (fd!=1 && fd!=2) return -5;
    const char *src=(fd==1 ? fixture_config:fixture_calendar)+cursor;
    uint32_t size=(uint32_t)canopus_strnlen(src,len);
    canopus_memcpy(buf,src,size);
    cursor+=size;
    return (int32_t)size;
}
static int32_t no_write(const struct canopus_context_v1 *ctx,int32_t fd,const void *buf,uint32_t len) {
    (void)ctx;(void)fd;(void)buf;(void)len;return -5;
}
static int32_t no_rename(const struct canopus_context_v1 *ctx,const char *from,const char *to) {
    (void)ctx;(void)from;(void)to;return -5;
}
static int32_t close_config(const struct canopus_context_v1 *ctx,int32_t fd) {
    (void)ctx;return fd==1 || fd==2 ? 0:-5;
}
static int32_t root(const struct canopus_context_v1 *ctx,char *out,uint32_t cap) {
    (void)ctx;
    static const char name[]="/data/canopus/m.corona";
    if (cap<sizeof(name)) return -22;
    canopus_memcpy(out,name,sizeof(name));
    return 0;
}
static void *allocate(const struct canopus_context_v1 *ctx,uint32_t n) {
    (void)ctx;
#ifdef CANOPUS_HOST
    void *p=malloc(n);
#else
    /* Enough aligned space for the runner's bounded sequence of reloads. */
    static uint64_t arena[65536];
    static unsigned next;
    unsigned count=(n+7u)/8u;
    if (count>sizeof(arena)/sizeof(*arena)-next) return 0;
    void *p=arena+next;
    next+=count;
#endif
    if (p) fixture_blocks++;
    return p;
}
static void release(const struct canopus_context_v1 *ctx,void *p) {
    (void)ctx;
    if (p) fixture_blocks--;
#ifdef CANOPUS_HOST
    free(p);
#endif
}
static canopus_timer_callback_t refresh,watch;
unsigned fixture_fail_timer;
static int32_t schedule(const struct canopus_context_v1 *ctx,uint32_t ms,int periodic,
                        canopus_timer_callback_t callback,void *cookie) {
    (void)ctx;(void)cookie;
    if (!periodic || !callback || ms==fixture_fail_timer) return -1;
    if (ms==1000u) { watch=callback;return 1; }
    if (ms==50u && !refresh) { refresh=callback;return 2; }
    return -1;
}
static int32_t timer_start(const struct canopus_context_v1 *ctx,int32_t id) {
    (void)ctx;return id==1 || (id==2 && refresh) ? 0:-1;
}
static int32_t timer_destroy(const struct canopus_context_v1 *ctx,int32_t id) {
    if (timer_start(ctx,id)) return -1;
    if (id==2) refresh=0;
    if (id==1) watch=0;
    return 0;
}
static int32_t install(const struct canopus_context_v1 *ctx,uintptr_t target,uintptr_t replacement,
                       uintptr_t *original,canopus_hook_type_t type) {
    if (++fixture_calls==fixture_fail || type!=CANOPUS_HOOK_POINTER) return -1;
    return canopus_hook_install(ctx->slot,target,replacement,original,type);
}
static int32_t uninstall(const struct canopus_context_v1 *ctx,int32_t id) {
    return canopus_hook_uninstall(ctx->slot,id);
}
static int hooked(const struct canopus_context_v1 *ctx,uintptr_t addr) {
    (void)ctx;return canopus_hook_is_hooked(addr);
}
extern struct canopus_module_descriptor_v1 canopus_module_descriptor;
static int32_t register_module(const struct canopus_context_v1 *ctx,
                               const struct canopus_module_descriptor_v1 *desc) {
    (void)ctx;
    if (desc!=&canopus_module_descriptor ||
        canopus_strcmp((const char *)desc->target_id,"xiaomi-band-9-pro-3.1.190") ||
        (desc->flags & CANOPUS_FLAG_REACTIVATE_AFTER_UI_RESTART)) return -1;
    fixture_registered++;
    return 0;
}
static const struct canopus_services_v1 services={
    .struct_size=sizeof(services),.module_register=register_module,
    .group_version={[CANOPUS_SVC_MODULE]=1,[CANOPUS_SVC_FS]=1,[CANOPUS_SVC_MEM]=1,
                    [CANOPUS_SVC_TIME]=1,[CANOPUS_SVC_HOOK]=1},
};
static const struct canopus_fs_obj fs={
    .open=open_config,.read=read_config,.write=no_write,.close=close_config,
    .get_data_path=root,.rename=no_rename,
};
static const struct canopus_time_obj time_ops={
    .timer_create=schedule,.timer_start=timer_start,.timer_destroy=timer_destroy,
};
static const struct canopus_hook_obj hooks={.install=install,.uninstall=uninstall,.is_hooked=hooked};
static const struct canopus_mem_obj mem={.alloc=allocate,.free=release};
const struct canopus_context_v1 fixture_context={
    .struct_size=sizeof(fixture_context),.abi=(CANOPUS_ABI_MAJOR<<16)|CANOPUS_ABI_MINOR,
    .services=&services,.fs=&fs,.mem=&mem,.time=&time_ops,.hook=&hooks,
};
int fixture_activate(unsigned fail) {
    fixture_calls=0;
    fixture_fail=fail;
    return canopus_module_descriptor.activate(&fixture_context);
}
int fixture_refresh(void) {
    struct rh_module_status_snapshot status;
    if (!refresh) return -1;
    refresh(&fixture_context,2,0);
    rh_module_get_status_snapshot(&status);
    if (refresh || status.refresh_pending) return -2;
    return status.error_code;
}
int fixture_watch(void) {
    struct rh_module_status_snapshot status;
    if (!watch) return -1;
    watch(&fixture_context,1,0);
    rh_module_get_status_snapshot(&status);
    return status.error_code;
}
int fixture_reload(unsigned generation) {
    struct rh_module_status_snapshot status;
    int result=rh_module_request_reload(generation);
    if (result) return result;
    rh_module_get_status_snapshot(&status);
    if (status.reload_generation!=generation || status.refresh_pending) return -1;
    return status.reload_result;
}
#ifdef CANOPUS_HOST
/* The ARM runner instead links all the module's prebuilt production objects. */
int rh_manager_ui_register(const struct canopus_context_v1 *ctx) { (void)ctx;return 0; }
int rh_manager_launcher_register(const struct canopus_context_v1 *ctx) { (void)ctx;return 0; }
int rh_manager_ui_set_data_hooks(const struct rh_manager_data_hooks *h) { (void)h;return 0; }
void rh_manager_ui_reset_data(void) {}
int rh_connect_runtime_start(const struct canopus_context_v1 *ctx) { (void)ctx;return CANOPUS_SVC_ERR_UNSUPPORTED; }
void rh_connect_runtime_stop(void) {}
#endif
