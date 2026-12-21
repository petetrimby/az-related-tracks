// SPDX-License-Identifier: GPL-3.0-only
// Ranking state belongs to the worker. Only coverage is shared with the menu.
#include "match.h"
#include "style.h"
static void draw_status(az_draw *,az_rect,int);
typedef struct { unsigned id; int key,matched_key; double residual; double bpm,len,score; uint64_t tags,components,situation; unsigned genre; char title[192],name[192],artist[96]; } Song;
enum { SUGGESTIONS=20, POOL=80 };
static Song library[20000], picks[SUGGESTIONS];
static int count;
static unsigned source,loaded[4];
// Fold ASCII punctuation and case without dropping UTF-8 bytes.
static void fold(char *dst,size_t cap,const char *src) {
    while(src && *src && cap>1) {
        unsigned char c=*src++;
        if(c>='A' && c<='Z') c+='a'-'A';
        if((c>='a' && c<='z') || (c>='0' && c<='9') || c>=128) {
            *dst++=c;
            cap--;
        }
    }
    *dst=0;
}
static int same(const Song *a,const Song *b) {
    if(a->id==b->id) return 1;
    if(!a->name[0] || !b->name[0]) return 0;
    if(a->artist[0] && b->artist[0] && strcmp(a->artist,b->artist) &&
       strcmp(a->artist,"unknownartist") && strcmp(b->artist,"unknownartist")) return 0;
    if(a->bpm>0 && b->bpm>0 && fabs(a->bpm-b->bpm)>0.6) return 0;
    size_t x=strlen(a->name),y=strlen(b->name),n=x<y?x:y;
    if(strncmp(a->name,b->name,n)) return 0;
    if(x!=y) return n>=20 && labs((long)x-(long)y)<=10 &&
        (a->key==b->key || (a->len && b->len && fabs(a->len-b->len)<=3));
    return !a->len || !b->len || fabs(a->len-b->len)<=5;
}
#define LIMIT 20000
#include "pairs.h"
typedef struct {
    unsigned generation,last_source,history[LIMIT],seen[4],ticks[4],recent[8][SUGGESTIONS],round_no;
    int nh;
} Session;
static Session sessions[2];
static Session *session=sessions;
static int played(unsigned id) {
    for(int i=0;i<session->nh;i++) if(session->history[i]==id) return 1;
    return 0;
}
static void observe(int side,unsigned id) {
    if(session->seen[side]!=id) { session->seen[side]=id; session->ticks[side]=0; }
    if(!id || session->ticks[side]>=5 || ++session->ticks[side]<5 || played(id)) return;
    if(session->nh>=LIMIT)return;
    session->history[session->nh++]=id;
}
static char usb[256];
typedef struct {
    int total,bpm,keys,genres,tags,components,situations;
} Coverage;
static Coverage coverage;
static pthread_mutex_t info_lock=PTHREAD_MUTEX_INITIALIZER;
static void show_info(az_draw *draw,az_rect area,void *user){
    (void)user;
    pthread_mutex_lock(&info_lock);
    Coverage c=coverage;
    pthread_mutex_unlock(&info_lock);
    int h=area.h/9;
    int x=area.x+24;
    int y=area.y+h/2;
    char line[80];
    draw_status(draw,area,h);
    if(!c.total){
        api->draw_text(draw,x,y,"Play a unique MASTER track. Keep Playlist Editing off.",20,api->color(AZ_COL_TEXT));
        return;
    }
    snprintf(line,sizeof line,"Library info   /   %d tracks",c.total);
    api->draw_text(draw,x,y,line,24,api->color(AZ_COL_HI));
    const char *labels[]={"BPM","Key","Standard genre","Genre My Tags","Components","Situation"};
    int counts[]={c.bpm,c.keys,c.genres,c.tags,c.components,c.situations};
    for(int i=0;i<6;i++){
        y+=h;
        api->draw_text(draw,x,y,labels[i],20,api->color(AZ_COL_TEXT));
        snprintf(line,sizeof line,"%d   (%.1f%%)",counts[i],100.*counts[i]/c.total);
        api->draw_text(draw,area.x+area.w/2,y,line,20,api->color(AZ_COL_TEXT));
    }
}
static int info_input(const az_event *event,void *user){
    (void)event;(void)user;
    return 0;
}
static void detect_metadata(void){
    Coverage c={.total=count};
    for(int i=0;i<count;i++){
        const Song *s=&library[i];
        c.bpm+=s->bpm>0 && isfinite(s->bpm);
        c.keys+=s->key!=0;
        c.genres+=s->genre!=0;
        c.tags+=s->tags!=0;
        c.components+=s->components!=0;
        c.situations+=s->situation!=0;
    }
    pthread_mutex_lock(&info_lock);
    coverage=c;
#ifndef RELATED_HARDWARE
    if(api && api->log)api->log(ID,"Coverage tracks=%d bpm=%d keys=%d genre=%d tags=%d components=%d situation=%d",
        c.total,c.bpm,c.keys,c.genres,c.tags,c.components,c.situations);
#endif
    pthread_mutex_unlock(&info_lock);
}
static char cached[256];
static void enrich(void) {
    if(strcmp(cached,usb)) {
        style_load(usb);
        strcpy(cached,usb);
    }
    for(int i=0;i<count;i++) {
        Song *s=&library[i];
        s->genre=0;
        s->tags=s->components=s->situation=0;
        Style *st=style_find(s->id,0);
        if(!st || fabs(st->tempo/100.0-s->bpm)>0.1 ||
           (st->duration && s->len && fabs(st->duration-s->len)>2)) continue;
        s->tags=st->tags;
        s->components=st->components;
        s->situation=st->situation;
        s->genre=st->genre;
    }
    detect_metadata();
}
static void fill_song(Song *s,const az_track *t){
    s->id=t->id;
    s->bpm=t->bpm;
    s->len=t->len_s;
    fold(s->name,sizeof s->name,t->title);
    fold(s->artist,sizeof s->artist,t->artist);
    s->key=camelot(t->key);
    snprintf(s->title,sizeof s->title,"%s",t->title);
}
static int __attribute__((unused)) track(const az_track *t, void *unused){
    (void)unused;
    if(count==LIMIT)return 1;
    fill_song(&library[count++],t);
    return 0;
}
// Weight only tracks that already passed the harmonic and pitch limits.
static int artist_match(const Song *a,const Song *b) {
    return *a->artist && strcmp(a->artist,"unknownartist") &&
           strcmp(a->artist,"variousartists") && !strcmp(a->artist,b->artist);
}
static double affinity(const Song *a,const Song *b) {
    if(a->tags && b->tags) {
        int common=__builtin_popcountll(a->tags & b->tags);
        return 2.0*common/(__builtin_popcountll(a->tags)+__builtin_popcountll(b->tags));
    }
    // Genre fields are coarser than My Tags. Unknown is neutral.
    if(a->genre && b->genre)return a->genre==b->genre?.85:.25;
    return 0.5;
}
static int vocal_clash(const Song *ref,const Song *s) {
    return ref && (ref->components & vocal_bits) && (s->components & vocal_bits);
}
// Current MASTER only. A chilled setting takes precedence, then the
// highest active stage. Award one bonus, never stack multiple roles.
static int direction_bonus(unsigned ref,unsigned next) {
    int mode=options.value[MODE];
    if(mode==FINISH)return next&ROLE_FINISH?30:next&ROLE_PEAK?14:0;
    if(mode!=AUTOMATIC){
        const unsigned stages[]={ROLE_CHILL,ROLE_START,ROLE_BUILD,ROLE_PEAK};
        int stage=ref&ROLE_CHILL?0:ref&ROLE_PEAK?3:ref&ROLE_BUILD?2:ref&ROLE_START?1:-1;
        if(stage<0)return 0;
        int target=stage;
        if(mode==BUILD && stage<3)target++;
        if(mode==WIND_DOWN && stage>0)target--;
        if(next&stages[target])return target!=stage && (next&stages[stage])?26:22;
        return next&stages[stage]?9:0;
    }
    if(ref & ROLE_CHILL) {
        if(next & ROLE_CHILL) return 12;
        if(next & ROLE_PEAK) return 0;
        return (next & ROLE_START)?6:(next & ROLE_BUILD)?3:0;
    }
    if(ref & ROLE_PEAK) {
        if(next & ROLE_PEAK) return (next & ROLE_BUILD)?14:10;
        return (next & ROLE_BUILD)?6:0;
    }
    if(ref & ROLE_BUILD) {
        if(next & ROLE_BUILD) return (next & ROLE_PEAK)?18:12;
        return (next & ROLE_PEAK)?8:0;
    }
    if(ref & ROLE_START) {
        if(next & ROLE_START) return (next & ROLE_BUILD)?18:12;
        return (next & ROLE_BUILD)?8:0;
    }
    return 0;
}
// Extra descriptors on the candidate do not dilute the MASTER track's matches.
static double context_bonus(const Song *ref,const Song *s) {
    if(!ref) return 0;
    double bonus=direction_bonus(ref->situation,s->situation);
    uint64_t character=ref->components & ~vocal_bits;
    if(character)
        bonus+=15.0*__builtin_popcountll(character & s->components)/
                    __builtin_popcountll(character);
    if((ref->components & vocal_bits) && (s->components & rhythm_bits)) bonus+=5.0;
    return bonus;
}
// Equal playback BPM cancels from the ratio. +1 semitone moves
// seven places forward on the Camelot ring, preserving major/minor.
static int tuned_key(int key,double master,double candidate,double *residual){
    *residual=0;
    if(!key || !isfinite(master) || !isfinite(candidate) || master<=0 || candidate<=0)return key;
    double cents=1200*(log2(master)-log2(candidate));
    int steps=(int)round(cents/100);
    *residual=cents-100*steps;
    int ring=((key-1)%12+7*(steps%12)+84)%12;
    return 1+ring+(key>12?12:0);
}
static double quality(const Song *ref,const Song *s,int key,double bpm) {
    int effective=options.value[PITCH]?s->matched_key:s->key;
    double harmonic=effective==key?1.0:abs(effective-key)==12?0.85:0.90;
    int distance=abs(effective-key);
    if(distance==2 || distance==10)harmonic=.65;
    double delta=(s->bpm-bpm)/(windows[options.value[TEMPO]]*bpm);
    double tempo=1-fabs(delta);
    if(options.value[MODE]==BUILD || options.value[MODE]==WIND_DOWN){
        double directed=options.value[MODE]==BUILD?delta:-delta;
        tempo=1-fabs(directed-.4)/1.4;
    }
    static const double genre_weights[]={0,15,30,50};
    double style=ref?affinity(ref,s):0.5;
    double penalty=options.value[PITCH]?fabs(s->residual)*0.16:0;
    // Use one set of weights for the entire ranking. Sparse candidates
    // never get extra tempo points simply for lacking tags.
    double total=coverage.total?coverage.total:1;
    double components=ref && ref->components?coverage.components/total:0;
    double situations=options.value[MODE]==FINISH || (ref && (ref->situation&15))
        ?coverage.situations/total:0;
    double missing=1-(components+situations)/2;
    double genre=genre_weights[options.value[GENRE_WEIGHT]];
    double available=0;
    if(ref && genre>0){
        if(ref->tags)available=coverage.tags/total;
        if(ref->genre)available=fmax(available,coverage.genres/total);
    }
    double extra=missing*16;
    double style_weight=genre*(1+missing*.3*available);
    double technical=extra*(1-available*.5)+genre*(1-available)*.4;
    double score=(35+technical*.55)*harmonic+(35+technical*.45)*tempo;
    score+=style_weight*(style-.5)+context_bonus(ref,s)-penalty;
    if(ref && artist_match(ref,s))score-=penalties[options.value[ARTISTS]];
    return score;
}
static int same_mix_family(const Song *a,const Song *b) {
    // Avoid two versions of a title together, even when artist metadata is absent.
    size_t la=strcspn(a->title,"(["),lb=strcspn(b->title,"([");
    while(la && a->title[la-1]==' ') la--;
    while(lb && b->title[lb-1]==' ') lb--;
    return la>=8 && la==lb && !strncmp(a->title,b->title,la);
}

