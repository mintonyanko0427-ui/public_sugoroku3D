#include "title.h"
#include "drawing.h"
#include "render.h"
#include <stdio.h>
/* Each RGBA asset contains little-endian width/height followed by RGBA bytes.
 * The supplied PNG alpha is preserved; PNG/JPEG libraries are not needed at runtime. */
static SDL_Texture *load_image(SDL_Renderer *r,const char *name) {
    char path[4096];char *base=SDL_GetBasePath();
    snprintf(path,sizeof path,"%sassets/%s",base?base:"",name);SDL_free(base);
    SDL_RWops *file=SDL_RWFromFile(path,"rb");
    if(!file) {snprintf(path,sizeof path,"assets/%s",name);file=SDL_RWFromFile(path,"rb");}
    if(!file) return NULL;
    Uint32 w=SDL_ReadLE32(file),h=SDL_ReadLE32(file);
    if(w==0||h==0||w>4096||h>4096) {SDL_RWclose(file);return NULL;}
    SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,(int)w,(int)h,32,SDL_PIXELFORMAT_RGBA32);
    if(!surface) {SDL_RWclose(file);return NULL;}
    bool valid=true;
    for(Uint32 y=0;y<h;y++) {
        void *row=(Uint8 *)surface->pixels+y*surface->pitch;
        if(SDL_RWread(file,row,4,w)!=w) {valid=false;break;}
    }
    SDL_RWclose(file);
    SDL_Texture *texture=valid?SDL_CreateTextureFromSurface(r,surface):NULL;
    SDL_FreeSurface(surface);
    if(texture) SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
    return texture;
}
static void soften(SDL_Surface *surface) {
    const int w=surface->w,h=surface->h,radius=6;
    Uint8 *temp=SDL_malloc((size_t)w*h*4);
    if(!temp) return;
    Uint8 *pixels=surface->pixels;
    for(int y=0;y<h;y++) for(int x=0;x<w;x++) for(int c=0;c<4;c++) {
        unsigned sum=0;
        for(int k=-radius;k<=radius;k++) {
            int xx=x+k;if(xx<0)xx=0;if(xx>=w)xx=w-1;
            sum+=pixels[y*surface->pitch+xx*4+c];
        }
        temp[(y*w+x)*4+c]=(Uint8)(sum/(2*radius+1));
    }
    for(int y=0;y<h;y++) for(int x=0;x<w;x++) for(int c=0;c<4;c++) {
        unsigned sum=0;
        for(int k=-radius;k<=radius;k++) {
            int yy=y+k;if(yy<0)yy=0;if(yy>=h)yy=h-1;
            sum+=temp[(yy*w+x)*4+c];
        }
        pixels[y*surface->pitch+x*4+c]=(Uint8)(sum/(2*radius+1));
    }
    SDL_free(temp);
}
bool title_init(TitleScreen *t,SDL_Renderer *r) {
    *t=(TitleScreen){.volume={100,100},.unmute={100,100}};
    if(!drawing_init(r))return false;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1");
    t->background=load_image(r,"main_background.rgba");
    t->logo=load_image(r,"title_logo.rgba");
    t->button=load_image(r,"button1.rgba");
    t->room_button_green=load_image(r,"room_button_green.rgba");
    t->room_button_yellow=load_image(r,"room_button_yellow.rgba");
    t->text[0]=load_image(r,"start_label.rgba");
    t->text[1]=load_image(r,"settings_label.rgba");
    t->mode_text[0]=load_image(r,"board_label.rgba");
    t->mode_text[1]=load_image(r,"mini_label.rgba");
    if(!t->mode_text[0]||!t->mode_text[1]||!t->background||!t->logo||!t->button||!t->text[0]||!t->text[1]) {
        title_destroy(t);return false;
    }
    float scale=(float)WINDOW_WIDTH/2752;
    if(1536*scale>WINDOW_HEIGHT)scale=(float)WINDOW_HEIGHT/1536;
    int w=(int)(2752*scale),h=(int)(1536*scale);
    t->destination=(SDL_Rect){(WINDOW_WIDTH-w)/2,(WINDOW_HEIGHT-h)/2,w,h};
    /* Cache a full-resolution two-pass box blur of the title background layers. */
    t->mode_background=SDL_CreateTexture(r,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_TARGET,880,480);
    if(!t->mode_background) {title_destroy(t);return false;}
    SDL_Texture *previous=SDL_GetRenderTarget(r);
    int lw,lh;SDL_RenderGetLogicalSize(r,&lw,&lh);
    if(SDL_SetRenderTarget(r,t->mode_background)!=0) {title_destroy(t);return false;}
    SDL_RenderSetLogicalSize(r,880,480);
    color(r,0xffffff);SDL_RenderClear(r);
    SDL_RenderCopy(r,t->background,NULL,NULL);
    SDL_Surface *blur=SDL_CreateRGBSurfaceWithFormat(0,880,480,32,SDL_PIXELFORMAT_RGBA32);
    bool read_ok=blur && SDL_RenderReadPixels(r,NULL,SDL_PIXELFORMAT_RGBA32,blur->pixels,blur->pitch)==0;
    SDL_SetRenderTarget(r,previous);SDL_RenderSetLogicalSize(r,lw,lh);
    if(!read_ok) {SDL_FreeSurface(blur);title_destroy(t);return false;}
    soften(blur);
    SDL_DestroyTexture(t->mode_background);
    t->mode_background=SDL_CreateTextureFromSurface(r,blur);
    SDL_FreeSurface(blur);
    if(!t->mode_background) {title_destroy(t);return false;}
    return true;
}
static SDL_Rect layout(const TitleScreen *t,SDL_Rect b) {
    SDL_Rect d=t->destination;
    return (SDL_Rect){d.x+b.x*d.w/2752,d.y+b.y*d.h/1536,b.w*d.w/2752,b.h*d.h/1536};
}
static SDL_Rect button(const TitleScreen *t,int choice) {
    /* Button bounds in the 2752 x 1536 artwork. */
    SDL_Rect b=choice?(SDL_Rect){1010,1110,720,200}:(SDL_Rect){930,855,895,240};
    return layout(t,b);
}
enum { OPTION_FULLSCREEN, OPTION_BGM, OPTION_SE, OPTION_BACK, OPTION_COUNT };
enum { SLIDER_X=350, SLIDER_W=300, VOLUME_STEP=5 };

