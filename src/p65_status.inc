/* P65 .043: status images have an opaque black matte inside the file.
 * Only repaint strips outside the measured foreground, never recolor the
 * underlying battery fill, percentage, Bluetooth glyph or charging bolt. */
enum p65_status_kind { P65_NONE, P65_CONNECTED, P65_DISCONNECTED, P65_BATTERY, P65_CHARGING, P65_BUBBLE, P65_PHONE_SLOT };
static int p65_status_path(uint32_t p,const char *name) {
    if(!p) return 0;
    if(P65_BG_U8(p)=='S' && P65_BG_U8(p+1)==':') p+=2;
    if(P65_BG_U8(p)=='/') ++p;
    for(;*name;++name) {if(P65_BG_U8(p)!=*name) return 0; ++p;}
    return P65_BG_U8(p)==0;
}
static enum p65_status_kind p65_status_image(struct p65_bg_surface *s,uint32_t obj) {
    if(s!=&p65_bg_surfaces[1] && s!=&p65_bg_surfaces[2]) return P65_NONE;
    int32_t x=(int32_t)P65_BG_U32(obj+28),y=(int32_t)P65_BG_U32(obj+32);
    int64_t width=(int64_t)(int32_t)P65_BG_U32(obj+36)-x+1;
    int64_t height=(int64_t)(int32_t)P65_BG_U32(obj+40)-y+1;
    int file=P65_BG_U32(obj)==RH_FW_IMAGE_OBJECT_CLASS &&
             (P65_BG_U8(obj+RH_FW_IMAGE_SOURCE_TYPE_OFFSET)&3u)==1u;
    uint32_t src=file?P65_BG_U32(obj+52):0;
    if(s==&p65_bg_surfaces[2]) {
        if(width!=96 || height!=100) return P65_NONE;
        if(src) return p65_status_path(src,"resource/app/notifications/no_message.bin")?P65_BUBBLE:P65_NONE;
        /* A cached empty-state canvas has no file path. Ignore message icons. */
        return x==168 && y>=40 && y<=360 ? P65_BUBBLE:P65_NONE;
    }
    if(height!=48) return P65_NONE;
    /* A status slot may be a composite instead of an lv_image. Bound this
     * fallback to the P65 top bar, and spare both connected/disconnected ink. */
    if(!src && width==48 && (x==156 || x==140) && s->root) {
        /* During a vertical swipe the entire header moves with its root. */
        int64_t dy=(int64_t)y-(int32_t)P65_BG_U32(s->root+32);
        if((dy>=0 && dy<=12) || (y>=-47 && y<=12)) return P65_PHONE_SLOT;
    }
    if(width==48 && p65_status_path(src,"resource/app/control_center/phone_conn.bin")) return P65_CONNECTED;
    if(width==48 && p65_status_path(src,"resource/app/control_center/phone_disconn.bin")) return P65_DISCONNECTED;
    if(width==64 && p65_status_path(src,"resource/app/control_center/Battery11_5green.bin")) return P65_BATTERY;
    if(width==96 && p65_status_path(src,"resource/app/control_center/Battery1_10green.bin")) return P65_CHARGING;
    return P65_NONE;
}
/* Inclusive foreground spans from the exact 48-row stock assets. Equal rows
 * are submitted together. The front of the battery is wider at the terminal. */
static void p65_status_span(enum p65_status_kind kind,int y,int *left,int *right) {
    if(kind==P65_BUBBLE) {
        /* Union of stock and transparent replacement silhouettes. Group rows
         * into bands to keep draw submissions bounded on the watch GPU. */
        static const unsigned char bands[][3]={
            {7,1,0},{9,34,62},{11,28,67},{14,22,73},{17,18,78},{21,14,82},
            {25,10,85},{29,8,88},{33,6,90},{37,5,91},{55,4,92},{59,5,91},
            {63,7,89},{67,9,87},{71,12,84},{75,16,79},{78,21,74},
            {81,26,69},{83,26,60},{86,26,48},{89,26,42},{92,26,36},{99,1,0}};
        for(unsigned i=0;i<sizeof(bands)/sizeof(bands[0]);++i) if(y<=bands[i][0]) {
            *left=bands[i][1];*right=bands[i][2];return;
        }
        *left=0;*right=95;return;
    }
    int d=y<24?y:47-y;
    if(d<9) {*left=1;*right=0;return;}
    if(kind==P65_CONNECTED || kind==P65_DISCONNECTED || kind==P65_PHONE_SLOT) {
        *left=d==9?15:d==10?14:13;*right=47-*left;
        if(kind!=P65_CONNECTED) {
            if(y<=17) *right=y<=11?37:48-y;
            if(y<=17 && *right<34) *right=34; /* keep both glyphs during a connection transition */
            if(y>=31 && y<=37) *left=y<=34?43-y:y==37?10:9;
        }
    } else {
        static const unsigned char starts[]={11,9,8,7,7,6};
        *left=starts[d<14?d-9:5]; *right=64-*left;
        if(d==11 && y>24) *right=56;
        if(d==12 && y>24) *right=56;
        if(d==18) *right=59;
        if(d>=19) *right=61;
        if(kind==P65_CHARGING) {
            *left+=4; *right+=4;
            if(d>=11) *right=83;
        }
    }
}
