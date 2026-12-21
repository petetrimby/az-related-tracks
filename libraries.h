// SPDX-License-Identifier: GPL-3.0-only
// A connection gets an immutable generation number. A replacement volume
// at the same mount point cannot inherit a previous connection's rows.
#define DB_SUFFIX "/PIONEER/rekordbox/exportLibrary.db"
typedef struct {
    char root[64];
    unsigned mount_id;
    dev_t device;
    ino_t inode;
} Volume;
typedef struct {
    Volume volume;
    unsigned generation;
    unsigned ids[SUGGESTIONS];
    Song *songs;
    PairList pairs;
    int size;
} Catalog;
static Catalog catalogs[2];
static unsigned generation_counter;
static pthread_mutex_t catalog_lock=PTHREAD_MUTEX_INITIALIZER;
static atomic_uint topology;

static int identify_volume(const char *path,Volume *out){
    const char *suffix=path?strstr(path,DB_SUFFIX):NULL;
    if(!suffix || strcmp(suffix,DB_SUFFIX) || strncmp(path,"/media/usb/sd",13))return 0;
    if(suffix-path<14 || suffix-path>18 || path[13]<'a' || path[13]>'z')return 0;
    for(const char *p=path+14;p<suffix;p++)if(*p<'0'||*p>'9')return 0;
    struct stat st;
    if(stat(path,&st) || !S_ISREG(st.st_mode))return 0;
    Volume v={.device=st.st_dev,.inode=st.st_ino};
    memcpy(v.root,path,suffix-path);
    FILE *mounts=fopen("/proc/self/mountinfo","r");
    if(!mounts)return 0;
    char line[1024],root[64];
    unsigned id;
    while(fgets(line,sizeof line,mounts)){
        if(sscanf(line,"%u %*s %*s %*s %63s",&id,root)==2 && !strcmp(root,v.root)){
            v.mount_id=id;
            break;
        }
    }
    fclose(mounts);
    *out=v;
    return v.mount_id!=0;
}
static int same_volume(const Volume *a,const Volume *b){
    return a->mount_id==b->mount_id && a->device==b->device &&
        a->inode==b->inode && !strcmp(a->root,b->root);
}
static int volume_present(const Volume *v){
    char path[128];
    snprintf(path,sizeof path,"%s%s",v->root,DB_SUFFIX);
    Volume current;
    return identify_volume(path,&current) && same_volume(v,&current);
}
// Volume suffixes identify mounts, not physical port numbers.
static atomic_int setup_failed;
typedef struct {Volume volume; int code;} Report;
static Report reports[2];
static const char *const reasons[]={
    "Ready","Empty library","Over 20,000 tracks","Rename existing Related Tracks playlist",
    "Reserved playlist ID 900001 in use","Cannot read library or create playlist"
};
static void report_volume(const Volume *v,int code){
    pthread_mutex_lock(&info_lock);
    Report *slot=NULL;
    for(int i=0;i<2;i++){
        if(!strcmp(reports[i].volume.root,v->root)){slot=&reports[i];break;}
        if(!slot && !reports[i].volume.mount_id)slot=&reports[i];
    }
    if(slot && (!same_volume(&slot->volume,v) || slot->code!=code)){
        *slot=(Report){*v,code>=0 && code<=5?code:5};
        atomic_fetch_add(&topology,1);
    }
    pthread_mutex_unlock(&info_lock);
}
static void prune_reports(void){
    for(int i=0;i<2;i++){
        pthread_mutex_lock(&info_lock);
        Report r=reports[i];
        pthread_mutex_unlock(&info_lock);
        // Active catalogues are already checked by prune_catalogs.
        if(!r.volume.mount_id || !r.code || volume_present(&r.volume))continue;
        pthread_mutex_lock(&info_lock);
        if(same_volume(&reports[i].volume,&r.volume) && reports[i].code==r.code){
            reports[i]=(Report){0};
            atomic_fetch_add(&topology,1);
        }
        pthread_mutex_unlock(&info_lock);
    }
}
static void draw_status(az_draw *draw,az_rect area,int h){
    Report copy[2];
    pthread_mutex_lock(&info_lock);
    memcpy(copy,reports,sizeof copy);
    pthread_mutex_unlock(&info_lock);
    for(int i=0;i<2;i++){
        char line[96];
        if(i==1 && atomic_load(&setup_failed))snprintf(line,sizeof line,"Library setup failed. Restart the AZ.");
        else if(copy[i].volume.mount_id)
            snprintf(line,sizeof line,"%s  /  %s",copy[i].volume.root+11,reasons[copy[i].code]);
        else if(!i && !copy[1].volume.mount_id)snprintf(line,sizeof line,"Open a Device Library Plus USB in SOURCE.");
        else continue;
        api->draw_text(draw,area.x+24,area.y+h*(7+i)+h/2,line,18,api->color(AZ_COL_TEXT));
    }
}
static void forget_catalog(Catalog *c){
    pthread_mutex_lock(&info_lock);
    for(int i=0;i<2;i++)
        if(same_volume(&reports[i].volume,&c->volume))reports[i]=(Report){0};
    pthread_mutex_unlock(&info_lock);
    free(c->pairs.data);
    free(c->songs);
    *c=(Catalog){0};
    atomic_fetch_add(&topology,1);
}
static void prune_catalogs(void){
    for(int i=0;i<2;i++){
        pthread_mutex_lock(&catalog_lock);
        Volume v=catalogs[i].volume;
        unsigned id=catalogs[i].generation;
        pthread_mutex_unlock(&catalog_lock);
        if(!id || volume_present(&v))continue;
        pthread_mutex_lock(&catalog_lock);
        if(id==catalogs[i].generation)forget_catalog(&catalogs[i]);
        pthread_mutex_unlock(&catalog_lock);
    }
}
static int catalog_row(void *ctx,int n,char **a,char **names){
    (void)names;
    Catalog *c=ctx;
    if(n!=6 || !a[0] || c->size>=LIMIT)return 1;
    char *end;
    unsigned long id=strtoul(a[0],&end,10);
    if(*end || !id || id>UINT32_MAX || (c->size && c->songs[c->size-1].id>=id))return 1;
    if(!(c->size%256)){
        Song *more=realloc(c->songs,(c->size+256)*sizeof(Song));
        if(!more)return 1;
        c->songs=more;
    }
    az_track row={.id=(unsigned)id,.title=a[1]?a[1]:"",
        .artist=a[2]?a[2]:"",.key=a[3]?a[3]:"",
        .bpm=a[4]?atof(a[4])/100:0,.len_s=a[5]?atoi(a[5]):0};
    Song *s=&c->songs[c->size++];
    *s=(Song){0};
    fill_song(s,&row);
    return 0;
}
// Called once during native library setup, while this connection belongs
// to the library thread. Never pass a SQLite handle to the worker.
static unsigned index_catalog(void *db){
    Volume v;
    if(!identify_volume(filename(db,"main"),&v))return 0;
    prune_catalogs();
    pthread_mutex_lock(&catalog_lock);
    for(int i=0;i<2;i++){
        if(same_volume(&catalogs[i].volume,&v)){
            unsigned id=catalogs[i].generation;
            pthread_mutex_unlock(&catalog_lock);
            return id;
        }
    }
    pthread_mutex_unlock(&catalog_lock);
    Catalog next={.volume=v};
    const char *sql="SELECT c.content_id,c.title,a.name,k.name,c.bpmx100,c.length "
        "FROM main.content c LEFT JOIN main.artist a ON a.artist_id=c.artist_id_artist "
        "LEFT JOIN main.key k ON k.key_id=c.key_id ORDER BY c.content_id";
    if(run(db,sql,catalog_row,&next,NULL) || !next.size || !volume_present(&v)){
        free(next.songs);

        return 0;
    }
    read_pairs(db,&next.pairs);
    pthread_mutex_lock(&catalog_lock);
    Catalog *slot=NULL;
    unsigned id=0;
    for(int i=0;i<2;i++){
        Catalog *c=&catalogs[i];
        if(same_volume(&c->volume,&v))id=c->generation;
        if(!slot && !c->generation)slot=c;
    }
    if(!id && slot){
        id=next.generation=++generation_counter;
        *slot=next;
        next.songs=NULL;
        next.pairs.data=NULL;
        atomic_fetch_add(&topology,1);
    }
    pthread_mutex_unlock(&catalog_lock);
    free(next.songs);
    free(next.pairs.data);
    return id;
}
static Song *lookup(Catalog *c,unsigned id){
    int lo=0,hi=c->size;
    while(lo<hi){
        int mid=(lo+hi)/2;
        if(c->songs[mid].id<id)lo=mid+1;else hi=mid;
    }
    return lo<c->size && c->songs[lo].id==id?c->songs+lo:NULL;
}
// deck_info carries no port. Require an unambiguous library identity.
static int resolve_deck(const az_deck_info *d){
    if(!d->content_id || !d->title[0])return -1;
    int found=-1;
    for(int i=0;i<2;i++){
        Song *s=lookup(&catalogs[i],d->content_id);
        if(!s || strncmp(s->title,d->title,sizeof d->title-1))continue;
        if(found>=0)return -1;
        found=i;
    }
    return found;
}