static SDL_Rect option_rect(int option){
    if(option==OPTION_BACK)return (SDL_Rect){308,355,264,52};
    return (SDL_Rect){112,95+option*83,656,69};
}

static void adjust_settings(TitleScreen *t,SDL_Window *window,InputState input,int vertical){
    if(input.back){t->settings=false;return;}
    t->fullscreen=(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)!=0;
    if(!(SDL_GetMouseState(NULL,NULL)&SDL_BUTTON_LMASK))t->dragging=false;
    bool activate=input.confirm;
    if(vertical){
        t->option=(t->option+vertical+OPTION_COUNT)%OPTION_COUNT;
        t->dragging=false;
    }
    if((input.mouse_moved || input.clicked) && !t->dragging){
        SDL_Point pointer={input.mouse_x,input.mouse_y};
        for(int i=0;i<OPTION_COUNT;i++){
            SDL_Rect area=option_rect(i);
            if(!SDL_PointInRect(&pointer,&area))continue;
            t->option=i;
            if(input.clicked){
                if(i==OPTION_BGM || i==OPTION_SE){
                    if(pointer.x>=SLIDER_X-15 && pointer.x<=SLIDER_X+SLIDER_W+15)
                        t->dragging=true;
                    else if(pointer.x>SLIDER_X+SLIDER_W)activate=true;
                }else activate=true;
            }
            break;
        }
    }
    int horizontal=vertical?0:input.right-input.left;
    Uint32 now=SDL_GetTicks();
    bool changed=horizontal!=t->adjust;
    bool repeat=horizontal && SDL_TICKS_PASSED(now,t->repeat_at);
    t->adjust=horizontal;
    if(t->option==OPTION_BACK){
        if(activate)t->settings=false;
    }else if(t->option==OPTION_FULLSCREEN){
        bool desired=activate?!t->fullscreen:horizontal>0;
        if((activate || (changed && horizontal)) && desired!=t->fullscreen){
            if(SDL_SetWindowFullscreen(window,desired?SDL_WINDOW_FULLSCREEN_DESKTOP:0)!=0)
                SDL_Log("Fullscreen: %s",SDL_GetError());
            t->fullscreen=(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)!=0;
        }
    }else{
        int channel=t->option-OPTION_BGM;
        int level=t->volume[channel];
        if(t->dragging && (input.clicked || input.mouse_moved)){
            int x=SDL_max(0,SDL_min(SLIDER_W,input.mouse_x-SLIDER_X));
            level=(x*100+SLIDER_W/2)/SLIDER_W;
        }else if(activate)level=level?0:t->unmute[channel];
        else if(horizontal && (changed || repeat)){
            level=SDL_max(0,SDL_min(100,level+horizontal*VOLUME_STEP));
            t->repeat_at=now+(changed?350:100);
        }
        t->volume[channel]=level;
        if(level)t->unmute[channel]=level;
    }
}

