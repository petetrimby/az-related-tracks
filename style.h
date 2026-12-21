// SPDX-License-Identifier: GPL-3.0-only
// Bounded, read-only DeviceSQL metadata index for the active USB. Worker thread only.
#pragma once
#include <sys/stat.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
typedef struct { unsigned id,genre,tempo,duration; uint64_t tags,components,situation; } Style;
enum { STYLE_CAP=32768 };
static Style styles[STYLE_CAP];
enum { GENRE, COMPONENTS, SITUATION, GROUPS };
static const char *const group_names[GROUPS]={"genre","components","situation"};
static uint64_t vocal_bits,rhythm_bits;
// Map export-specific Situation IDs to stable roles. MSP and
// unknown labels have no automatic role, even when shared by two tracks.
enum { ROLE_PEAK=1, ROLE_BUILD=2, ROLE_START=4, ROLE_CHILL=8, ROLE_FINISH=16 };
static unsigned char roles[64];
static unsigned tag_ids[GROUPS][64],tag_count[GROUPS],parents[GROUPS];
static unsigned word(const unsigned char *p) { return p[0]|((unsigned)p[1]<<8); }
static unsigned number(const unsigned char *p) { return word(p)|(word(p+2)<<16); }
static Style *style_find(unsigned id,int create) {
    if(!id) return NULL;
    unsigned slot=(id*2654435761u)>>17;
    for(int n=0;n<128;n++,slot=(slot+1)%STYLE_CAP) {
        Style *s=&styles[slot];
        if(s->id==id) return s;
        if(!s->id) {
            if(!create) return NULL;
            s->id=id;
            return s;
        }
    }
    return NULL;
}
static int label_matches(const unsigned char *p,size_t n,const char *name) {
    if(!n) return 0;
    size_t len=strlen(name),width=1;
    if(p[0]&1) {
        if(n<1+len || (size_t)(p[0]>>1)!=1+len) return 0;
        p++;
    } else {
        width=p[0]==0x90?2:1;
        if((p[0]!=0x90 && p[0]!=0x40) || n<4+len*width || word(p+1)!=4+len*width) return 0;
        p+=4;
    }
    for(size_t i=0;i<len;i++)
        if((p[i*width]|32)!=name[i] || (width==2 && p[i*width+1])) return 0;
    return 1;
}
// Match names within Components only. Bit positions vary between exports.
static void classify_component(const unsigned char *p,size_t len,unsigned index) {
    static const char *const voice[]={"vocal","vocals","acapella","acappella","a cappella","a capella"};
    static const char *const rhythm[]={"percussion","breakbeat","909","drums"};
    for(size_t i=0;i<sizeof voice/sizeof voice[0];i++)
        if(label_matches(p,len,voice[i])) vocal_bits|=UINT64_C(1)<<index;
    for(size_t i=0;i<sizeof rhythm/sizeof rhythm[0];i++)
        if(label_matches(p,len,rhythm[i])) rhythm_bits|=UINT64_C(1)<<index;
}
static void metadata_row(int pass,const unsigned char *r,size_t len) {
    if(pass==0 && len>=136) {
        Style *s=style_find(number(r+72),1);
        if(s) { s->genre=number(r+60); s->tempo=number(r+56); s->duration=word(r+84); }
    } else if(pass==1 && len>=32 && !number(r+12)) {
        for(int g=0;g<GROUPS;g++)
            if(label_matches(r+31,len-31,group_names[g])) parents[g]=number(r+20);
    } else if(pass==2 && len>=24) {
        for(int g=0;g<GROUPS;g++)
            if(parents[g] && number(r+12)==parents[g] && tag_count[g]<64) {
                if(g==COMPONENTS && len>31) classify_component(r+31,len-31,tag_count[g]);
                if(g==SITUATION && len>31) {
                    const unsigned char *p=r+31;
                    roles[tag_count[g]]=(label_matches(p,len-31,"finisher") || label_matches(p,len-31,"finishers"))?ROLE_FINISH:
                        label_matches(p,len-31,"peak time")?ROLE_PEAK:
                        label_matches(p,len-31,"build up")?ROLE_BUILD:
                        label_matches(p,len-31,"starter")?ROLE_START:
                        label_matches(p,len-31,"chilled afternoon")?ROLE_CHILL:0;
                }
                tag_ids[g][tag_count[g]++]=number(r+20);
            }
    } else if(pass==3 && len>=12) {
        unsigned tag=number(r+8);
        if(!tag) return;
        for(int g=0;g<GROUPS;g++) for(unsigned i=0;i<tag_count[g];i++) {
            if(tag_ids[g][i]!=tag) continue;
            Style *s=style_find(number(r+4),0);
            if(!s) return;
            uint64_t *mask=g==GENRE?&s->tags:g==COMPONENTS?&s->components:&s->situation;
            *mask|=g==SITUATION?roles[i]:(UINT64_C(1)<<i);
            return;
        }
    }
}
static int table(FILE *f,int pass) {
    unsigned type=pass==0?0:pass==3?4:3;
    static unsigned char page[4096];
    if(fseek(f,0,SEEK_END)) return 0;
    long bytes=ftell(f);
    if(bytes<8192 || bytes>256L*1024*1024 || fseek(f,0,SEEK_SET) ||
       fread(page,1,sizeof page,f)!=sizeof page || number(page+4)!=sizeof page) return 0;
    unsigned tables=number(page+8),idx=0,last=0;
    if(tables>(sizeof page-28)/16) return 0;
    for(unsigned t=0;t<tables;t++) {
        unsigned char *e=page+28+16*t;
        if(number(e)==type) {idx=number(e+8);last=number(e+12);break;}
    }
    unsigned pages=(unsigned)bytes/sizeof page;
    static unsigned char seen[65536];
    memset(seen,0,pages);
    while(idx && idx<pages && !seen[idx]) {
        seen[idx]=1;
        if(fseek(f,(long)idx*sizeof page,SEEK_SET) || fread(page,1,sizeof page,f)!=sizeof page) return 0;
        if(number(page+8)==type && !(page[27]&64)) {
            unsigned nr=word(page+34);
            if(nr==8191 || nr<page[24]) nr=page[24];
            if(nr>1800) return 0;
            unsigned end=sizeof page-36*((nr+15)/16);
            for(unsigned k=0;k<nr;k++) {
                unsigned base=sizeof page-36*(k/16);
                if(!(word(page+base-4)&(1u<<(k%16)))) continue;
                unsigned pos=40+word(page+base-6-2*(k%16));
                if(pos<end) metadata_row(pass,page+pos,end-pos);
            }
        }
        if(idx==last) return 1;
        idx=number(page+12);
    }
    return 0;
}
static void style_load(const char *root) {
    char path[512];
    memset(styles,0,sizeof styles);
    vocal_bits=rhythm_bits=0;
    memset(roles,0,sizeof roles);
    memset(tag_count,0,sizeof tag_count);
    memset(parents,0,sizeof parents);
    if(!root[0] || strlen(root)>450) return;
    snprintf(path,sizeof path,"%s/PIONEER/rekordbox/export.pdb",root);
    FILE *f=fopen(path,"rb");
    if(!f) return;
    int ok=table(f,0);
    fclose(f);
    if(!ok) { memset(styles,0,sizeof styles); return; }
    snprintf(path,sizeof path,"%s/PIONEER/rekordbox/exportExt.pdb",root);
    f=fopen(path,"rb");
    if(!f) return;
    ok=table(f,1) && table(f,2) && table(f,3);
    fclose(f);
    if(!ok) for(int i=0;i<STYLE_CAP;i++) styles[i].tags=styles[i].components=styles[i].situation=0;
}
