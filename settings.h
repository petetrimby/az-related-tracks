#pragma once
enum { SIZE, TEMPO, HARMONY, KEYS, GENRE_WEIGHT, VOCALS, MODE, HISTORY, ARTISTS, PITCH, ROWS };
enum { AUTOMATIC, MAINTAIN, BUILD, WIND_DOWN, FINISH };
typedef struct { int value[ROWS]; } Settings;
static Settings options={{3,1,1,1,2,1,AUTOMATIC,1,1,0}};
static int handles[ROWS],enabled_row;
static const int sizes[]={5,10,15,20};
static const double windows[]={.02,.03,.05,.08};
static const double penalties[]={8,18,30};
static const char *const choices[ROWS][5]={
    {"5","10","15","20"},{"2%","3%","5%","8%"},
    {"Strict","Compatible","Adventurous"},{"Low","Medium","High"},
    {"Off","Relaxed","Balanced","Strict"},{"Off","On"},
    {"Automatic","Maintain","Build","Wind Down","Finish"},{"Off","On"},
    {"Low","Medium","High"},{"Original Key","Natural Pitch"}
};
#define SETTING(i,k,l,n,d,h) { .size=sizeof(az_row_v1),.key=k,.label=l,.parent="rt-options",.kind=AZ_ROW_CHOICE, \
    .choices=choices[i],.n_choices=n,.default_choice=d,.help=h }
static const az_row_v1 rows[ROWS]={
    SETTING(SIZE,"rt-count","Recommendations",4,3,"Maximum number of tracks in Related Tracks."),
    SETTING(TEMPO,"rt-bpm","BPM tolerance",4,1,"Allowed tempo difference above or below MASTER."),
    SETTING(HARMONY,"rt-keys","Harmonic matching",3,1,"Strict allows same and relative keys. Adventurous adds two Camelot steps."),
    SETTING(KEYS,"rt-variety","Key variety",3,1,"How strongly to favour different compatible keys."),
    SETTING(GENRE_WEIGHT,"rt-genre","Genre matching",4,2,"Weight shared Genre My Tags or the library genre."),
    SETTING(VOCALS,"rt-vocal","Avoid vocal clashes",2,1,"Skip vocal tracks when MASTER has a vocal tag."),
    SETTING(MODE,"rt-mode","Set progression",5,0,"Guide tempo and Situation preferences. Finish favours Finishers and Peak Time."),
    SETTING(HISTORY,"rt-played","Exclude played tracks",2,1,"Skip recordings played in this session. Loaded tracks are always excluded."),
    SETTING(ARTISTS,"rt-artist","Artist variety",3,1,"How strongly to discourage repeated artists."),
    SETTING(PITCH,"rt-pitch","Harmonic calculation",2,0,"Natural Pitch assumes Master Tempo is off on both decks. Original Key uses library keys.")
};
static Settings read_settings(const az_core_v1 *core){
    Settings result;
    for(int i=0;i<ROWS;i++){
        int v=core->row_value(handles[i]);
        result.value[i]=v>=0 && v<rows[i].n_choices?v:rows[i].default_choice;
    }
    return result;
}
