// SPDX-License-Identifier: GPL-3.0-only
#define _GNU_SOURCE
#include "azmod-mod.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdatomic.h>
#include "overlay.h"
#include <pthread.h>
#define ID "related-tracks"
#define FW "ep147-9e9454e357389ece"
typedef int (*Row)(void*,int,char**,char**);
static int (*run)(void*,const char*,Row,void*,char**);
static void *(*profile)(void*,void(*)(void*,const char*,unsigned long long),void*);
static const char *(*filename)(void*,const char*);
static int (*register_ext)(void(*)(void));
static int found(void *ctx,int n,char **a,char **b){
    (void)b;
    if(n!=1 || !a || !a[0])return 1;
    *(int*)ctx=atoi(a[0]);
    return 0;
}
static const az_core_v1 *api;
#include "engine.h"
#include "libraries.h"
typedef struct { unsigned ids[SUGGESTIONS],source;unsigned generation,revision; int deck; Settings settings; } Batch;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static Batch published,staged;
// A topology change invalidates queued work, but a published list remains
// valid while the same MASTER owns the same mounted library and settings.
static int batch_matches(const Batch *b,unsigned generation,int deck,unsigned id,Settings settings){
    return generation && b->generation==generation && b->deck==deck &&
        b->source==id && !memcmp(&b->settings,&settings,sizeof settings);
}
static atomic_int pending;
static atomic_uint refreshes;

static void (*result_text)(void*,const char*,int,void(*)(void*));
typedef void (*Scalar)(void*,int,void**);
static int (*create_fn)(void*,const char*,int,int,void*,Scalar,Scalar,void(*)(void*));
static void *(*user_data)(void*);
static void current_list(void *ctx,int n,void **args){
    (void)n;(void)args;

    unsigned generation=(uintptr_t)user_data(ctx);
    unsigned ids[SUGGESTIONS]={0};
    pthread_mutex_lock(&catalog_lock);
    for(int i=0;i<2;i++){
        if(generation && catalogs[i].generation==generation)
            memcpy(ids,catalogs[i].ids,sizeof ids);
    }
    pthread_mutex_unlock(&catalog_lock);
    char text[10*SUGGESTIONS+1];
    for(int i=0;i<SUGGESTIONS;i++)snprintf(text+10*i,11,"%010u",ids[i]);
    result_text(ctx,text,sizeof text-1,(void(*)(void*))-1); // SQLITE_TRANSIENT

}
// SQLCipher sets its key after open. Wait until the first content SELECT.
static void install_views(void *db){
    Volume v;
    if(!identify_volume(filename(db,"main"),&v))return;
    int code=5;
    if(run(db,fixture,found,&code,NULL))code=5;
    if(code){report_volume(&v,code);return;}
    unsigned id=index_catalog(db);
    if(!id || create_fn(db,"rt_ids",0,1,(void*)(uintptr_t)id,current_list,NULL,NULL) ||
       run(db,overlay_rows,NULL,NULL,NULL)){
        report_volume(&v,5);return;
    }
    if(run(db,overlay_list,NULL,NULL,NULL)){
        run(db,"DROP VIEW temp.playlist_content",NULL,NULL,NULL);
        report_volume(&v,5);return;
    }
    report_volume(&v,0);
#ifndef RELATED_HARDWARE
    api->log(ID,"Library %u ready",id);
#endif
}

#include "shared.h"
static int opened(void *db,char **msg,const void *ext){
    (void)msg;(void)ext;
    const char *p=filename(db,"main");
    if(p && !strncmp(p,"/media/usb/sd",13) && strstr(p,DB_SUFFIX))
        bridge_open(db,"az_related_setup_v1");
    return 0;
}
#define MASTER_VT 0x2a1c808UL

