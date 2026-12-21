// SPDX-License-Identifier: GPL-3.0-only
// Host-only integration of the single SQLite profile callback. The pairing
// side is a test double. No production USB or firmware functions run here.
#include <sqlite3.h>
#include <assert.h>
#include <string.h>
#include <stdatomic.h>
#include <stdio.h>
#include "overlay.h"
static int pairs,related;
static atomic_int setup_failed;
static void install_views(void *db){
    related++;
    assert(!sqlite3_exec(db,overlay_rows,NULL,NULL,NULL));
    assert(!sqlite3_exec(db,overlay_list,NULL,NULL,NULL));
}
static void pair(sqlite3_context *ctx,int n,sqlite3_value **args){
    (void)n;(void)args;
    pairs++;
    sqlite3 *db=sqlite3_context_db_handle(ctx);
    assert(!sqlite3_exec(db,"CREATE TEMP VIEW matching_fixture AS SELECT * FROM content",NULL,NULL,NULL));
}
static void *user(void *ctx){return sqlite3_user_data(ctx);}
static void *profile(void *db,void (*cb)(void *,const char *,unsigned long long),void *ctx){
    return sqlite3_profile(db,cb,ctx);
}
static int run(void *db,const char *sql,void *a,void *b,void *c){
    (void)a;(void)b;(void)c;
    return sqlite3_exec(db,sql,NULL,NULL,NULL);
}
typedef void (*Callback)(void*,int,void**);
static Callback related_cb;
static void invoke(sqlite3_context *ctx,int n,sqlite3_value **args){
    (void)args;
    related_cb(ctx,n,NULL);
}
static int create_fn(void *db,const char *name,int n,int enc,void *ctx,Callback cb,void *a,void *b){
    (void)a;(void)b;
    if(cb)related_cb=cb;
    return sqlite3_create_function(db,name,n,enc,ctx,cb?invoke:NULL,NULL,NULL);
}
#include "shared.h"
static void add_pair(sqlite3 *db){
    assert(!sqlite3_create_function(db,"az_pair_setup_v1",0,1,db,pair,NULL,NULL));
    profile(db,bridge_ready,db);
}
int main(void){
    bridge_db=user;
    assert(strstr(fixture,"main.content"));
    for(int i=0;i<3;i++){
        sqlite3 *db;
        pairs=related=0;
        assert(!sqlite3_open(":memory:",&db));
        assert(!sqlite3_exec(db,"CREATE TABLE content(content_id); CREATE TABLE playlist(playlist_id,sequenceNo,name,image_id,attribute,playlist_id_parent); CREATE TABLE playlist_content(playlist_id,content_id,sequenceNo);",NULL,NULL,NULL));
        if(i==1)add_pair(db);
        bridge_open(db,"az_related_setup_v1");
        if(i==2)add_pair(db);
        assert(!sqlite3_exec(db,"SELECT 1",NULL,NULL,NULL));
        assert(!related && !pairs);
        assert(!sqlite3_exec(db,"SELECT * FROM main.content; SELECT * FROM content; SELECT * FROM playlist",NULL,NULL,NULL));
        assert(related==1 && pairs==(i!=0) && !atomic_load(&setup_failed));
        assert(!sqlite3_close(db));
    }
    puts("SQLite setup passed alone and in both pairing callback orders");
}