bool title_update(TitleScreen *t,SDL_Window *window,InputState input) {
    int vertical=(input.down&&!t->previous_down)-(input.up&&!t->previous_up);
    t->previous_up=input.up;
    t->previous_down=input.down;
    if(t->settings){
        adjust_settings(t,window,input,vertical);
        return false;
    }
    if(vertical)t->selection=1-t->selection;
    if(input.mouse_moved){SDL_Point p={input.mouse_x,input.mouse_y};for(int i=0;i<2;i++){SDL_Rect b=button(t,i);if(SDL_PointInRect(&p,&b))t->selection=i;}}
    bool activate=input.confirm;
    if(input.clicked) {
        activate=false;
        SDL_Point p={input.mouse_x,input.mouse_y};
        for(int i=0;i<2;i++) {
            SDL_Rect b=button(t,i);
            if(SDL_PointInRect(&p,&b)) {t->selection=i;activate=true;}
        }
    }
    if(activate) {
        if(t->selection==0) return true;
        t->settings=true;
        t->option=OPTION_FULLSCREEN;
        t->fullscreen=(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)!=0;
        t->adjust=0;
        t->dragging=false;
    }
    return false;
}

static void draw_settings(const TitleScreen *t,SDL_Renderer *r){
    static const char *const names[]={"全画面表示","BGM 音量","効果音の音量"};
    menu_header(r,"せってい",ink);
    const char *action="切り替え";
    for(int i=0;i<OPTION_COUNT;i++){
        SDL_Rect area=option_rect(i);
        int x=area.x,y=area.y,w=area.w,h=area.h,cy=y+h/2;
        bool active=i==t->option;
        panel(r,x,y+3,w,h,14,0xd0dcd1);
        panel(r,x,y,w,h,14,active?gold:0xcadace);
        panel(r,x+3,y+3,w-6,h-6,11,active?ink:white);
        unsigned text=active?white:ink;
        if(i==OPTION_BACK){
            label_centered(r,WINDOW_WIDTH/2,cy-11,"タイトルにもどる",3,text);
            if(active)action="決定";
            continue;
        }
        label(r,x+30,cy-11,names[i],3,text);
        if(i==OPTION_FULLSCREEN){
            label_centered(r,611,cy-11,t->fullscreen?"オン":"オフ",3,text);
            panel(r,670,cy-15,68,30,15,t->fullscreen?(active?gold:green):0x8aa19b);
            circle(r,t->fullscreen?723:685,cy,11,t->fullscreen&&active?ink:white);
        }else{
            int level=t->volume[i-OPTION_BGM];
            unsigned fill=active?gold:green;
            int progress=SLIDER_W*level/100;
            panel(r,SLIDER_X,cy-5,SLIDER_W,10,5,active?0x52766e:0xd8e4dc);
            panel(r,SLIDER_X,cy-5,progress,10,5,fill);
            circle(r,SLIDER_X+progress,cy,11,fill);
            circle(r,SLIDER_X+progress,cy,5,active?ink:white);
            char percent[16];snprintf(percent,sizeof percent,"%d%%",level);
            label_centered(r,704,cy-11,percent,3,text);
            if(active)action=level?"消音":"消音を解除";
        }
    }
    char hint[96];snprintf(hint,sizeof hint,"A / Enter  %s      B  もどる",action);
    menu_footer(r,"上下で選ぶ    左右で変更",hint);
}