static int decode(const uint64_t words[12]) {
    if(words[0]!=MASTER_VT || words[1]!=MASTER_VT+0x38 ||
       words[2]!=MASTER_VT+0x60 || (unsigned)words[11]!=1) return -1;
    unsigned deck_id=words[11]>>32;
    return deck_id<4?(int)deck_id:-1;
}
// The renewal handler holds a shared provider at +8. A vtable match alone
// also finds unrelated copies. Require an active provider and its method.
#define RENEW_VT 0x29de458UL
#define RENEW_FN 0xa17120UL
static int provider_ok(int fd,uintptr_t addr){
    uintptr_t obj[3],vt,method,refs;
    if(pread(fd,obj,sizeof obj,addr)!=sizeof obj || obj[0]!=RENEW_VT ||
       !obj[1] || !obj[2] || (obj[1]&7) || (obj[2]&7)) return 0;
    return pread(fd,&refs,8,obj[2]+8)==8 && (unsigned)refs && (refs>>32) &&
           pread(fd,&vt,8,obj[1])==8 && vt>=0x2800000 && vt<0x3600000 &&
           pread(fd,&method,8,vt+0x30)==8 && method>=0x400000 && method<0x2800000;
}
// Only consider aligned pairs in the anonymous allocator regions. Never write to the heap.
static uintptr_t locate(uintptr_t primary,uintptr_t secondary) {
    FILE *maps=fopen("/proc/self/maps","r");
    if (!maps) return 0;
    char line[512];
    unsigned long lo=0,hi=0;
    int fd=open("/proc/self/mem",O_RDONLY);
    if(fd<0) {fclose(maps);return 0;}
    static uintptr_t buf[8192];
    uintptr_t match=0;
    int count=0;
    while(fgets(line,sizeof line,maps)) {
        if(!strstr(line,"rw-p 00000000 00:00 0") || strchr(line,'/') ||
           sscanf(line,"%lx-%lx",&lo,&hi)!=2 || hi<=lo ||
           ((uintptr_t)line>=lo && (uintptr_t)line<hi) ||
           ((uintptr_t)buf>=lo && (uintptr_t)buf<hi)) continue;
        for(uintptr_t p=lo;p<hi;p+=sizeof buf) {
            size_t n=hi-p<sizeof buf?hi-p:sizeof buf;
            if(pread(fd,buf,n,p)!=(ssize_t)n) {count=-1;break;}
            for(size_t i=0;i+1<n/8;i++)
                if(buf[i]==primary && (!secondary || buf[i+1]==secondary)) {
                    if(secondary) {
                        uint64_t candidate[12];
                        if(pread(fd,candidate,sizeof candidate,p+i*8)!=sizeof candidate ||
                           decode(candidate)<0)continue;
                    }
                    if(!secondary && !provider_ok(fd,p+i*8))continue;
                    match=p+i*8;
                    count++;
                }
        }
        if(count<0) break;
    }
    fclose(maps);
    close(fd);
    return count==1?match:0;
}
static int read_master(int fd) {
    static uintptr_t ptr;
    static int cooldown;
    if(!ptr) {
        if(cooldown>0) { cooldown--; return -1; }
        ptr=locate(MASTER_VT,MASTER_VT+0x38);
        if(!ptr) { cooldown=9; return -1; }
    }
    uint64_t words[12];
    if(pread(fd,words,sizeof words,ptr)!=sizeof words || words[0]!=MASTER_VT ||
       words[1]!=MASTER_VT+0x38 || words[2]!=MASTER_VT+0x60) {
        ptr=0;
        cooldown=4;
        return -1;
    }
    return decode(words);
}

