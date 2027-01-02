/* P65 launcher aliases, actual open diagnostics and @system precedence. */
#include "resource_hook.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static void *allocate(void *cookie,uint32_t size){(void)cookie;return malloc(size);}
static void release(void *cookie,void *p){(void)cookie;free(p);}
static int original(void *d,const char *p,int m){
    (void)d;(void)m;
    if(!strcmp(p,"data/canopus/m.corona/themes/a/missing.bin"))return -1;
    return !strncmp(p,"data/canopus/",13)?42:7;
}
int main(void){
    const char config[]=
        "/resource/app/vitality/launcher.bin\tthemes/a/green.bin\n"
        "/resource/app/activities/launcher.bin\tthemes/a/rings.bin\n"
        "/resource/app/sports/launcher.bin\tthemes/a/missing.bin\n"
        "/resource/app/launcher/calendar.bin\tthemes/a/date.bin\n";
    struct rh_allocator a={0,allocate,release};struct rh_snapshot *snapshot=0;
    assert(!rh_parse_snapshot(config,strlen(config),&a,&snapshot));
    struct rh_mapping_view view=rh_snapshot_view(snapshot);
    struct rh_state s={.driver=&s,.original=original};char out[RH_PATH];
    const char *names[]={"/resource/app/launcher/vitality.bin","/resource/app/launcher/vitality_scale.bin","/resource/app/launcher/sport.bin","/data/quickapp/app/perpetual_calendar/calendar_icon.bin"};
    const char *dest[]={"green.bin","rings.bin","missing.bin","date.bin"};
    for(int i=0;i<4;i++){
        assert(rh_resolve_view(&view,names[i],out)==1 && !strcmp(strrchr(out,'/')+1,dest[i]));
        assert(rh_posix_open_view(&s,&view,&s,names[i]+1,2)==(i==2?7:42));
    }
    assert(!memcmp((const void *)s.icon_reads,"++!+",4));
    assert(!rh_p65_direct(&view,names[3],out));
    assert(!rh_resolve_view(&view,"/resource/app/launcher/sport_record.bin",out));
    assert(!rh_resolve_view(&view,"/resource/app/launcher/vitality.bin.extra",out));
    rh_free_snapshot(&a,snapshot);
    const struct rh_rule rules[]={{"/resource/app/launcher/sport.bin","@system"},{"/resource/app/sports/launcher.bin",RH_THEME_ROOT "test/icon.bin"},{"/data/app/perpetual_calendar/calendar_icon.bin",RH_THEME_ROOT "test/old.bin"}};
    view=rh_rules_view(rules,3);
    assert(!rh_resolve_view(&view,names[2],out));
    assert(rh_posix_open_view(&s,&view,&s,names[2]+1,2)==7 && s.icon_reads[2]=='-');
    assert(rh_resolve_view(&view,names[3],out)==1 && !strcmp(out,RH_THEME_ROOT "test/old.bin"));
    puts("PASS: P65 four icon aliases, legacy calendar, failed read, system mask, unrelated paths");
}
