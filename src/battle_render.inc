static void battle_portrait(SDL_Renderer *r,const Player *p,int seat,SDL_Rect dst) {
    SDL_Texture *atlas=drawing_gallery(r,true);
    if(atlas){
        SDL_Rect src={176*seat_job(p,seat),205*seat,176,205};
        SDL_RenderCopy(r,atlas,&src,&dst);
    }
}

#include "defense_render.inc"

static void battle_log_text(char *text,size_t size,const BattleLog *log) {
    switch(log->kind){
    case BATTLE_LOG_START: snprintf(text,size,"敵があらわれた！");break;
    case BATTLE_LOG_ATTACK: snprintf(text,size,"P%d の攻撃！ 敵に %d ダメージ",log->seat+1,log->amount);break;
    case BATTLE_LOG_HIT: snprintf(text,size,"敵の攻撃！ P%d に %d ダメージ",log->seat+1,log->amount);break;
    case BATTLE_LOG_DOWN: snprintf(text,size,"P%d はたおれた",log->seat+1);break;
    case BATTLE_LOG_EVADE: snprintf(text,size,"P%d は攻撃を防いだ",log->seat+1);break;
    case BATTLE_LOG_MAGIC: snprintf(text,size,"P%d の魔法！ 敵に %d ダメージ",log->seat+1,log->amount);break;
    case BATTLE_LOG_COVER: snprintf(text,size,"P%d が P%d をかばった！",log->seat+1,log->amount+1);break;
    case BATTLE_LOG_WIN: snprintf(text,size,"勝利！");break;
    case BATTLE_LOG_LOSS: snprintf(text,size,"敵が残った");break;
    case BATTLE_LOG_EXP: snprintf(text,size,"全員が EXP +%d を獲得",log->amount);break;
    case BATTLE_LOG_COINS: snprintf(text,size,"全員がコイン +%d を獲得",log->amount);break;
    case BATTLE_LOG_COUNT: text[0]=0;break;
    }
}

static void battle_card(SDL_Renderer *r,const GameState *game,int seat,int x,int y,int width) {
    const BattleState *b=&game->battle;
    int count=game->scene.selected_player_count;
    bool enemy=seat==count;
    const Player *player=enemy?NULL:&game->players[seat];
    int hp=enemy?b->hp:player->hp;
    int max_hp=enemy?b->max_hp:player->max_hp;
    int attack=enemy?b->attack:player->attack;
    bool acting=enemy?b->phase==BATTLE_ENEMY:b->actor==seat;
    unsigned team=enemy?0xb54f5b:seat_color(seat);
    unsigned face=hp==0?0xe7e7e4:0xffffff;
    int height=84;
    panel(r,x,y,width,height,9,acting?green:0xbccbc0);
    panel(r,x+2,y+2,width-4,height-4,7,face);
    panel(r,x+4,y+7,4,height-14,2,team);
    if(enemy){
        circle(r,x+30,y+38,16,team);
        box(r,x+23,y+35,5,3,0xffffff);box(r,x+32,y+35,5,3,0xffffff);
    }else battle_portrait(r,player,seat,(SDL_Rect){x+9,y+12,43,51});

    char text[48];
    if(enemy)snprintf(text,sizeof text,"%s",b->boss?"魔王":"敵");
    else snprintf(text,sizeof text,seat<game_human_count(game)?"P%d LV %d":"CPU%d LV %d",seat+1,player->level);
    label(r,x+58,y+7,text,2,ink);
    snprintf(text,sizeof text,"HP %d/%d",hp,max_hp);label(r,x+58,y+25,text,2,ink);
    int bar=width-70;
    box(r,x+58,y+46,bar,5,0xdbe5de);
    box(r,x+58,y+46,max_hp>0?(int)((long long)bar*hp/max_hp):0,5,team);
    int stats_y=y+58;
    if(hp){
        snprintf(text,sizeof text,"ATK %d",attack);
        label(r,x+58,stats_y,text,2,ink);
    }else label(r,x+58,stats_y,"戦闘不能",2,0x8c3841);
}

static const char *const enemy_names[]={
    "スライム","しにがみ","アイアンゴーレム","やみの王","ブルーゴースト","ラストゴースト"
};

static float battle_lane(int seat,int count){
    return (seat-(count-1)*.5f)*2.70f;
}

static void battle_sparks(Vec3 center,float t,unsigned color){
    if(t<=0 || t>=1)return;
    for(int i=0;i<6;i++){
        Vec3 direction=disc_ring[4*i];
        float spread=.16f+.75f*t;
        sphere((Vec3){center.x+direction.x*spread,center.y+.3f*t,center.z+direction.z*spread},
               .11f*(1-t),color);
    }
}

