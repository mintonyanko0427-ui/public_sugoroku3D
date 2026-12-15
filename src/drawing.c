#include "drawing.h"
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include "render.h"
void color(SDL_Renderer *renderer, unsigned rgb) {
    SDL_SetRenderDrawColor(renderer, rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255);
}
void box(SDL_Renderer *renderer, int x, int y, int w, int h, unsigned rgb) {
    SDL_Rect rect = {x, y, w, h};
    color(renderer, rgb);
    SDL_RenderFillRect(renderer, &rect);
}
void circle(SDL_Renderer *renderer, int x, int y, int r, unsigned rgb) {
    color(renderer, rgb);
    for (int dy = -r; dy <= r; dy++) {
        int dx = r;
        while (dx * dx + dy * dy > r * r)
            dx--;
        SDL_RenderDrawLine(renderer, x - dx, y + dy, x + dx, y + dy);
    }
}

/* One batched fill per rounded panel, including its two curved edges. */
void panel(SDL_Renderer *r,int x,int y,int w,int h,int radius,unsigned rgb){
    SDL_Rect spans[33];
    if(w<=0 || h<=0)return;
    int n=0;
    radius=SDL_max(0,SDL_min(radius,SDL_min(16,SDL_min(w,h)/2)));
    if(h>radius*2)spans[n++]=(SDL_Rect){x,y+radius,w,h-2*radius};
    for(int row=0;row<radius;row++){
        int dy=2*(radius-row)-1,dx=0;
        while((2*dx+1)*(2*dx+1)+dy*dy<=4*radius*radius)dx++;
        spans[n++]=(SDL_Rect){x+radius-dx,y+row,w-2*radius+2*dx,1};
        spans[n++]=(SDL_Rect){x+radius-dx,y+h-row-1,w-2*radius+2*dx,1};
    }
    color(r,rgb);
    SDL_RenderFillRects(r,spans,n);
}

void menu_header(SDL_Renderer *r,const char *title,unsigned theme){
    box(r,0,0,WINDOW_WIDTH,WINDOW_HEIGHT,0xeff4ec);
    box(r,0,0,WINDOW_WIDTH,64,theme);
    box(r,0,64,WINDOW_WIDTH,3,gold);
    /* Five pips echo the die in the supplied title artwork. */
    panel(r,26,14,36,36,8,0xffda76);
    for(int i=-1;i<=1;i+=2)for(int j=-1;j<=1;j+=2)
        circle(r,44+8*i,32+8*j,2,theme);
    circle(r,44,32,2,theme);
    label(r,78,15,title,5,white);
}

void menu_footer(SDL_Renderer *r,const char *left,const char *right){
    box(r,0,429,WINDOW_WIDTH,51,ink);
    label(r,28,447,left,2,0xd8e9de);
    label_centered(r,654,447,right,2,0xffdf8f);
}

void player_badge(SDL_Renderer *r,int x,int y,int seat,bool cpu){
    char id[16];snprintf(id,sizeof id,cpu?"CPU%d":"P%d",seat+1);
    panel(r,x,y,64,28,7,0xfcfdf8);
    panel(r,x+5,y+5,8,18,4,seat_color(seat));
    label_centered(r,x+37,y+7,id,2,ink);
}

void draw_countdown(SDL_Renderer *r,int seconds){
    const int x=WINDOW_WIDTH/2,y=WINDOW_HEIGHT/2;
    circle(r,x,y,65,0x161c30);
    circle(r,x,y,59,0xffd54f);
    circle(r,x,y,54,0x272942);
    char number[]={ (char)('0'+seconds), '\0' };
    label_centered(r,x,y-32,number,11,0xffe26c);
}

void draw_battle_cue(SDL_Renderer *r,const char *title){
    const int x=WINDOW_WIDTH/2,y=WINDOW_HEIGHT/2;
    panel(r,x-353,y-50,706,106,15,0x102c2a);
    panel(r,x-353,y-53,706,106,15,gold);
    panel(r,x-350,y-50,700,100,12,ink);
    for(int side=-1;side<=1;side+=2){
        circle(r,x+side*320,y,6,gold);
        circle(r,x+side*320,y,3,ink);
    }
    label_centered(r,x,y-32,title,10,white);
}