// EP147. Use the same UI-thread playlist renewal notification
// as the core, without calling any playlist writers.
static int memfd;
#include "selection.h"
static atomic_int queued;
static int saved,checks,repair;
static unsigned long input_at_queue;
static int changed_input(void){return busy() || input_at_queue!=atomic_load(&activity);}
static void (*dispatch_original)(void*,void*,unsigned);
static uintptr_t ptr(uintptr_t base,uintptr_t offset){
    uintptr_t out;
    if(!base || (base&7) || pread(memfd,&out,8,base+offset)!=8)return 0;
    return out;
}
// Run at a native message boundary, never from SQLite or the audio thread.
// Follow the core's mlserver_chain starting at the dispatcher. Restrict the
// cache notification to the verified source connection.
static void dispatch(void *obj,void *msg,unsigned param){
    int target=atomic_load(&pending);
    if(target==1 && msg){
        uintptr_t svc=ptr(ptr((uintptr_t)obj,32),48);
        if(ptr(svc,0)==0x2ba9520){
            uintptr_t db=ptr(ptr(svc,8),48),cache=ptr(svc,24);
            if(cache && ptr(db,0)==0x2b9d368 && (ptr(db,8)&65535)){
                uintptr_t conn=ptr(db,56);
                const char *path=conn?filename((void*)conn,"main"):NULL;
                if(path && strstr(path,DB_SUFFIX) &&
                   atomic_compare_exchange_strong(&pending,&target,2)){
                    pthread_mutex_lock(&catalog_lock);
                    Catalog *target_catalog=NULL;
                    for(int i=0;i<2;i++){
                        Catalog *c=&catalogs[i];
                        if(c->generation!=staged.generation || staged.revision!=atomic_load(&topology))continue;
                        size_t len=strlen(c->volume.root);
                        if(!strncmp(path,c->volume.root,len) && !strcmp(path+len,DB_SUFFIX))
                            target_catalog=c;
                    }
                    int cancel=changed_input();
                    if(target_catalog && !cancel && !repair){
                        memcpy(target_catalog->ids,staged.ids,sizeof staged.ids);
                        pthread_mutex_lock(&lock);
                        published=staged;
                        atomic_fetch_add(&refreshes,1);
                        pthread_mutex_unlock(&lock);
                    }
                    pthread_mutex_unlock(&catalog_lock);
                    if(!target_catalog || cancel){
                        atomic_store(&pending,cancel?0:1);
                        dispatch_original(obj,msg,param);
                        return;
                    }
                    ((void (*)(uintptr_t,unsigned))0x12ff1e8)(cache,900001);
                    ((void (*)(uintptr_t,int))0x12ff968)(cache,5);
                    atomic_store(&pending,0);
                }
            }
        }
    }
    dispatch_original(obj,msg,param);
}
static void renew(void *obj){
    uintptr_t vt=0,fn=0;
    if(changed_input() || staged.revision!=atomic_load(&topology)){
        int one=1;
        atomic_compare_exchange_strong(&pending,&one,0);
        atomic_store(&queued,0);return;
    }
    if(provider_ok(memfd,(uintptr_t)obj) && pread(memfd,&vt,sizeof vt,(uintptr_t)obj)==sizeof vt && vt==RENEW_VT &&
       pread(memfd,&fn,sizeof fn,vt+16)==sizeof fn && fn==RENEW_FN){
        ((void (*)(void*))fn)(obj);
        atomic_store(&queued,2);
    }else atomic_store(&queued,-1);
}
static unsigned active_generation;
static int sample(az_deck_info *ref,unsigned ids[4],int history_tick){
    int active=read_master(memfd);
    az_deck_info decks[4]={0};
    for(int i=0;i<4;i++){
        decks[i].size=sizeof decks[i];
        if(api->deck_info(i,&decks[i]))return -1;
    }
    pthread_mutex_lock(&catalog_lock);
    int owner[4];
    for(int i=0;i<4;i++)owner[i]=resolve_deck(&decks[i]);
    if(history_tick){
        for(int k=0;k<2;k++){
            session=&sessions[k];
            if(session->generation!=catalogs[k].generation){
                memset(session,0,sizeof *session);
                session->generation=catalogs[k].generation;
            }
            for(int i=0;i<4;i++)
                observe(i,owner[i]==k && decks[i].playing==1?decks[i].content_id:0);
        }
    }
    int slot=active>=0 && active<4?owner[active]:-1;
    if(slot>=0){
        session=&sessions[slot];
        *ref=decks[active];
        for(int i=0;i<4;i++)ids[i]=owner[i]==slot?decks[i].content_id:0;
        if(history_tick)active_generation=catalogs[slot].generation;
        else if(active_generation!=catalogs[slot].generation)slot=-1;
    }else if(history_tick)active_generation=0;
    pthread_mutex_unlock(&catalog_lock);
    return slot>=0 && ref->playing==1 && ref->bpm>0?active:-1;
}
static int load_active(unsigned revision){
    static unsigned copied;
    int ok=0;
    pthread_mutex_lock(&catalog_lock);
    for(int i=0;i<2;i++){
        Catalog *c=&catalogs[i];
        if(!c->generation || c->generation!=active_generation || revision!=atomic_load(&topology))continue;
        count=c->size;
        if(copied!=c->generation){
            memcpy(library,c->songs,count*sizeof(Song));
            copied=c->generation;
        }
        mark_pairs(&c->pairs,source);
        strcpy(usb,c->volume.root);
        ok=1;
    }
    pthread_mutex_unlock(&catalog_lock);
    return ok;
}
static void *follow(void *unused){
    (void)unused;
    int prior=-1,stable=0,waited=0;
    unsigned prev_id=0,drops=0;
    uintptr_t handler=0;
    connect_screen();
    unsigned previous_generation=0,previous_revision=0;
    for(;;){
        // QMP taps arrive via X11 and can bypass the panel touch bus.
        unsigned long until=millis()+1000;
        do {usleep(40000);held();} while(millis()<until);
        prune_catalogs();
        prune_reports();
        unsigned revision=atomic_load(&topology);
        az_deck_info ref={0};
        int deck=sample(&ref,loaded,1);
        if(previous_generation!=active_generation || revision!=previous_revision){
            if(previous_generation!=active_generation){
                cached[0]=0;
                pthread_mutex_lock(&info_lock);
                coverage=(Coverage){0};
                pthread_mutex_unlock(&info_lock);
            }
            previous_generation=active_generation;
            previous_revision=revision;
            handler=0;
            checks=stable=0;
        }
#ifndef RELATED_HARDWARE
        if(prior!=deck || prev_id!=ref.content_id)
            api->log(ID,"MASTER %d library %u revision %u",deck+1,active_generation,revision);
#endif
        if(deck<0 || prior!=deck || prev_id!=ref.content_id)stable=0;
        prior=deck; prev_id=ref.content_id;
        if(deck>=0 && stable<5)stable++;
        pthread_mutex_lock(&lock);
        Batch visible=published;
        unsigned serial=atomic_load(&refreshes);
        pthread_mutex_unlock(&lock);
        if(atomic_load(&pending)==2)continue;
        if(drops!=serial){
            drops=serial;checks=saved?2:0;
            for(int i=0;i<2;i++){
                if(sessions[i].generation!=visible.generation)continue;
                session=&sessions[i];
                if(session->last_source!=visible.source)commit(visible.ids);
                session->last_source=visible.source;
            }
            for(int i=0;i<2;i++)
                if(sessions[i].generation==active_generation)session=&sessions[i];
#ifndef RELATED_HARDWARE
            int total=0;
            while(total<SUGGESTIONS && visible.ids[total])total++;
            api->log(ID,"refresh %u MASTER %d library %u rows %d",drops,visible.deck+1,visible.generation,total);
#endif
        }
        int state=atomic_load(&queued);
        if(state==1)continue;
        if(state<0)handler=0;
        if(state)atomic_store(&queued,0);
        if(atomic_load(&pending)){
            if(staged.generation==active_generation && staged.revision==revision && deck==staged.deck && ref.content_id==staged.source && ++waited<5)continue;
            int one=1;
            if(!atomic_compare_exchange_strong(&pending,&one,0))continue;

        }
        if(serial!=atomic_load(&refreshes))continue;
        if(checks && deck>=0 && visible.generation==active_generation && visible.revision==revision){
            if(deck!=visible.deck || ref.content_id!=visible.source || held() || changed_input()){
                checks=0;
            }else{
                Selection s=inspect_list();
                if(s.row==saved || !s.first || repair)checks=0;
                else if(!--checks && !changed_input()){
                    // One native row tap, never LOAD. Only act on a visible
                    // numbered row after a second matching viewport check.
                    Selection confirm=inspect_list();
                    int slot=saved-s.first;
                    if(confirm.first==s.first && confirm.row==s.row &&
                       slot>=0 && slot<13 && (confirm.numbered&(1u<<slot)) &&
                       !held() && !changed_input()){
                        int y=151+slot*44;
                        tap_row(y);
                        usleep(350000);
                    }
                    // A lost cursor can ignore touch altogether. Repeat only
                    // the notification, never the recommendation commit.
                    Selection after=inspect_list();
                    if(handler && after.first && !after.row && !held() && !changed_input()){
                        repair=1;waited=0;checks=1;
                        atomic_store(&queued,1);
                        atomic_store(&pending,1);
                        api->post_ui(ID,renew,(void*)handler);

                        continue;
                    }
                }
            }
        }
        Settings current=read_settings(api);
        if(!api->row_value(enabled_row) || deck<0 || stable<5 ||
           batch_matches(&visible,active_generation,deck,ref.content_id,current))continue;
        if(held())continue;
        if(!handler)handler=locate(RENEW_VT,0);
        if(!handler){stable=0;continue;}
        source=ref.content_id;
        if(!load_active(revision))continue;
        enrich();
        int key=0;
        for(int i=0;i<count;i++)if(library[i].id==source){key=library[i].key;break;}
        options=current;
        int n=choose(key,ref.bpm);
#ifndef RELATED_HARDWARE
        int pair_count=0;
        for(int i=0;i<count;i++)pair_count+=matched[i]!=0;
        api->log(ID,"Candidates saved=%d limit=%d tempo=%d pitch=%d",pair_count,
            sizes[options.value[SIZE]],options.value[TEMPO],options.value[PITCH]);
#endif
        Batch next={.generation=active_generation,.revision=revision,.source=source,.deck=deck,.settings=current};
        az_deck_info check={0};
        unsigned now[4];
        if(sample(&check,now,0)!=deck || memcmp(now,loaded,sizeof now) ||
           check.content_id!=source || fabs(check.bpm-ref.bpm)>0.1){stable=0;continue;}
        for(int i=0;i<n;i++){
            next.ids[i]=picks[i].id;
        }
        Settings latest=read_settings(api);
        if(memcmp(&latest,&current,sizeof current))continue;
        if(held() || !api->row_value(enabled_row) || revision!=atomic_load(&topology))continue;
        input_at_queue=atomic_load(&activity);
        Selection before=inspect_list();
        if(changed_input())continue;
        pthread_mutex_lock(&catalog_lock);
        int single=!catalogs[1].generation || !catalogs[0].generation;
        pthread_mutex_unlock(&catalog_lock);
        pthread_mutex_lock(&info_lock);
        single=single && !reports[0].code && !reports[1].code;
        pthread_mutex_unlock(&info_lock);
        saved=single && before.first?clamp_row(before.row?before.row:before.first,n):0;
        repair=0;
        staged=next;
        waited=0;
        atomic_store(&queued,1);
        atomic_store(&pending,1);
        api->post_ui(ID,renew,(void*)handler);
    }
    return NULL;
}
static int init(const az_core_v1 *c){
    if(strcmp(c->fw_tag(),FW))return -1;
    char model[64]={0};
    FILE *f=fopen("/proc/device-tree/model","r");
    if(!f)return -1;
    size_t n=fread(model,1,sizeof model-1,f);
    fclose(f);
    if(!n)return -1;
#ifndef RELATED_HARDWARE
    if(strcmp(model,"linux,dummy-virt") || access("/dev/subucom_ctrl",F_OK))return -1;
#else
    if(!strcmp(model,"linux,dummy-virt"))return -1;
#endif
    if(!AZ_HAS(c,log)||!AZ_HAS(c,post_ui)||!AZ_HAS(c,deck_info)||!AZ_HAS(c,thread_start))return -1;
    if(!AZ_HAS(c,frame_filter)||!AZ_HAS(c,touch_filter)||
       c->frame_filter(ID,AZ_FILTER_RAW|(1u<<AZ_BUS_MIXER_IN),wheel,NULL)||
       c->touch_filter(ID,finger,NULL))return -1;
    if(!AZ_HAS(c,register_row)||!AZ_HAS(c,row_value))return -1;
    static const az_row_v1 group={.size=sizeof(az_row_v1),.key="rt-options",
        .label="Related Tracks",.kind=AZ_ROW_TOGGLE,.flags=AZ_ROW_DEFAULT_ON,.help="Enable automatic playlist refresh."};
    enabled_row=c->register_row(ID,&group);
    if(enabled_row<0)return -1;
    for(int i=0;i<ROWS;i++){
        handles[i]=c->register_row(ID,&rows[i]);
        if(handles[i]<0)return -1;
    }
    static const az_screen_v1 page={.size=sizeof(az_screen_v1),.on_draw=show_info,.on_input=info_input};
    static const az_row_v1 details={.size=sizeof(az_row_v1),.kind=AZ_ROW_SCREEN,
        .key="rt-info",.label="Related Tracks Library Info",
        .help="USB scan status and metadata coverage. Keep Playlist Editing off.",.screen=&page};
    if(c->register_row(ID,&details)<0)return -1;
    api=c;
    result_text=dlsym(RTLD_DEFAULT,"sqlite3_result_text");
    create_fn=dlsym(RTLD_DEFAULT,"sqlite3_create_function");
    if(!result_text||!create_fn)return -1;
    run=dlsym(RTLD_DEFAULT,"sqlite3_exec");
    filename=dlsym(RTLD_DEFAULT,"sqlite3_db_filename");
    bridge_db=dlsym(RTLD_DEFAULT,"sqlite3_user_data");
    if(!bridge_db)return -1;
    user_data=bridge_db;
    profile=dlsym(RTLD_DEFAULT,"sqlite3_profile");
    register_ext=dlsym(RTLD_DEFAULT,"sqlite3_auto_extension");

    if(!run||!filename||!profile||!register_ext)return -1;

    memfd=open("/proc/self/mem",O_RDONLY|O_CLOEXEC);
    if(memfd<0)return -1;
    if(!AZ_HAS(c,claim_hook) ||
       c->claim_hook(ID,0x1368430,dispatch,(void**)&dispatch_original)){
        close(memfd);return -1;
    }
    if(api->thread_start(ID,"related",follow,NULL)){close(memfd);return -1;}
    if(register_ext((void(*)(void))opened))atomic_store(&setup_failed,1);
    return 0;
}
static const char *const tags[]={FW,NULL};
static const az_mod_v1 mod={.abi=AZ_MOD_ABI,.size=sizeof mod,.id=ID,.fw_tags=tags,.init=init};
const az_mod_v1 *az_mod_v1_entry(void){return &mod;}
