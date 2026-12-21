// SPDX-License-Identifier: GPL-3.0-only
#include "related-tracks.c"
#include <assert.h>
static void *test_user(void *ctx){return ctx;}
static char snapshot[201];
static void capture(void *ctx,const char *s,int len,void(*release)(void*)){
    (void)ctx;
    assert(len==200 && release==(void(*)(void*))-1);
    memcpy(snapshot,s,len);
}
static char lines[1024];
static uint32_t color(int role){return role;}
static void draw(az_draw *ctx,int x,int y,const char *label,int size,uint32_t rgb){
    (void)ctx;(void)rgb;
    assert(x>=0 && x<1100 && y>=0 && y+size<=540);
    assert(strlen(label)+strlen(lines)+2<sizeof lines);
    strcat(lines,label);
    strcat(lines,"\n");
}
int main(void){
    assert(clamp_row(20,13)==13 && clamp_row(20,20)==20);
    assert(clamp_row(0,13)==1 && clamp_row(1,0)==0);
    unsigned char frame[96]={0};
    assert(!wheel(AZ_BUS_MIXER_IN,frame,sizeof frame,NULL));
    frame[34]=9;
    assert(!wheel(AZ_BUS_MIXER_IN,frame,sizeof frame,NULL) && busy());
    atomic_store(&activity,millis()-751);
    assert(!busy());
    input_at_queue=atomic_load(&activity);
    az_touch touch={.down=1};
    assert(finger(&touch,NULL)==AZ_TOUCH_PASS && changed_input());
    atomic_store(&pending,1);
    atomic_store(&queued,1);
    renew(NULL);
    assert(!atomic_load(&pending) && !atomic_load(&queued));
    puts("Clamp, encoder, touch and queued cancellation passed");
    user_data=test_user; result_text=capture;
    current_list((void*)1,0,NULL);
    assert(strspn(snapshot,"0")==200);
    staged=(Batch){.source=69,.deck=0,.ids={90,238,133,193,91}};
    current_list((void*)1,0,NULL);
    assert(strspn(snapshot,"0")==200);
    Song a={.id=72,.title="Walk On"},b={.id=72,.title="Remember"};
    catalogs[0]=(Catalog){.generation=1,.songs=&a,.size=1};
    catalogs[1]=(Catalog){.generation=2,.songs=&b,.size=1,.ids={987}};
    az_deck_info deck={.content_id=72,.title="Remember"};
    assert(resolve_deck(&deck)==1);
    strcpy(a.title,b.title);
    assert(resolve_deck(&deck)==-1);
    memcpy(catalogs[0].ids,staged.ids,sizeof staged.ids);
    current_list((void*)1,0,NULL);
    assert(!strncmp(snapshot,"00000000900000000238000000013300000001930000000091",50));
    current_list((void*)2,0,NULL);
    assert(!strncmp(snapshot,"0000000987",10));
    Volume old={.root="/media/usb/sdb",.mount_id=134,.device=1,.inode=2};
    Volume fresh=old;
    fresh.mount_id++;
    assert(!same_volume(&old,&fresh));
    catalogs[1].volume=old;
    catalogs[0].songs=catalogs[1].songs=NULL; // the fixture above is stack-backed
    unsigned revision=atomic_load(&topology);
    prune_catalogs(); // no guest USB mounts on the host
    assert(!catalogs[1].generation && atomic_load(&topology)>revision);
    catalogs[1]=(Catalog){.volume=fresh,.generation=3,.ids={123}};
    current_list((void*)2,0,NULL);
    assert(strspn(snapshot,"0")==200);
    session=&sessions[1];
    for(int i=0;i<5;i++)observe(0,72);
    assert(played(72));
    session=&sessions[0];
    assert(!played(72));
    puts("USB ID collision, ambiguous source, independent rows, history and stale connection passed");
    catalogs[0]=(Catalog){.generation=1,.ids={4294967295u,1,[19]=4294967295u}};
    current_list((void*)1,0,NULL);
    assert(!strncmp(snapshot,"42949672950000000001",20) && !strcmp(snapshot+190,"4294967295"));
    uint64_t native[12]={MASTER_VT,MASTER_VT+0x38,MASTER_VT+0x60};
    for(unsigned i=0;i<5;i++){
        native[11]=((uint64_t)i<<32)|1;
        assert(decode(native)==(i<4?(int)i:-1));
    }
    native[11]=0;
    assert(decode(native)==-1);
    for(int i=0;i<5;i++)observe(0,69);
    assert(played(69));
    puts("Snapshot, MASTER and play history passed");

    const az_core_v1 fake={.draw_text=draw,.color=color};
    api=&fake;
    Volume other={.root="/media/usb/sda",.mount_id=1};
    report_volume(&old,3);
    report_volume(&other,2);
    show_info(NULL,(az_rect){0,0,1100,540},NULL);
    assert(strstr(lines,"sda  /  Over 20,000") && strstr(lines,"sdb  /  Rename existing"));
    assert(strstr(lines,"Keep Playlist Editing off"));
    puts("Library Info reports both rejected libraries independently");
    api=NULL;
    assert(reports[0].code==3);
    report_volume(&fresh,0);
    assert(!reports[0].code && same_volume(&reports[0].volume,&fresh));
    input_at_queue=atomic_load(&activity);
    atomic_store(&queued,1);
    atomic_store(&pending,1);
    staged.revision=atomic_load(&topology)-1;
    renew(NULL);
    assert(!atomic_load(&queued) && !atomic_load(&pending));
    Batch prior={.generation=5,.source=69,.revision=1,.settings=options};
    assert(batch_matches(&prior,5,0,69,options));
    assert(!batch_matches(&prior,6,0,69,options));
    assert(!batch_matches(&prior,5,1,69,options));
    assert(!batch_matches(&prior,5,0,70,options));
    prior.settings.value[SIZE]++;
    assert(!batch_matches(&prior,5,0,69,options));
    char number[32];
    char *row[]={number,"Sample","Artist","8A","12800","300"};
    Catalog c={0};
    const char *bad[]={"0","-1","4294967296","77x",""};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){
        strcpy(number,bad[i]);
        assert(catalog_row(&c,6,row,NULL));
    }
    for(int pass=0;pass<2;pass++){
        Catalog *bank=&catalogs[pass];
        *bank=(Catalog){.generation=10+pass};
        for(int j=1;j<=LIMIT;j++){
            snprintf(number,sizeof number,"%d",j);
            assert(!catalog_row(bank,6,row,NULL));
            if(j==1)assert(catalog_row(bank,6,row,NULL));
        }
        strcpy(number,"20001");
        assert(catalog_row(bank,6,row,NULL));
        assert(lookup(bank,LIMIT) && !lookup(bank,LIMIT+1));
    }
    for(int i=0;i<100;i++){
        active_generation=10+i%2;
        assert(load_active(atomic_load(&topology)) && count==LIMIT);
        assert(!load_active(atomic_load(&topology)+1));
    }
    forget_catalog(&catalogs[0]);
    forget_catalog(&catalogs[1]);
    printf("100 full catalogue switches passed, three song buffers up to %zu bytes\n",
           sizeof(Song)*(LIMIT+2*((LIMIT+255)/256)*256));
}