#include "japanese_text.h"
static SDL_Texture *text_image,*gallery[2],*player_frames[4];
void drawing_destroy(void) {
    SDL_DestroyTexture(text_image);text_image=NULL;
    for(int i=0;i<2;i++){SDL_DestroyTexture(gallery[i]);gallery[i]=NULL;}
    for(int i=0;i<4;i++){SDL_DestroyTexture(player_frames[i]);player_frames[i]=NULL;}
}

void drawing_player_frame(SDL_Renderer *r,int seat,SDL_Rect bounds) {
    static const char *const files[]={
        "player_frame_1.rgba","player_frame_2.rgba","player_frame_3.rgba","player_frame_4.rgba"
    };
    if(seat<0 || seat>=(int)SDL_arraysize(files) || bounds.w<1 || bounds.h<1)return;
    SDL_Texture **frame=&player_frames[seat];
    if(!*frame)*frame=drawing_load_image(r,files[seat]);
    int w,h;
    if(!*frame || SDL_QueryTexture(*frame,NULL,NULL,&w,&h)!=0){
        panel(r,bounds.x,bounds.y,bounds.w,bounds.h,8,seat_color(seat));
        panel(r,bounds.x+2,bounds.y+2,bounds.w-4,bounds.h-4,6,0x292d2b);
        return;
    }
    int source_corner=SDL_min(46,SDL_min(w,h)/2);
    int corner=SDL_min(10,SDL_min(bounds.w,bounds.h)/2);
    const int sx[]={0,source_corner,w-source_corner,w};
    const int sy[]={0,source_corner,h-source_corner,h};
    const int dx[]={bounds.x,bounds.x+corner,bounds.x+bounds.w-corner,bounds.x+bounds.w};
    const int dy[]={bounds.y,bounds.y+corner,bounds.y+bounds.h-corner,bounds.y+bounds.h};
    for(int y=0;y<3;y++)for(int x=0;x<3;x++){
        SDL_Rect src={sx[x],sy[y],sx[x+1]-sx[x],sy[y+1]-sy[y]};
        SDL_Rect dst={dx[x],dy[y],dx[x+1]-dx[x],dy[y+1]-dy[y]};
        if(dst.w && dst.h)SDL_RenderCopy(r,*frame,&src,&dst);
    }
}

SDL_Texture *drawing_gallery(SDL_Renderer *r,bool jobs) {
    if(!gallery[jobs])gallery[jobs]=drawing_load_image(r,jobs?"job_portraits.rgba":"minigame_previews.rgba");
    return gallery[jobs];
}
bool drawing_init(SDL_Renderer *r) {
    if(text_image)return true;
    char path[4096];char *base=SDL_GetBasePath();
    snprintf(path,sizeof path,"%sassets/japanese_text.rgba",base?base:"");SDL_free(base);
    SDL_RWops *f=SDL_RWFromFile(path,"rb");
    if(!f)f=SDL_RWFromFile("assets/japanese_text.rgba","rb");
    if(!f)return false;
    Uint32 w=SDL_ReadLE32(f),h=SDL_ReadLE32(f);
    if(w<1||h<1||w>4096||h>4096){SDL_RWclose(f);return false;}
    SDL_Surface *im=SDL_CreateRGBSurfaceWithFormat(0,(int)w,(int)h,32,SDL_PIXELFORMAT_RGBA32);
    if(!im){SDL_RWclose(f);return false;}
    bool ok=true;
    for(Uint32 y=0;y<h;y++)if(SDL_RWread(f,(Uint8*)im->pixels+y*im->pitch,4,w)!=w)ok=false;
    SDL_RWclose(f);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1");
    if(ok)text_image=SDL_CreateTextureFromSurface(r,im);
    SDL_FreeSurface(im);
    if(text_image)SDL_SetTextureBlendMode(text_image,SDL_BLENDMODE_BLEND);
    return text_image!=NULL;
}
/* Bucket by first UTF-8 byte and keep overlapping phrases longest first. */
static int phrase_heads[256],phrase_next[SDL_arraysize(phrases)];
static bool phrase_buckets_ready;

