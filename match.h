#pragma once
#include "settings.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>
// Minor keys 1..12, major keys 13..24.
static int camelot(const char *s) {
    if(!s || !*s) return 0;
    char *end;
    long n=strtol(s,&end,10);
    if(n>=1 && n<=12 && (*end=='A'||*end=='B') && !end[1])
        return (int)n+(*end=='B'?12:0);
    static const char *keys[]={"Abm","Ebm","Bbm","Fm","Cm","Gm","Dm","Am","Em","Bm","F#m","C#m",
        "B","F#","Db","Ab","Eb","Bb","F","C","G","D","A","E"};
    static const char *alt[]={"G#m","D#m","A#m","","","","","","","","Gbm","Dbm",
        "Cb","Gb","C#","G#","D#","A#","","","","","",""};
    for(int i=0;i<24;i++) if(!strcmp(s,keys[i])||!strcmp(s,alt[i])) return i+1;
    return 0;
}
static int compatible(int a,int b) {
    if(!a||!b) return 0;
    int d=abs(a-b);
    if(options.value[HARMONY]==0)return d==0 || d==12;
    if(options.value[HARMONY]==2 && (a-1)/12==(b-1)/12 && (d==2 || d==10))return 1;
    return d==12 || ((a-1)/12==(b-1)/12 && (d==0||d==1||d==11));
}
static int in_range(double bpm,double candidate) {
    return bpm>0 && isfinite(bpm) && fabs(candidate-bpm)<=windows[options.value[TEMPO]]*bpm+1e-9;
}