void title_draw(const TitleScreen *t,SDL_Renderer *r) {
    if(t->settings){
        draw_settings(t,r);
        SDL_RenderPresent(r);
        return;
    }
    color(r,0xffffff);
    SDL_RenderClear(r);
    SDL_RenderCopy(r,t->background,NULL,&t->destination);
    /* Use source rectangles to omit transparent padding without modifying assets. */
    SDL_Rect logo_source={50,146,2257,810};
    SDL_Rect logo_dest=layout(t,(SDL_Rect){720,196,1380,495});
    SDL_RenderCopy(r,t->logo,&logo_source,&logo_dest);
    for(int i=0;i<2;i++) {
        SDL_Rect target=button(t,i);
        if(i==t->selection && !t->settings){target.x-=target.w/25;target.y-=target.h/25;target.w+=2*(target.w/25);target.h+=2*(target.h/25);}
        title_draw_menu_button(t,r,target);
        SDL_Rect text_dest=layout(t,i?(SDL_Rect){1200,1170,350,90}:(SDL_Rect){1150,930,450,110});
        SDL_RenderCopy(r,t->text[i],NULL,&text_dest);

    }
    SDL_RenderPresent(r);
}
void title_destroy(TitleScreen *t) {
    SDL_DestroyTexture(t->mode_background);t->mode_background=NULL;
    for(int i=0;i<2;i++) {SDL_DestroyTexture(t->mode_text[i]);t->mode_text[i]=NULL;}
    SDL_DestroyTexture(t->background);SDL_DestroyTexture(t->logo);
    SDL_DestroyTexture(t->button);
    SDL_DestroyTexture(t->room_button_green);
    SDL_DestroyTexture(t->room_button_yellow);
    t->room_button_green=t->room_button_yellow=NULL;
    for(int i=0;i<2;i++) SDL_DestroyTexture(t->text[i]);
    t->background=t->logo=t->button=NULL;
    t->text[0]=t->text[1]=NULL;
}

void title_draw_menu_background(const TitleScreen *t, SDL_Renderer *r) {
    color(r,0xabb2a6);
    SDL_RenderClear(r);
    SDL_RenderCopy(r,t->mode_background,NULL,NULL);
    SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r,0,0,0,84);
    SDL_RenderFillRect(r,NULL);
    SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_NONE);
}

void title_draw_menu_button(const TitleScreen *t, SDL_Renderer *r, SDL_Rect bounds) {
    const SDL_Rect source={255,516,2228,594};
    SDL_RenderCopy(r,t->button,&source,&bounds);
}

void title_draw_room_button(const TitleScreen *t, SDL_Renderer *r,
                            SDL_Rect bounds, bool selected) {
    SDL_Texture *texture=selected?t->room_button_yellow:t->room_button_green;
    if(texture)SDL_RenderCopy(r,texture,NULL,&bounds);
    else panel(r,bounds.x,bounds.y,bounds.w,bounds.h,16,selected?0xffe990:0xc1ecd0);
}

static SDL_Rect mode_button(int i) {return (SDL_Rect){260,205+i*112,360,96};}
void title_mode_input(MiniMenu *menu,InputState *input) {
    if(menu->screen!=MENU_MODE || (!input->clicked&&!input->mouse_moved)) return;
    SDL_Point p={input->mouse_x,input->mouse_y};
    for(int i=0;i<2;i++) {
        SDL_Rect b=mode_button(i);
        if(SDL_PointInRect(&p,&b)) {menu->selection=i;if(input->clicked)input->confirm=true;}
    }
}
void title_mode_draw(const TitleScreen *t,SDL_Renderer *r,const MiniMenu *menu) {
    title_draw_menu_background(t,r);
    bool waiting=menu->online && menu->player!=0;
    label_centered(r,440,140,waiting&&!menu->can_resume?"P1 が選択中です":"モードをえらぶ",5,0xffffff);
    for(int i=0;i<2;i++) {
        SDL_Rect b=mode_button(i);
        if(menu->selection==i && (!waiting || menu->can_resume)){b.x-=14;b.y-=4;b.w+=28;b.h+=8;}
        title_draw_menu_button(t,r,b);
        int width=i?188:152;
        SDL_Rect text={b.x+(b.w-width)/2,b.y+30,width,37};
        SDL_RenderCopy(r,t->mode_text[i],NULL,&text);

    }
    const char *hint="上下で選択     A / Enter  決定     B  戻る";
    if(menu->online) {
        player_badge(r,28,22,menu->player,false);
        if(!menu->connected)hint="ほかのプレイヤーをまっています";
        else if(waiting)hint=menu->can_resume?"A / Enter  すごろくに戻る":"P1 が決定すると全員で始まります";
    }
    label_centered(r,440,443,hint,2,0xffffff);
    SDL_RenderPresent(r);
}