static void build_phrase_buckets(void) {
    for(int b=0;b<256;b++)phrase_heads[b]=-1;
    for(int i=(int)SDL_arraysize(phrases)-1;i>=0;i--){
        int *head=&phrase_heads[(unsigned char)phrases[i].text[0]];
        phrase_next[i]=*head;
        *head=i;
    }
    phrase_buckets_ready=true;
}

static int phrase_match(const char *text,size_t available) {
    for(int i=phrase_heads[(unsigned char)text[0]];i>=0;i=phrase_next[i]){
        if(phrases[i].length<=available && SDL_memcmp(text,phrases[i].text,phrases[i].length)==0)
            return i;
    }
    return -1;
}

bool drawing_text_supported(const char *text) {
    if(!phrase_buckets_ready)build_phrase_buckets();
    size_t size=SDL_strlen(text);
    for(size_t pos=0;pos<size;){
        if(text[pos]==' '){pos++;continue;}
        int match=phrase_match(text+pos,size-pos);
        if(match<0)return false;
        pos+=phrases[match].length;
    }
    return true;
}

static void draw_label(SDL_Renderer *r,int x,int y,const char *s,int scale,unsigned rgb,bool centered) {
    if(!drawing_init(r)){SDL_Log("もじがぞうをよみこめません: %s",SDL_GetError());return;}
    if(!phrase_buckets_ready)build_phrase_buckets();
    size_t length=SDL_strlen(s);
    int local_tokens[256];
    int *tokens=length<=SDL_arraysize(local_tokens)?local_tokens:malloc(length*sizeof *tokens);
    if(!tokens)return;
    float width=0;
    size_t count=0;
    for(size_t pos=0;pos<length;){
        unsigned char first=(unsigned char)s[pos];
        if(first==' '){width+=TEXT_SPACE_WIDTH;tokens[count++]=-1;pos++;continue;}
        int match=phrase_match(s+pos,length-pos);
        if(match<0){pos++;continue;}
        pos+=phrases[match].length;
        width+=phrases[match].rect.w;
        tokens[count++]=match;
    }
    float factor=(float)(scale*7)/96;
    int span=centered?2*SDL_min(x,WINDOW_WIDTH-x):WINDOW_WIDTH-12-x;
    if(width*factor>span && width>0)factor=span/width;
    if(centered)x-=(int)(width*factor/2);
    float cursor=(float)x;
    SDL_SetTextureColorMod(text_image,(Uint8)(rgb>>16),(Uint8)(rgb>>8),(Uint8)rgb);
    for(size_t i=0;i<count;i++){
        int index=tokens[i];
        if(index<0){cursor+=TEXT_SPACE_WIDTH*factor;continue;}
        SDL_Rect src=phrases[index].rect;
        SDL_Rect dst={(int)cursor,y,(int)(src.w*factor+0.5f),(int)(src.h*factor+0.5f)};
        SDL_RenderCopy(r,text_image,&src,&dst);
        cursor+=src.w*factor;
    }
    if(tokens!=local_tokens)free(tokens);
}

void label(SDL_Renderer *r,int x,int y,const char *text,int scale,unsigned rgb) {
    draw_label(r,x,y,text,scale,rgb,false);
}

SDL_Texture *drawing_load_image(SDL_Renderer *r,const char *name) {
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
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1");
    SDL_Texture *texture=valid?SDL_CreateTextureFromSurface(r,surface):NULL;
    SDL_FreeSurface(surface);
    if(texture) SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
    return texture;
}

void label_centered(SDL_Renderer *r,int cx,int y,const char *text,int scale,unsigned rgb){
    draw_label(r,cx,y,text,scale,rgb,true);
}
