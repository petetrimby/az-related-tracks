// SPDX-License-Identifier: GPL-3.0-only
// One immutable snapshot per library. Resolve against that library only.
typedef struct {unsigned a,b;} Pair;
typedef struct {Pair *data; unsigned size;} PairList;
static unsigned char matched[LIMIT];
static int pair_row(void *ctx,int n,char **values,char **names){
    (void)names;
    PairList *pairs=ctx;
    if(n!=2 || pairs->size>=65536)return 1;
    unsigned ids[2];
    for(int i=0;i<2;i++){
        char *s=values[i],*end;
        if(!s || *s<'0' || *s>'9')return 0;
        unsigned long id=strtoul(s,&end,10);
        if(*end || !id || id>UINT32_MAX)return 0;
        ids[i]=(unsigned)id;
    }
    if(ids[0]==ids[1])return 0;
    if(!(pairs->size%256)){
        Pair *more=realloc(pairs->data,(pairs->size+256)*sizeof(Pair));
        if(!more)return 1;
        pairs->data=more;
    }
    pairs->data[pairs->size++]=(Pair){ids[0],ids[1]};
    return 0;
}
static void read_pairs(void *db,PairList *pairs){
    // Intentionally unqualified. Matching Tracks can supply a connection-local
    // view including saved additions and removals over the rekordbox table.
    if(run(db,"SELECT content_id_1,content_id_2 FROM recommendedLike LIMIT 65537",
           pair_row,pairs,NULL)){
        free(pairs->data);
        *pairs=(PairList){0};
    }
}
static void mark_pairs(const PairList *pairs,unsigned master){
    memset(matched,0,sizeof matched);
    for(unsigned i=0;i<pairs->size;i++){
        Pair p=pairs->data[i];
        unsigned id=p.a==master?p.b:p.b==master?p.a:0;
        if(!id || id==master)continue;
        int lo=0,hi=count;
        while(lo<hi){
            int mid=lo+(hi-lo)/2;
            if(library[mid].id<id)lo=mid+1;else hi=mid;
        }
        if(lo<count && library[lo].id==id)matched[lo]=1;
    }
}
