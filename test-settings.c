#include "related-tracks.c"
#include <assert.h>
int main(void){
    for(int i=0;i<ROWS;i++){
        assert(rows[i].default_choice==options.value[i]);
        assert(strspn(rows[i].key,"abcdefghijklmnopqrstuvwxyz0123456789-")==strlen(rows[i].key));
    }
    for(int i=0;i<4;i++){
        options.value[TEMPO]=i;
        assert(in_range(100,100+100*windows[i]));
        assert(!in_range(100,100+100*windows[i]+.01));
    }
    options.value[HARMONY]=0;
    assert(compatible(1,13) && !compatible(1,12));
    options.value[HARMONY]=2;
    assert(compatible(1,11) && !compatible(1,10));
    options.value[MODE]=FINISH;
    assert(direction_bonus(0,ROLE_FINISH)>direction_bonus(0,ROLE_PEAK));
    options.value[MODE]=MAINTAIN;
    assert(direction_bonus(ROLE_BUILD,ROLE_BUILD)>direction_bonus(ROLE_BUILD,ROLE_PEAK));
    Song ref={.key=1,.situation=ROLE_BUILD};
    Song low={.key=1,.bpm=97,.situation=ROLE_START};
    Song high={.key=1,.bpm=103,.situation=ROLE_PEAK};
    options.value[MODE]=BUILD;
    assert(quality(&ref,&high,1,100)>quality(&ref,&low,1,100));
    options.value[MODE]=WIND_DOWN;
    assert(quality(&ref,&high,1,100)<quality(&ref,&low,1,100));
    double cents;
    assert(tuned_key(8,126,126,&cents)==8 && cents==0);
    assert(tuned_key(8,126,127,&cents)==8 && fabs(cents+13.686)<.01);
    assert(tuned_key(3,126,130,&cents)==8 && cents>45 && cents<47);
    assert(tuned_key(20,130,126,&cents)==15 && cents<0);
    assert(tuned_key(0,130,126,&cents)==0);
    assert(tuned_key(7,0,126,&cents)==7 && cents==0);
    options.value[PITCH]=1;
    options.value[HARMONY]=1;
    options.value[TEMPO]=1;
    count=3;
    source=loaded[0]=1;
    library[0]=(Song){.id=1,.key=8,.bpm=126,.name="first"};
    library[1]=(Song){.id=2,.key=3,.bpm=130,.name="second"};
    library[2]=(Song){.id=3,.key=8,.bpm=130,.name="third"};
    assert(choose(8,129)==1 && picks[0].id==2);
    options.value[PITCH]=0;
    assert(choose(8,129)==1 && picks[0].id==3);
    library[0].genre=library[1].genre=4;
    library[2].genre=8;
    library[0].tags=library[0].components=library[0].situation=1;
    detect_metadata();
    assert(coverage.total==3 && coverage.genres==3 && coverage.tags==1);
    assert(coverage.components==1 && coverage.situations==1);
    assert(affinity(library,library+1)>affinity(library,library+2));
    library[0].tags=library[0].components=library[0].situation=0;
    detect_metadata();
    assert(!coverage.tags && !coverage.components && !coverage.situations);
    assert(coverage.genres==3);
    library[2].genre=0;
    assert(affinity(library,library+2)==.5);
    puts("Coverage and genre fallback passed");
    puts("Settings defaults, key rules, tempo boundaries and progression passed");
}
