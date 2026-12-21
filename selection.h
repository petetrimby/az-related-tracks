// SPDX-License-Identifier: GPL-3.0-only
// Emulator 1280x800, English, default numbered columns. Read only the
// title and row-number strips. Unknown layouts disable selection repair.
#include <time.h>
static atomic_ulong activity;
static unsigned long millis(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000UL+t.tv_nsec/1000000;
}
static int busy(void){return millis()-atomic_load(&activity)<750;}
static int wheel(int bus,unsigned char *f,int len,void *ctx){
    (void)ctx;
    static int prev=-1;
    if(bus==AZ_BUS_MIXER_IN && len>34){
        if(prev>=0 && prev!=f[34]) atomic_store(&activity,millis());
        prev=f[34];
    }
    return 0;
}
static int finger(const az_touch *t,void *ctx){
    (void)t;(void)ctx;
    atomic_store(&activity,millis());
    return AZ_TOUCH_PASS;
}
typedef unsigned long WindowID;
static void *display;
static WindowID rootwin;
static void *(*grab)(void*,WindowID,int,int,unsigned,unsigned,unsigned long,int);
static unsigned long (*pixel)(void*,int,int);
static int (*release_image)(void*);
static int (*query)(void*,WindowID,WindowID*,WindowID*,int*,int*,int*,int*,unsigned*);
static void connect_screen(void){
    void *lib=dlopen("libX11.so.6",RTLD_NOW|RTLD_LOCAL);
    if(!lib)return;
    void *(*open_display)(const char*)=dlsym(lib,"XOpenDisplay");
    WindowID (*root)(void*)=dlsym(lib,"XDefaultRootWindow");
    grab=dlsym(lib,"XGetImage"); pixel=dlsym(lib,"XGetPixel");
    release_image=dlsym(lib,"XDestroyImage"); query=dlsym(lib,"XQueryPointer");
    if(!open_display || !root || !grab || !pixel || !release_image || !query)return;
    display=open_display(NULL);
    if(display)rootwin=root(display);
}
static int held(void){
    WindowID r,c; int x,y,u,v;unsigned mask;
    if(display && query(display,rootwin,&r,&c,&x,&y,&u,&v,&mask) && (mask&256)){
        atomic_store(&activity,millis());
        return 1;
    }
    return busy();
}
static unsigned signature(void *im,int x,int y,int w,int h){
    unsigned s=2166136261u;
    for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++)
        s=(s^(((pixel(im,i,j)>>16)&255)>140))*16777619u;
    return s;
}
typedef struct {int first,row;unsigned numbered;} Selection;
static Selection inspect_list(void){
    static const unsigned digits[20]={
        3425560260u,2898787288u,1275629816u,3385557045u,80094140u,
        1146333240u,2850863689u,4114938935u,1579351187u,253116746u,
        1916481168u,3309061288u,1101827713u,2701814973u,1489296501u,
        3060756756u,2968595424u,2739960595u,2692129810u,40494641u};
    Selection s={0};
    if(!display)return s;
    void *im=grab(display,rootwin,240,12,200,44,~0UL,2);
    if(!im)return s;
    unsigned title=signature(im,0,0,200,44);
    release_image(im);
    if(title!=2400955396u)return s;
    im=grab(display,rootwin,348,129,60,572,~0UL,2);
    if(!im)return s;
    // Selected digits use different antialiasing. Infer position from
    // the unselected neighbours and locate blue independently.
    int blue=-1;
    for(int i=0;i<13;i++){
        unsigned key=signature(im,7,12+i*44,52,20);
        int row=0;
        for(int k=0;k<20;k++)if(key==digits[k])row=k+1;
        if(key==2490843017u)row=1;
        if(row){
            if(row<=i || (s.first && row!=s.first+i)){s.first=0;break;}
            s.first=row-i;
            s.numbered|=1u<<i;
        }
        if((pixel(im,0,22+i*44)&0xffffff)==0x007de1){
            if(blue>=0){s.first=0;break;}
            blue=i;
        }
    }
    release_image(im);
    if(s.first && blue>=0 && s.first+blue<=20)s.row=s.first+blue;
    return s;
}
static int clamp_row(int row,int n){return n<1?0:row<1?1:row>n?n:row;}

// AZ-EMU does not ship libXtst. Deliver a paired XButtonEvent only
// to the EP147 window directly beneath the verified row number.
typedef union {
    long pad[24];
    struct {
        int type;
        unsigned long serial;
        int synthetic;
        void *dpy;
        WindowID window,root,subwindow;
        unsigned long time;
        int x,y,x_root,y_root;
        unsigned state,button;
        int same_screen;
    } b;
} RowEvent;
static int tap_row(int y){
    void *lib=dlopen("libX11.so.6",RTLD_NOW|RTLD_NOLOAD);
    if(!lib)return -1;
    int (*translate)(void*,WindowID,WindowID,int,int,int*,int*,WindowID*)=dlsym(lib,"XTranslateCoordinates");
    int (*name)(void*,WindowID,char**)=dlsym(lib,"XFetchName");
    int (*free_x)(void*)=dlsym(lib,"XFree");
    int (*send)(void*,WindowID,int,long,RowEvent*)=dlsym(lib,"XSendEvent");
    int (*flush)(void*)=dlsym(lib,"XFlush");
    WindowID win=0;
    char *title=NULL;
    int x0,y0,rc=-1;
    if(translate && name && free_x && send && flush &&
       translate(display,rootwin,rootwin,380,y,&x0,&y0,&win) && win &&
       name(display,win,&title) && title){
        if(!strcmp(title,"EP147") && !held()){
            RowEvent ev={.b={.type=4,.dpy=display,.window=win,.root=rootwin,
                .x=380,.x_root=380,.y=y,.y_root=y,.button=1,.same_screen=1}};
            if(send(display,win,0,4,&ev)){
                flush(display);
                usleep(80000);
                ev.b.type=5;
                ev.b.state=256;
                rc=send(display,win,0,8,&ev)?0:-1;
                flush(display);
            }
        }
        free_x(title);
    }
    dlclose(lib);
    return rc;
}