static void draw_regular_battle(SDL_Renderer *r,const GameState *game){
    static int previous_sequence,previous_tile=-1;
    static Uint64 action_started;
    const BattleState *b=&game->battle;
    int count=game->scene.selected_player_count;
    int tile=game->map.vehicle_position;
    Uint64 now=SDL_GetPerformanceCounter();
    double frequency=(double)SDL_GetPerformanceFrequency();
    if(b->sequence!=previous_sequence || tile!=previous_tile || b->phase==BATTLE_INTRO){
        action_started=now;
        previous_sequence=b->sequence;
        previous_tile=tile;
    }
    int striker=-1,victim=-1,protected_seat=-1;
    bool magic=false;
    for(int i=b->log_count-1;i>=0;i--){
        BattleLog log=b->log[i];
        if(log.kind==BATTLE_LOG_HIT && log.amount>0){
            victim=log.seat;
            if(i>0 && b->log[i-1].kind==BATTLE_LOG_COVER)protected_seat=b->log[i-1].amount;
            break;
        }
        if(log.kind==BATTLE_LOG_ATTACK || log.kind==BATTLE_LOG_MAGIC){
            striker=log.seat;magic=log.kind==BATTLE_LOG_MAGIC;
            break;
        }
    }
    float elapsed=(float)(1000*(now-action_started)/frequency);
    float contact=victim>=0?.48f:.34f;
    float hit_age=victim>=0?elapsed-contact*BATTLE_ACTION_MS:-1;
    HitVisual hit=hit_visual(hit_age);
    float lag=0;
    if(hit_age>=0 && hit_age<HIT_STOP_MS)lag=hit_age;
    else if(hit_age>=HIT_STOP_MS && hit_age<HIT_SHAKE_MS)
        lag=HIT_STOP_MS*(HIT_SHAKE_MS-hit_age)/(HIT_SHAKE_MS-HIT_STOP_MS);
    float t=(elapsed-lag)/BATTLE_ACTION_MS;
    float pulse=t<1?sinf(3.14159265f*t):0;
    float impact=fminf(1,fmaxf(0,(t-contact)/(1-contact)));
    float recoil=sinf(3.14159265f*impact)*(1-impact);
    float guard_x=protected_seat>=0?battle_lane(protected_seat,count):0;
    float strike_x=striker>=0?battle_lane(striker,count):0;
    float victim_x=victim>=0?battle_lane(victim,count):0;
    float target_x=protected_seat>=0?guard_x:victim_x;
    double clock=now/frequency-lag*.001;
    if(resize_frame(r)){
        defense_hit_view=hit;
        begin_software_frame(r);
        map_work_begin(0xffe9ecf2u);
        arena_height=310;
        defense_zoom=1010;
        defense_center_y=220;
        defense_platform(6.6f,4.1f);
        for(int i=0;i<count;i++){
            float base=battle_lane(i,count);
            Vec3 feet={base,0,-1.8f};
            bool advances=i==striker && !magic;
            float pitch=advances?-.70f*pulse:i==striker?-.22f*pulse:i==victim?.75f*recoil:0;
            float target_z=advances?3.2f:0;
            float yaw=atan2f(base,4.7f)+3.14159265f;
            if(advances){feet.x=base*(1-.72f*pulse);feet.z+=target_z*pulse;feet.y=.22f*pulse;}
            if(i==victim){
                feet.x+=(target_x-base)*pulse;
                feet.z+=protected_seat>=0?.95f*pulse:-.7f*recoil;
            }
            if(!game->players[i].hp && (i!=victim || t>.70f))pitch=1.35f;
            unsigned flash=i==victim && recoil>.28f?0xf99c91:0;
            arena_pawn(seat_job(&game->players[i],i),i,feet,rotation(pitch,yaw),1.0f,1,clock,flash);
        }
        TimberModel *enemy=&enemy_models[b->enemy];
        if(enemy->faces){
            float thrust=victim>=0?pulse:0;
            float defeat=b->phase==BATTLE_WON?fminf(1,fmaxf(0,(t-.48f)*.78f)):0;
            Vec3 origin={target_x*.82f*thrust+(strike_x>0?-.54f:.54f)*recoil*(striker>=0),
                         .39f*thrust+.34f*recoil*(striker>=0)-defeat*.35f,
                         2.75f-3.3f*thrust+(striker>=0?.65f*recoil:0)};
            float pitch=.66f*thrust-(striker>=0?.68f*recoil:0)-defeat*1.38f;
            float yaw=.12f-atan2f(target_x,4.7f)*thrust;
            ModelRotation turn=rotation(pitch,yaw);
            disc((Vec3){origin.x,.017f,origin.z},.78f,0xb6a9c2);
            for(int i=0;i<enemy->vertices;i++){
                Vec3 v=rotate_model(enemy->poses[i],turn);
                enemy->scratch[i]=project((Vec3){origin.x+v.x*1.26f,origin.y+v.y*1.26f,origin.z+v.z*1.26f});
            }
            draw_mesh(enemy,0,0,-1);
        }
        if(striker>=0){
            if(magic && t<.46f){
                float flight=fminf(1,fmaxf(0,(t-.12f)/.34f));
                sphere((Vec3){strike_x*(1-flight),1.2f+.42f*pulse,-1.28f+4.02f*flight},
                       .24f+.1f*pulse,0x62b7ff);
            }
            if(!magic && t>.30f && t<.59f){
                float sweep=(t-.30f)/.29f;
                float x=strike_x*.22f-.64f+1.28f*sweep;
                Vec3 tip={x,.92f+.76f*sweep,2.17f};
                Vec3 edge={x+.70f,tip.y+.22f,2.42f};
                Vec3 tail={x-.46f,tip.y+.36f,1.77f};
                triangle(tip,edge,tail,0xffdc9c);
                triangle(tip,tail,edge,0xffdc9c);
            }
            battle_sparks((Vec3){0,1.08f,2.6f},impact,magic?0x76cfff:0xffd07a);
        }
        if(victim>=0){
            if(protected_seat>=0 && pulse>.32f){
                float x=victim_x+(guard_x-victim_x)*pulse,z=-1.6f+.95f*pulse;
                defense_block((Vec3){x,1.03f,z+.6f},(Vec3){.42f,.57f,.045f},0xa2e8f1,0x60afcb);
            }
            battle_sparks((Vec3){target_x,1,-1.45f},impact,protected_seat>=0?0x9fedff:0xff9c71);
        }
        defense_zoom=0;
        defense_hit_view=(HitVisual){0};
        map_work_finish();
        copy_frame_to(r,&(SDL_Rect){0,0,WINDOW_WIDTH,arena_height});
    }
    box(r,0,0,WINDOW_WIDTH,40,0x173e38);
    label(r,24,10,enemy_names[b->enemy],3,0xffffff);
    const char *state=b->phase==BATTLE_WON?"勝利":b->phase==BATTLE_LOST?
        (b->boss?"敗北":"討伐失敗  報酬は半分"):b->boss?"魔王戦":
        map_landing_type(tile)==TILE_GATEKEEPER?"門番戦":"戦闘開始";
    label_centered(r,WINDOW_WIDTH/2,10,state,3,gold);
    label(r,632,13,"敵 HP",2,white);
    panel(r,695,14,155,12,6,0x48645c);
    if(b->max_hp>0)panel(r,695,14,(int)(155LL*b->hp/b->max_hp),12,6,0xff8978);
    box(r,0,310,WINDOW_WIDTH,WINDOW_HEIGHT-310,0xe5ede5);
    int width=844/(count+1);
    for(int i=0;i<=count;i++)battle_card(r,game,i,18+i*width,310,width-6);
    panel(r,18,401,844,72,8,ink);
    label(r,32,429,"戦闘ログ",2,gold);
    box(r,112,411,1,52,0x547167);
    char text[128];
    for(int i=0;i<b->log_count;i++){
        battle_log_text(text,sizeof text,&b->log[i]);
        int x=130+i/3*358,y=410+20*(i%3);
        bool latest=i==b->log_count-1;
        circle(r,x,y+7,2,latest?gold:0x83aa9b);
        label(r,x+12,y,text,2,latest?white:0xd7e4d9);
    }
    draw_hit_flash(r,hit);
}

static void draw_battle(SDL_Renderer *r,const GameState *game) {
    const BattleState *b=&game->battle;
    int count=game->scene.selected_player_count;
    if(battle_defending(b) || battle_preparing_defense(b)){
        defense_enemy=b->enemy;
        render_defense_field(r,&b->defense,count,defense_viewer,game_human_count(game));
        if(battle_preparing_defense(b))draw_battle_cue(r,render_defense_title(b->defense.kind));
        defense_enemy=ENEMY_KING;
        return;
    }
    draw_regular_battle(r,game);
}
