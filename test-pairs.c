// SPDX-License-Identifier: GPL-3.0-only
#include "related-tracks.c"
#include <sqlite3.h>
#include <assert.h>
static int pair_query(void *db,const char *sql,Row cb,void *ctx,char **error){
    return sqlite3_exec(db,sql,cb,ctx,error);
}
static int contains(int n,unsigned id){
    for(int i=0;i<n;i++)if(picks[i].id==id)return 1;
    return 0;
}
int main(void){
    sqlite3 *db;
    assert(sqlite3_open(":memory:",&db)==0);
    run=pair_query;
    PairList pairs={0};
    read_pairs(db,&pairs);
    assert(!pairs.size);
    assert(!pair_query(db,"CREATE TABLE recommendedLike(content_id_1,content_id_2);"
        "INSERT INTO recommendedLike VALUES(105,246),(246,105),(246,3790),(246,5756),"
        "(246,99999),(246,246),(246,NULL),(246,107);"
        "CREATE TEMP VIEW recommendedLike AS SELECT * FROM main.recommendedLike WHERE content_id_2<>107;",NULL,NULL,NULL));
    read_pairs(db,&pairs);
    assert(pairs.size==5);
    assert(!sqlite3_close(db));
    count=40;
    for(int i=0;i<count;i++){
        Song *s=&library[i];
        s->id=i<37?100+i:i==37?246:i==38?3790:5756;
        s->bpm=i==5?170:128;
        s->key=i==39?0:8;
        snprintf(s->name,sizeof s->name,"track%u",s->id);
    }
    loaded[0]=source=246;
    mark_pairs(&pairs,source);
    assert(!matched[7]);
    for(int i=0;i<4;i++){
        options.value[SIZE]=i;
        int n=choose(8,128);
        assert(n==sizes[i] && picks[0].id==105 && picks[1].id==3790 && picks[2].id==5756);
        for(int j=0;j<n;j++)for(int k=0;k<j;k++)assert(picks[j].id!=picks[k].id);
        printf("%d saved + %d automatic = %d total\n",3,n-3,n);
    }
    loaded[1]=105;
    for(int i=0;i<5;i++)observe(1,3790);
    options.value[HISTORY]=1;
    int n=choose(8,128);
    assert(picks[0].id==5756 && !contains(n,105) && !contains(n,3790));
    assert(choose(0,128)==1);
    PairList empty={0};
    mark_pairs(&empty,source);
    assert(!choose(0,128));
    memset(matched,1,sizeof matched);
    options.value[SIZE]=0;
    assert(choose(8,128)==5);
    free(pairs.data);
    puts("Pair direction, overlap, removed and missing IDs, caps, play history and USB reset passed");
}
