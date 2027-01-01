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

static int p65_notice_overlay(struct rh_manager_data *d,const char *generation,
                              const struct text *bg,struct text *map,uint32_t rules,int *overlay) {
    static const char source[]="/resource/app/notifications/no_message.bin";
    static const char key[]="notifications=";
    const char *line=bg->p;
    while(line && *line && !prefix(line,key)) {while(*line && *line!='\n') ++line;if(*line) ++line;}
    if(!line || !*line || prefix(line+sizeof(key)-1,"system\n") || rules>=256) return 0;
    /* Explicit theme files, covering directories and @system choices win. */
    for(line=map->p;line && *line;) {
        const char *start=line;
        while(*line && *line!='\t' && *line!='\n') ++line;
        unsigned n=(unsigned)(line-start);
        if(n && n<sizeof(source) && (n==sizeof(source)-1 || start[n-1]=='/')) {
            unsigned i=0;while(i<n && start[i]==source[i]) ++i;
            if(i==n) return 0;
        }
        while(*line && *line!='\n') ++line;
        if(*line) ++line;
    }
    char parent[256],dest[256];
    if(path_join(parent,"themes/.active-",generation) || path_join(dest,parent,"/no_message.bin")) return -22;
    if(map->n+sizeof(source)+1+slen(dest)>32768u) return 0;
    int rc=0;
    if(!*overlay) {
        rc=mkdir_ok(d,"themes");
        if(!rc) rc=d->ctx->fs->mkdir(d->ctx,parent);
        if(rc) return rc;
    }
    rc=p65_notice_write(d,dest);
    if(!rc) rc=line_mapping(d,map,source,0,dest);
    if(!rc) *overlay=1;
    return rc;
}