static int age(unsigned id) {
    for(unsigned i=1;i<=8 && i<=session->round_no;i++)
        for(int k=0;k<SUGGESTIONS;k++) if(session->recent[(session->round_no-i)%8][k]==id) return i;
    return 9;
}
static void commit(const unsigned ids[SUGGESTIONS]) {
    memcpy(session->recent[session->round_no++%8],ids,sizeof session->recent[0]);
}
static double priority(const Song *s,int pos) {
    double value=s->score;
    if(pos>=2) value-=1.5*(9-age(s->id));
    // Keep the best opener. Let nearby compatible alternatives compete
    // with repeated keys without forcing a weak match into the list.
    int repeats=0;
    for(int i=0;i<pos;i++) {
        if(s->matched_key==picks[i].matched_key)repeats++;
        if(artist_match(s,&picks[i])) value-=penalties[options.value[ARTISTS]];
        if(same_mix_family(s,&picks[i])) value-=24;
    }
    return value-(1<< (options.value[KEYS]+1))*(repeats<3?repeats:3);
}
static int choose(int key,double bpm) {
    Song *ref=NULL;
    static int blocked[LIMIT];
    int nb=0;
    for(int i=0;i<count;i++) {
        unsigned id=library[i].id;
        if(id==source) ref=&library[i];
        int skip=options.value[HISTORY] && played(id);
        for(int j=0;j<4;j++) if(id==loaded[j]) skip=1;
        if(skip) blocked[nb++]=i;
    }
    int limit=sizes[options.value[SIZE]],saved=0;
    // Manual matches bypass automatic musical filters, never exclusions.
    for(int i=0;i<count && saved<limit;i++){
        if(!matched[i] || library[i].id==source)continue;
        int skip=0;
        for(int j=0;j<nb;j++)if(same(&library[i],&library[blocked[j]])){skip=1;break;}
        if(skip)continue;
        blocked[nb++]=i;
        picks[saved]=library[i];
        picks[saved++].matched_key=library[i].key;
    }
    if(saved==limit || !key)return saved;
    Song *pool[POOL];
    int n=0;
    for(int i=0;i<count;i++) {
        Song *s=&library[i];
        if(!s->id || !in_range(bpm,s->bpm)) continue;
        s->matched_key=s->key;
        s->residual=0;
        if(options.value[PITCH] && ref)
            s->matched_key=tuned_key(s->key,ref->bpm,s->bpm,&s->residual);
        if(!compatible(key,s->matched_key))continue;
        int skip=0;
        for(int j=0;j<nb;j++) {
            Song *other=&library[blocked[j]];
            if(!same(s,other)) continue;
            skip=1;
            break;
        }
        if(skip) continue;
        if(options.value[VOCALS] && vocal_clash(ref,s)) continue;
        int pos=0;
        s->score=quality(ref,s,key,bpm);
        while(pos<n && pool[pos]->score>=s->score) pos++;
        if(pos==POOL) continue;
        int replace=n;
        for(int j=0;j<n;j++) if(same(pool[j],s)) {replace=j;break;}
        if(replace<pos) continue;
        if(replace==n && n<POOL) n++;
        for(int j=replace<POOL?replace:POOL-1;j>pos;j--) pool[j]=pool[j-1];
        pool[pos]=s;
    }
    int take=n<limit-saved?n:limit-saved;
    for(int i=0;i<take;i++) {
        int best=i;
        for(int j=i+1;j<n;j++)
            if(priority(pool[j],i+saved)>priority(pool[best],i+saved)) best=j;
        picks[i+saved]=*pool[best];
        for(int j=best;j>i;j--) pool[j]=pool[j-1];
    }
    return saved+take;
}
