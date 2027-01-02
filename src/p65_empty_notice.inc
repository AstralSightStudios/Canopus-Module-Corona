/* P65's 96x100 no_message.bin uses opaque black for both the outer matte
 * and the inner dots. Rasterize a transparent replacement once per active
 * generation, rather than repainting strips on every frame of a swipe. */
static int p65_notice_write(struct rh_manager_data *d,const char *path) {
    enum { W=96,H=100,PIX=12+1024,SIZE=PIX+W*H };
    uint8_t *buf=alloc(d,SIZE);
    if(!buf) return -12;
    zero(buf,SIZE);
    buf[0]=25;buf[1]=10;buf[4]=W;buf[6]=H;buf[8]=W;
    /* I8 palette: indices 0..4 encode coverage, 5..8 shade the three dots. */
    for(unsigned i=1;i<=8;i++) {
        uint8_t *c=buf+12+4*i;
        c[0]=c[1]=c[2]=(uint8_t)(i<=4?51:51*(8-i)/4);
        c[3]=(uint8_t)(i<=4?(255*i+2)/4:255);
    }
    for(int y=0;y<H;y++) for(int x=0;x<W;x++) {
        unsigned cover=0,dots=0;
        for(int sy=1;sy<4;sy+=2) for(int sx=1;sx<4;sx+=2) {
            int u=4*x+sx-192,v=4*y+sy-184;
            if(u*u*38*38+v*v*44*44 <= 44*44*38*38*16 ||
               (u>=-88 && v>=112 && v<=184 && 2*v+u<=280)) ++cover;
            int dx=u<-40?u+80:u>40?u-80:u;
            if(dx*dx+v*v<=24*24) ++dots;
        }
        buf[PIX+y*W+x]=(uint8_t)(cover+dots);
    }
    int rc=write_text(d,path,(const char *)buf,SIZE);
    release(d,buf);
    return rc;
}

/* Rasterize the phone badge once, before the control center can cache a
 * swipe frame. Keep the black Bluetooth mark opaque, not the outer square. */
static int p65_phone_write(struct rh_manager_data *d,const char *path,int offline) {
    enum { W=48,PIX=12+1024,SIZE=PIX+W*W };
    uint8_t *buf=alloc(d,SIZE);
    if(!buf) return -12;
    zero(buf,SIZE);
    buf[0]=25;buf[1]=10;buf[4]=buf[6]=buf[8]=W;
    for(int y=0;y<W;y++) for(int x=0;x<W;x++) {
        unsigned cover=0,ink=0;
        for(int sy=1;sy<4;sy+=2) for(int sx=1;sx<4;sx+=2) {
            int u=4*x+sx-96,v=4*y+sy-96;
            int ax=u<0?-u:u,ay=v<0?-v:v;
            int dx=ax>24?ax-24:0,dy=ay>40?ay-40:0;
            int badge=dx*dx+dy*dy<=400;
            int slash=10*u+9*v;
            int mark=(ax<=5 && ay<=38) ||
                     (u>=-28 && u<=24 && ay-u>=-7 && ay-u<=7) ||
                     (u>=-28 && u<=0 && ay+u>=-7 && ay+u<=7 && ay<23) ||
                     (u>=0 && u<=24 && ay+u>=30 && ay+u<=42);
            if(offline && ax<=56 && ay<=60 && slash>=-95 && slash<=95) {
                badge=slash<=40;mark=0;
            }
            if(badge) {++cover;if(!mark) ++ink;}
        }
        if(!cover) continue;
        unsigned index=cover*5+ink;
        uint8_t *c=buf+12+index*4;
        c[0]=c[1]=c[2]=(uint8_t)(((offline?102u:229u)*ink+cover/2)/cover);
        c[3]=(uint8_t)((cover*255+2)/4);
        buf[PIX+y*W+x]=(uint8_t)index;
    }
    int rc=write_text(d,path,(const char *)buf,SIZE);
    release(d,buf);
    return rc;
}

static int p65_status_overlay(struct rh_manager_data *d,const char *generation,
                              const struct text *bg,struct text *map,uint32_t *rules,int *overlay,
                              const char *key,const char *source,const char *suffix,int kind) {
    unsigned len=slen(source);
    const char *line=bg->p;
    while(line && *line && !prefix(line,key)) {while(*line && *line!='\n') ++line;if(*line) ++line;}
    if(!line || !*line || prefix(line+slen(key),"system\n") || *rules>=256) return 0;
    /* Explicit theme files, covering directories and @system choices win. */
    for(line=map->p;line && *line;) {
        const char *start=line;
        while(*line && *line!='\t' && *line!='\n') ++line;
        unsigned n=(unsigned)(line-start);
        if(n && n<=len && (n==len || start[n-1]=='/')) {
            unsigned i=0;while(i<n && start[i]==source[i]) ++i;
            if(i==n) return 0;
        }
        while(*line && *line!='\n') ++line;
        if(*line) ++line;
    }
    char parent[256],dest[256];
    if(path_join(parent,"themes/.active-",generation) || path_join(dest,parent,suffix)) return -22;
    if(map->n+len+2+slen(dest)>32768u) return 0;
    int rc=0;
    if(!*overlay) {
        rc=mkdir_ok(d,"themes");
        if(!rc) rc=d->ctx->fs->mkdir(d->ctx,parent);
        if(rc) return rc;
    }
    rc=kind?p65_phone_write(d,dest,kind==2):p65_notice_write(d,dest);
    if(!rc) rc=line_mapping(d,map,source,0,dest);
    if(!rc) {*overlay=1; ++*rules;}
    return rc;
}

static int p65_notice_overlay(struct rh_manager_data *d,const char *generation,
                              const struct text *bg,struct text *map,uint32_t rules,int *overlay) {
    int rc=p65_status_overlay(d,generation,bg,map,&rules,overlay,"notifications=",
        "/resource/app/notifications/no_message.bin","/no_message.bin",0);
    if(!rc) rc=p65_status_overlay(d,generation,bg,map,&rules,overlay,"control_center=",
        "/resource/app/control_center/phone_conn.bin","/phone_conn.bin",1);
    if(!rc) rc=p65_status_overlay(d,generation,bg,map,&rules,overlay,"control_center=",
        "/resource/app/control_center/phone_disconn.bin","/phone_disconn.bin",2);
    return rc;
}
