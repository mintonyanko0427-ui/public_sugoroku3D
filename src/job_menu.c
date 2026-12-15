#include "job_menu.h"
#include "drawing.h"
#include "game.h"
#include "render.h"
#include <math.h>
#include <stdio.h>

enum { PORTRAIT_Y=175, PORTRAIT_RADIUS=68 };
static const char *const job_names[JOB_COUNT]={"ゆうしゃ","とうぞく","たふねす","まほうつかい"};
static const SDL_Rect start_button={336,400,208,56};
static SDL_Texture *portrait_previews;

void job_menu_load_art(SDL_Renderer *renderer) {
    portrait_previews=drawing_load_image(renderer,"job_previews.rgba");
}

void job_menu_destroy_art(void) {
    SDL_DestroyTexture(portrait_previews);
    portrait_previews=NULL;
}

static int seat_center(int seat,int count) {
    return WINDOW_WIDTH/2+(2*seat+1-count)*91;
}

static SDL_Rect arrow_bounds(int center,int direction) {
    return (SDL_Rect){center+direction*81-10,PORTRAIT_Y-19,20,38};
}

static SDL_Rect name_bounds(int center) {
    return (SDL_Rect){center-75,289,150,31};
}

static void position_name_input(SDL_Rect field) {
    SDL_Window *window=SDL_GetKeyboardFocus();
    if(!window)return;
    int width,height;
    SDL_GetWindowSize(window,&width,&height);
    float scale=fminf(width/(float)WINDOW_WIDTH,height/(float)WINDOW_HEIGHT);
    SDL_Rect area={
        (int)((width-WINDOW_WIDTH*scale)*.5f+field.x*scale),
        (int)((height-WINDOW_HEIGHT*scale)*.5f+field.y*scale),
        (int)(field.w*scale),(int)(field.h*scale)
    };
    SDL_SetTextInputRect(&area);
}

static bool job_available(const GameState *game,int seat,JobKind job) {
    if((unsigned)job>=JOB_COUNT)return false;
    int owner=game_job_owner(game,job);
    return owner<0 || owner==seat;
}

static void cycle_job(JobMenu *menu,const GameState *game,int direction) {
    for(int step=1;step<=JOB_COUNT;step++){
        int candidate=((int)menu->choice+JOB_COUNT+direction*step)%JOB_COUNT;
        if(job_available(game,menu->seat,(JobKind)candidate)){
            menu->choice=(JobKind)candidate;
            menu->name_focus=false;
            menu->rejected=false;
            return;
        }
    }
}

static void erase_name_character(char *name) {
    size_t length=SDL_strlen(name);
    if(!length)return;
    do length--;
    while(length>0 && (((unsigned char)name[length]&0xc0)==0x80));
    name[length]=0;
}

static void edit_name(JobMenu *menu,InputState input,bool clicked_name) {
    if(input.erase){
        erase_name_character(menu->name);
        menu->name_error=false;
    }
    if(input.text[0]){
        char text[PLAYER_NAME_BYTES+sizeof input.text];
        char candidate[PLAYER_NAME_BYTES];
        SDL_strlcpy(text,menu->name,sizeof text);
        SDL_strlcat(text,input.text,sizeof text);
        game_copy_player_name(candidate,text);
        menu->name_error=!drawing_text_supported(candidate);
        if(!menu->name_error)SDL_strlcpy(menu->name,candidate,sizeof menu->name);
    }
    if((input.enter && !input.text[0]) || input.joycon_back || input.cancel ||
       (input.confirm && input.open_items) || (input.clicked && !clicked_name)){
        menu->editing_name=false;
        menu->name_focus=false;
        menu->name_error=false;
    }
}

