// SPDX-License-Identifier: GPL-3.0-only
// One profile callback per SQLite connection. Whichever mod loads last
// dispatches both private one-shot functions on that same connection.
static void *(*bridge_db)(void *);
static void bridge_install(void *ctx,int n,void **args){
    (void)n;(void)args;
    install_views(bridge_db(ctx));
}
static void bridge_ready(void *db,const char *sql,unsigned long long elapsed){
    (void)elapsed;
    if(!sql||strncasecmp(sql,"select",6)||
       (!strcasestr(sql,"from content")&&!strcasestr(sql,"from main.content")))return;
    profile(db,NULL,NULL);
    // Separate statements keep a missing or rejected overlay independent.
    run(db,"SELECT az_pair_setup_v1()",NULL,NULL,NULL);
    run(db,"SELECT az_related_setup_v1()",NULL,NULL,NULL);
    create_fn(db,"az_pair_setup_v1",0,1,NULL,NULL,NULL,NULL);
    create_fn(db,"az_related_setup_v1",0,1,NULL,NULL,NULL,NULL);
}
static void bridge_open(void *db,const char *name){
    if(!create_fn(db,name,0,1,db,bridge_install,NULL,NULL))
        profile(db,bridge_ready,db);
    else atomic_store(&setup_failed,1);
}