JobMenuAction job_menu_input(JobMenu *menu,const GameState *game,InputState input,bool online) {
    int count=game->scene.selected_player_count;
    int center=seat_center(menu->seat,count);
    SDL_Point cursor={input.mouse_x,input.mouse_y};
    SDL_Rect name_field=name_bounds(center);
    bool clicked_name=input.clicked && SDL_PointInRect(&cursor,&name_field);
    if(menu->editing_name){
        edit_name(menu,input,clicked_name);
        return JOB_MENU_NONE;
    }
    if(game_jobs_ready(game)){
        bool start=input.confirm || (input.clicked && SDL_PointInRect(&cursor,&start_button));
        return start && (!online || menu->seat==0)?JOB_MENU_START:JOB_MENU_NONE;
    }
    if(menu->pending || game->players[menu->seat].job_id!=JOB_UNSET)return JOB_MENU_NONE;

    if(!job_available(game,menu->seat,menu->choice))menu->choice=game_suggest_job(game,menu->seat);
    if(input.down || input.up)menu->name_focus=input.down && !input.up;
    int direction=(int)input.right-(int)input.left;
    if(direction && !menu->held)cycle_job(menu,game,direction);
    menu->held=input.left || input.right;
    if(input.clicked){
        for(int dir=-1;dir<=1;dir+=2){
            SDL_Rect arrow=arrow_bounds(center,dir);
            if(SDL_PointInRect(&cursor,&arrow)){
                cycle_job(menu,game,dir);
                return JOB_MENU_NONE;
            }
        }
    }
    if(clicked_name || input.edit_name || (input.confirm && menu->name_focus)){
        menu->name_focus=true;
        menu->editing_name=true;
        menu->rejected=false;
        position_name_input(name_field);
        return JOB_MENU_NAME_EDIT;
    }
    SDL_Rect portrait={center-58,PORTRAIT_Y-58,116,116};
    bool clicked_portrait=input.clicked && SDL_PointInRect(&cursor,&portrait);
    return (input.confirm || clicked_portrait) && job_available(game,menu->seat,menu->choice)?
        JOB_MENU_CONFIRM:JOB_MENU_NONE;
}

static void draw_ring(SDL_Renderer *r,int x,int y,int radius,int width,unsigned rgb) {
    SDL_Rect spans[4*(PORTRAIT_RADIUS+4)+2];
    int count=0,inner=radius-width;
    for(int row=-radius;row<=radius;row++){
        int outer_x=(int)sqrtf((float)(radius*radius-row*row));
        if(row<=-inner || row>=inner){
            spans[count++]=(SDL_Rect){x-outer_x,y+row,2*outer_x+1,1};
        }else{
            int inner_x=(int)sqrtf((float)(inner*inner-row*row));
            spans[count++]=(SDL_Rect){x-outer_x,y+row,outer_x-inner_x,1};
            spans[count++]=(SDL_Rect){x+inner_x+1,y+row,outer_x-inner_x,1};
        }
    }
    color(r,rgb);
    SDL_RenderFillRects(r,spans,count);
}

static void draw_arrow(SDL_Renderer *r,int center,int direction,bool active) {
    SDL_Rect arrow=arrow_bounds(center,direction);
    int x=arrow.x+arrow.w/2,y=PORTRAIT_Y;
    circle(r,x,y,9,active?0x263b31:0x566257);
    color(r,active?white:0xe2e8de);
    for(int col=0;col<7;col++)
        SDL_RenderDrawLine(r,x-direction*3+direction*col,y-(6-col),
                           x-direction*3+direction*col,y+(6-col));
}

static void draw_job_name(SDL_Renderer *r,int seat,int center,JobKind job) {
    SDL_Rect strip={center-75,249,150,35};
    drawing_player_frame(r,seat,strip);
    label_centered(r,center,strip.y+7,job_names[job],3,white);
}

static void draw_seat(SDL_Renderer *r,const JobMenu *menu,const GameState *game,
                      int seat,int count,JobKind job,bool all_ready) {
    const Player *player=&game->players[seat];
    bool human=seat<game_human_count(game);
    bool ready=human?player->job_id!=JOB_UNSET:all_ready;
    bool mine=seat==menu->seat;
    bool choosing=mine && human && !ready;
    unsigned accent=seat_color(seat);
    int center=seat_center(seat,count);

    if(choosing)draw_ring(r,center,PORTRAIT_Y,PORTRAIT_RADIUS+4,2,white);
    circle(r,center,PORTRAIT_Y,PORTRAIT_RADIUS,accent);
    circle(r,center,PORTRAIT_Y,PORTRAIT_RADIUS-3,0xe4e9df);
    SDL_Texture *portraits=portrait_previews?portrait_previews:drawing_gallery(r,true);
    if(portraits && (unsigned)job<JOB_COUNT){
        SDL_Rect src={176*job,205*seat,176,205};
        SDL_Rect dst={center-54,PORTRAIT_Y-62,108,125};
        SDL_RenderCopy(r,portraits,&src,&dst);
    }
    if(human && !ready){
        draw_arrow(r,center,-1,choosing);
        draw_arrow(r,center,1,choosing);
    }
    if((unsigned)job<JOB_COUNT)draw_job_name(r,seat,center,job);

    char number[16];
    snprintf(number,sizeof number,human?"%dP":"CPU%d",seat+1);
    SDL_Rect name_field=name_bounds(center);
    bool highlighted=choosing && menu->name_focus;
    panel(r,name_field.x,name_field.y,name_field.w,name_field.h,6,
          highlighted?gold:choosing?accent:0x697568);
    panel(r,name_field.x+2,name_field.y+2,name_field.w-4,name_field.h-4,4,0x23372e);

    const char *name=choosing?menu->name:player->name;
    char field[PLAYER_NAME_BYTES+2];
    if(choosing && menu->editing_name){
        snprintf(field,sizeof field,"%s|",name);
    }else if(name[0]){
        SDL_strlcpy(field,name,sizeof field);
    }else{
        SDL_strlcpy(field,choosing?"名前を入力":human?number:"おまかせ",sizeof field);
    }
    label_centered(r,center,name_field.y+8,field,2,white);
    label_centered(r,center,326,number,4,white);
    if(mine){
        panel(r,center-41,351,82,18,5,0x263b31);
        label_centered(r,center,353,ready?"決定済み":menu->pending?"確認中":"あなたの番",2,ready?accent:gold);
    }else if(!human){
        label_centered(r,center,353,ready?"決定済み":"自動選択",2,white);
    }else{
        label_centered(r,center,353,ready?"決定済み":"選択中",2,white);
    }
}

static void preview_jobs(const GameState *game,const JobMenu *menu,JobKind jobs[MAX_PLAYERS]) {
    int count=game->scene.selected_player_count,humans=game_human_count(game);
    unsigned used=0;
    for(int i=0;i<count;i++){
        jobs[i]=i<humans?game->players[i].job_id:JOB_UNSET;
        if(jobs[i]!=JOB_UNSET)used|=1u<<jobs[i];
    }
    int seat=menu->seat;
    if(seat>=0 && seat<count && seat<humans && game->players[seat].job_id==JOB_UNSET &&
       job_available(game,seat,menu->choice)){
        jobs[seat]=menu->choice;
        used|=1u<<menu->choice;
    }
    for(int i=0;i<count;i++){
        if(jobs[i]!=JOB_UNSET)continue;
        int preferred=game_suggest_job(game,i);
        for(int offset=0;offset<JOB_COUNT;offset++){
            int choice=(preferred+JOB_COUNT+offset)%JOB_COUNT;
            if(used&(1u<<choice))continue;
            jobs[i]=(JobKind)choice;
            used|=1u<<choice;
            break;
        }
    }
}

void job_menu_draw(SDL_Renderer *r,const TitleScreen *title,const JobMenu *menu,
                   const GameState *game,bool online) {
    title_draw_menu_background(title,r);
    int count=game->scene.selected_player_count;
    int humans=game_human_count(game);
    bool all_ready=game_jobs_ready(game);
    bool can_start=all_ready && (!online || menu->seat==0);
    const char *hint="左右でキャラクターをえらぶ   A / Enter  決定";
    if(can_start)hint="全員の準備ができました";
    else if(all_ready)hint="1P がはじめるまで待っています";
    else if(menu->pending || game->players[menu->seat].job_id!=JOB_UNSET)
        hint="ほかのプレイヤーを待っています";
    else if(menu->editing_name)
        hint=menu->name_error?"名前はひらがな・カタカナ・英数字で入力":"名前は8文字まで   Enter  入力をおわる";
    else if(menu->rejected)hint="そのキャラクターは決定済みです";
    label_centered(r,440,26,"キャラクターをえらぶ",5,0x263b31);
    label_centered(r,440,24,"キャラクターをえらぶ",5,white);
    panel(r,196,70,488,28,8,0x263b31);
    label_centered(r,440,77,hint,2,menu->rejected?gold:white);

    JobKind jobs[MAX_PLAYERS]={0};
    preview_jobs(game,menu,jobs);
    for(int i=0;i<count;i++)draw_seat(r,menu,game,i,count,jobs[i],all_ready);
    int status_left=440-(count-1)*39/2;
    for(int i=0;i<count;i++){
        int x=status_left+i*39;
        unsigned accent=seat_color(i);
        bool ready=i>=humans?all_ready:game->players[i].job_id!=JOB_UNSET;
        circle(r,x,385,12,0x23372e);
        draw_ring(r,x,385,11,3,accent);
        if(ready)circle(r,x,385,8,accent);
    }
    if(!can_start)SDL_SetTextureColorMod(title->button,172,176,173);
    title_draw_menu_button(title,r,start_button);
    if(!can_start)SDL_SetTextureColorMod(title->button,255,255,255);
    label_centered(r,440,415,"はじめる",4,can_start?0x132820:0x475952);
    if(!menu->pending && game->players[menu->seat].job_id==JOB_UNSET){
        const char *help=menu->editing_name?"Enter   入力をおわる":"下 / N   名前を入力";
        panel(r,30,444,238,29,8,0x23372e);
        label_centered(r,149,452,help,2,white);
    }
    panel(r,747,444,103,29,8,0x23372e);
    label_centered(r,798,452,"B  戻る",2,white);
    SDL_RenderPresent(r);
}
