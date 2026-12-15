static const SDL_Rect defense_arena_view={0,0,WINDOW_WIDTH,DEFENSE_FIELD_HEIGHT};
static int defense_viewer=-1;
static EnemyKind defense_enemy=ENEMY_KING;
static const unsigned defense_hud=0x302843;

void render_set_defense_viewer(int seat){defense_viewer=seat;}

const char *render_defense_title(DefenseKind kind){
    static const char *const titles[]={"はじけ！","ふせげ！","よけろ！"};
    return titles[kind];
}

void render_defense_ready(SDL_Renderer *r,DefenseKind kind,int players_mask,
                          int ready_mask,bool shared,int humans){
    static const char *const rules[DEFENSE_COUNT][4]={
        {"敵が後ろに下がって力をためます。","光った直後の突進をはじき返そう。",
         "Joy-Conを振る / Aボタン / Enter","光る前に押してもはじき返せません。"},
        {"攻撃が来る方向に矢印が光ります。","2.5秒以内に同じ方向へ振ろう。",
         "右Joy-Conのボタンを上に向けて持つ。","キーボードは矢印キーでガード。"},
        {"足元が赤くなった場所を覚えよう。","2.5秒後に赤い場所へ攻撃が落ちます。",
         "スティック / 矢印キーで移動。","他の人の赤い範囲からも離れよう。"}
    };
    menu_header(r,render_defense_title(kind),defense_hud);
    label(r,671,22,"防御ミニゲーム",3,0xffdf87);

    SDL_Rect preview={41,107,408,226};
    box(r,36,102,418,236,0xaf9dbc);
    SDL_Texture *atlas=drawing_gallery(r,false);
    SDL_Rect source={0,(MINI_PARRY+kind)*240,432,240};
    if(atlas)SDL_RenderCopy(r,atlas,&source,&preview);
    label(r,480,109,"あそびかた",4,0x54416f);
    label(r,480,158,"敵の攻撃を防ごう",2,ink);
    label(r,480,184,"攻撃に当たるとHPが減ります。",2,0x983f55);
    for(int i=0;i<4;i++)label(r,480,220+25*i,rules[kind][i],2,ink);

    box(r,36,354,808,52,0xfdfbff);
    static const char *const keys[MAX_PLAYERS]={"Enter","F","O","NUM ENTER"};
    int count=0,prepared=0;
    for(int i=0;i<MAX_PLAYERS;i++){
        count+=(players_mask>>i)&1;
        prepared+=(ready_mask>>i)&1;
    }
    int slot=0;
    for(int i=0;i<MAX_PLAYERS;i++){
        int bit=1<<i;
        if(!(players_mask&bit))continue;
        bool cpu=i>=humans,ready=cpu || (ready_mask&bit)!=0;
        if(cpu && !(ready_mask&bit))prepared++;
        int x=40+slot++*202;
        box(r,x,361,194,38,ready?0xdceee1:0xeae3f0);
        box(r,x,361,4,38,seat_color(i));
        char text[64];
        snprintf(text,sizeof text,cpu?"CPU%d  %s":"P%d  %s",i+1,ready?"準備完了":shared&&humans>1?keys[i]:"準備中");
        label(r,x+13,372,text,2,ink);
    }
    char text[64];
    snprintf(text,sizeof text,"準備完了 %d / %d",prepared,count);
    menu_footer(r,text,shared&&humans>1?"各プレイヤーの決定キーで準備完了":"A / Enter  準備完了");
}

static void defense_block(Vec3 center,Vec3 extent,unsigned top,unsigned side){
    float x=center.x, y=center.y, z=center.z, dx=extent.x, dy=extent.y, dz=extent.z;
    Vec3 a={x-dx,y+dy,z-dz},b={x+dx,y+dy,z-dz},c={x+dx,y+dy,z+dz},d={x-dx,y+dy,z+dz};
    Vec3 aa={x-dx,y-dy,z-dz},bb={x+dx,y-dy,z-dz},cc={x+dx,y-dy,z+dz},dd={x-dx,y-dy,z+dz};
    quad(a,b,c,d,top);
    quad(a,b,bb,aa,side);quad(b,c,cc,bb,side);
    quad(c,d,dd,cc,side);quad(d,a,aa,dd,side);
}

static void defense_platform(float half_x,float half_z){
    defense_block((Vec3){0,-.13f,0},(Vec3){half_x,.13f,half_z},0xe0dce6,0xaa9db5);
    for(int x=1;x<(int)half_x;x++){
        float left=(float)x;
        for(int side=-1;side<=1;side+=2){
            float at=side*left;
            quad((Vec3){at,.002f,-half_z},(Vec3){at+.018f,.002f,-half_z},
                 (Vec3){at+.018f,.002f,half_z},(Vec3){at,.002f,half_z},0xc9c2d2);
        }
    }
    for(int z=-(int)half_z+1;z<half_z;z++){
        float at=(float)z;
        quad((Vec3){-half_x,.003f,at},(Vec3){half_x,.003f,at},
             (Vec3){half_x,.003f,at+.018f},(Vec3){-half_x,.003f,at+.018f},0xc9c2d2);
    }
}

static void arena_pawn(JobKind job,int seat,Vec3 feet,ModelRotation turn,
                       float scale,float height,double clock,unsigned flash){
    TimberModel *model=job_model(job);
    int first,next;float blend;
    sample_pose(model,clock,&first,&next,&blend);
    disc((Vec3){feet.x,.018f,feet.z},scale*.5f,seat_color(seat));
    for(int i=0;i<model->vertices;i++){
        Vec3 v=interpolate_pose(model,first,next,blend,i);
        v=rotate_model((Vec3){v.x*scale,v.y*scale*height,v.z*scale},turn);
        model->scratch[i]=project((Vec3){v.x+feet.x,v.y+feet.y,v.z+feet.z});
    }
    draw_mesh(model,first,flash,seat);
}

static float defense_fraction(int now,int start,int end){
    return fminf(1,fmaxf(0,(float)(now-start)/(end-start)));
}

static void defense_enemy_model(Vec3 origin,float scale,float pitch,float yaw){
    TimberModel *model=&enemy_models[defense_enemy];
    if(!model->faces)return;
    ModelRotation turn=rotation(pitch,yaw);
    for(int i=0;i<model->vertices;i++){
        Vec3 v=rotate_model(model->poses[i],turn);
        model->scratch[i]=project((Vec3){origin.x+v.x*scale,origin.y+v.y*scale,origin.z+v.z*scale});
    }
    draw_mesh(model,0,0,-1);
}

static void defense_arrow(SDL_Renderer *r,int x,int y,int direction,unsigned rgb){
    int dx=(direction==DEFENSE_GUARD_RIGHT)-(direction==DEFENSE_GUARD_LEFT);
    int dy=(direction==DEFENSE_GUARD_DOWN)-(direction==DEFENSE_GUARD_UP);
    color(r,rgb);
    for(int i=-4;i<=4;i++)
        SDL_RenderDrawLine(r,x-dx*13+dy*i,y-dy*13+dx*i,x+dx*2+dy*i,y+dy*2+dx*i);
    for(int j=-3;j<=14;j++){
        int width=14-j;
        SDL_RenderDrawLine(r,x+j*dx-width*dy,y+j*dy-width*dx,
                           x+j*dx+width*dy,y+j*dy+width*dx);
    }
}

static void defense_star(SDL_Renderer *r,int x,int y,int radius,unsigned rgb){
    color(r,rgb);
    for(int i=0;i<radius;i++){
        int width=(int)(4.0f*(radius-i)/radius);
        SDL_RenderDrawLine(r,x-width,y+i,x+width,y+i);
        SDL_RenderDrawLine(r,x-width,y-i,x+width,y-i);
        SDL_RenderDrawLine(r,x+i,y-width,x+i,y+width);
        SDL_RenderDrawLine(r,x-i,y-width,x-i,y+width);
    }
}

static void draw_defense_shield(Vec3 center,unsigned shade){
    Vec3 points[6]={{-.61f,.42f,0},{0,.66f,0},{.61f,.42f,0},
                    {.42f,-.24f,0},{0,-.62f,0},{-.42f,-.24f,0}};
    for(int i=0;i<6;i++){
        Vec3 a=points[i],b=points[(i+1)%6];
        a.x+=center.x;a.y+=center.y;a.z=center.z;
        b.x+=center.x;b.y+=center.y;b.z=center.z;
        triangle(center,a,b,shade);
        Vec3 a2={center.x+(a.x-center.x)*.84f,center.y+(a.y-center.y)*.84f,center.z-.01f};
        Vec3 b2={center.x+(b.x-center.x)*.84f,center.y+(b.y-center.y)*.84f,center.z-.01f};
        quad(a,a2,b2,b,0xc3fff0);
    }
}

static void draw_duel_floor(void){
    const float edge=4.7f;
    for(int row=-1;row<14;row++){
        float z=(float)row;
        defense_block((Vec3){0,-.045f,z+.48f},(Vec3){edge,.045f,.488f},
                      row%2==0?0xbbafca:0xb5aac4,0x8d7f9a);
        for(int side=-1;side<=1;side+=2){
            defense_block((Vec3){side*edge,.045f,z+.48f},(Vec3){.05f,.045f,.49f},
                          0xb2a0c5,0x756683);
        }
    }
}

static SDL_Point draw_duel(const DefenseState *d,DefenseAttack attack,int seat){
    int bit=1<<seat;
    bool blocked=(d->defended_mask&bit)!=0;
    int elapsed=d->elapsed,start=defense_wave(d)*DEFENSE_WAVE_MS;
    float charge=defense_fraction(elapsed,start,attack.cue_ms);
    float rush=defense_fraction(elapsed,attack.cue_ms,attack.impact_ms);
    int recover_at=d->kind==DEFENSE_PARRY && !blocked?attack.settle_ms:attack.impact_ms;
    float recover=defense_fraction(elapsed,recover_at,attack.end_ms);
    float x=0,y=.08f,z=5.8f;
    float pitch=0,yaw=0;
    if(d->kind==DEFENSE_PARRY){
        z=5.8f+2.5f*charge-5.9f*rush*rush;
        z+=(5.8f-z)*recover;
        pitch=-.22f*charge+.62f*rush*(1-recover);
        if(blocked && elapsed>=attack.impact_ms){
            float recoil=sinf(3.14159f*recover*.80f);
            z+=2.9f*recoil;
            y+=.75f*recoil;
            pitch-=1.14f*recoil;
        }
    }else if(elapsed>=attack.cue_ms){
        float side=(float)((attack.direction==DEFENSE_GUARD_RIGHT)-(attack.direction==DEFENSE_GUARD_LEFT));
        float level=(float)((attack.direction==DEFENSE_GUARD_UP)-(attack.direction==DEFENSE_GUARD_DOWN));
        float strike=defense_fraction(elapsed,attack.impact_ms-325,attack.impact_ms);
        float anticipation=fminf(1,rush*6);
        x=side*2.9f*anticipation*(1-recover);
        y+=level*.72f*anticipation*(1-recover);
        z+=.8f*anticipation-4.1f*strike*(1-recover);
        yaw=-side*.29f;
        pitch=.34f*strike*(1-recover);
    }
    defense_first_person=true;
    defense_eye=(Vec3){0,1.20f,-1.6f};
    defense_sin=0;
    defense_cos=1;
    draw_duel_floor();
    disc((Vec3){x,.015f,z},.95f,0x887f9d);
    float scale=d->kind==DEFENSE_PARRY?1.62f:1.36f;
    defense_enemy_model((Vec3){x,y,z},scale,pitch,yaw);
    if(blocked && (d->kind==DEFENSE_GUARD || elapsed>=attack.impact_ms) && elapsed<attack.impact_ms+410){
        float offset=0,lift=0;
        if(d->kind==DEFENSE_GUARD){
            offset=(float)((attack.direction==DEFENSE_GUARD_RIGHT)-(attack.direction==DEFENSE_GUARD_LEFT))*.53f;
            lift=(float)((attack.direction==DEFENSE_GUARD_UP)-(attack.direction==DEFENSE_GUARD_DOWN))*.36f;
        }
        draw_defense_shield((Vec3){offset,.83f+lift,1.1f},0x589eac);
    }
    Vec3 focal=project((Vec3){x,y+scale*enemy_center_height[defense_enemy],z-.26f});
    return (SDL_Point){(int)(focal.x*WINDOW_WIDTH/frame_width),
                       (int)(focal.y*DEFENSE_FIELD_HEIGHT/frame_height)};
}

static Vec3 dodge_position(DefensePoint point,float height){
    return (Vec3){(point.x-500)*.009f,height,(500-point.y)*.009f};
}

static void dodge_disk(Vec3 center,float radius,unsigned shade){
    const float limit=4.56f;
    for(int i=0;i<24;i++){
        Vec3 a=disc_ring[i],b=disc_ring[i+1];
        a=(Vec3){fmaxf(-limit,fminf(limit,center.x+a.x*radius)),center.y,
                 fmaxf(-limit,fminf(limit,center.z+a.z*radius))};
        b=(Vec3){fmaxf(-limit,fminf(limit,center.x+b.x*radius)),center.y,
                 fmaxf(-limit,fminf(limit,center.z+b.z*radius))};
        triangle(center,a,b,shade);
    }
}

static void dodge_mark(Vec3 center,float radius,float warning,bool impact){
    unsigned red=impact?0xffbe55:(0x900000u | ((unsigned)(120-warning*88)<<8) | (unsigned)(134-warning*90));
    dodge_disk(center,radius,red);
    center.y+=.002f;
    dodge_disk(center,radius*.91f,impact?0xf07047:0x9f283b);
    center.y+=.002f;
    dodge_disk(center,radius*(.12f+warning*.73f),impact?0xffdb75:0xe84b56);
}

static void draw_dodge(const DefenseState *d,DefenseAttack attack,int count){
    defense_zoom=1180;
    defense_center_y=210;
    defense_platform(4.56f,4.56f);
    defense_enemy_model((Vec3){4.9f,.12f,3.4f},1.08f,0,-.22f);
    float warning=defense_fraction(d->elapsed,attack.cue_ms,attack.impact_ms);
    bool impact=d->elapsed>=attack.impact_ms && d->elapsed<attack.impact_ms+450;
    int until=attack.impact_ms-d->elapsed;
    const float radius=DEFENSE_DODGE_RADIUS*.009f;
    for(int i=0;i<count;i++){
        if(!(d->warning_mask&(1<<i)) || d->elapsed>=attack.impact_ms+450)continue;
        Vec3 center=dodge_position(d->warned[i],.015f+i*.013f);
        dodge_mark(center,radius,warning,impact);
        if(until>0 && until<620){
            float height=6.5f*until/620.0f;
            Vec3 projectile={center.x,height+.2f,center.z};
            defense_block(projectile,(Vec3){.22f,.31f,.22f},0xffbf74,0x9a4853);
            sphere((Vec3){center.x,height+.6f,center.z},.21f,0xe97d64);
        }else if(impact){
            float scale=1-defense_fraction(d->elapsed,attack.impact_ms,attack.impact_ms+450);
            for(int j=0;j<8;j++){
                Vec3 v=disc_ring[j*3];
                sphere((Vec3){center.x+v.x*radius*(1.10f-scale*.8f),
                    .23f+1.15f*scale,center.z+v.z*radius*(1.10f-scale*.8f)},.085f+scale*.07f,0xffbd5a);
            }
        }
    }
    for(int i=0;i<count;i++){
        if(!(d->active_mask&(1<<i)))continue;
        const DefensePawn *p=&d->pawns[i];
        int age=d->elapsed-p->hit_at;
        bool struck=p->hit_at>=0 && age<420;
        int dx=((p->flags&DEFENSE_RIGHT)!=0)-((p->flags&DEFENSE_LEFT)!=0);
        int dy=((p->flags&DEFENSE_UP)!=0)-((p->flags&DEFENSE_DOWN)!=0);
        float yaw=(dx || dy)?atan2f(-dx,-dy):3.14159265f;
        Vec3 feet=dodge_position((DefensePoint){p->x,p->y},struck?.16f*sinf(age/420.0f*3.14f):0);
        arena_pawn(render_jobs[i],i,feet,rotation(struck?.67f:0,yaw),.75f,1,d->elapsed*.001,0);
    }
}

static void draw_duel_cue(SDL_Renderer *r,const DefenseState *d,DefenseAttack attack,int seat,SDL_Point focal){
    bool blocked=(d->defended_mask&(1<<seat))!=0;
    int elapsed=d->elapsed;
    if(d->kind==DEFENSE_PARRY && elapsed>=attack.cue_ms && elapsed<attack.cue_ms+150){
        float fade=1-defense_fraction(elapsed,attack.cue_ms,attack.cue_ms+150);
        defense_star(r,focal.x,focal.y,32+(int)(46*fade),0xffe971);
        defense_star(r,focal.x,focal.y,14+(int)(20*fade),0xfffdf2);
    }
    if(d->kind==DEFENSE_GUARD && elapsed>=attack.cue_ms && elapsed<attack.impact_ms+450){
        int dx=(attack.direction==DEFENSE_GUARD_RIGHT)-(attack.direction==DEFENSE_GUARD_LEFT);
        int dy=(attack.direction==DEFENSE_GUARD_DOWN)-(attack.direction==DEFENSE_GUARD_UP);
        int cx=440+dx*244,cy=201+dy*128;
        unsigned tone=blocked?0x83e9c4:0xffde74;
        panel(r,cx-34,cy-34,68,68,16,tone);
        panel(r,cx-30,cy-30,60,60,13,0x332543);
        defense_arrow(r,cx,cy,attack.direction,tone);
    }
}

static float defense_hit_age(const DefenseState *d,int watched,Uint64 now){
    if(d->serial!=defense_hit.serial || d->seed!=defense_hit.seed ||
       d->elapsed<defense_hit.elapsed || watched!=defense_hit.watched){
        defense_hit.started=0;
        defense_hit.last_hit=-1;
    }
    defense_hit.serial=d->serial;
    defense_hit.seed=d->seed;
    defense_hit.elapsed=d->elapsed;
    defense_hit.watched=watched;
    int hit=-1;
    for(int i=0;i<MAX_PLAYERS;i++){
        const DefensePawn *p=&d->pawns[i];
        if((watched&(1<<i)) && p->hits>0 && p->hit_at>hit)hit=p->hit_at;
    }
    if(hit>defense_hit.last_hit){
        defense_hit.last_hit=hit;
        /* LAN snapshots may reach us a frame after impact. Present it once. */
        if(d->elapsed-hit<=HIT_FLASH_MS){
            defense_hit.started=now;
            defense_hit.pose=*d;
            defense_hit.pose.elapsed=hit;
        }else defense_hit.started=0;
    }
    return defense_hit.started?(float)(1000.0*(now-defense_hit.started)/SDL_GetPerformanceFrequency()):-1;
}

static const DefenseState *defense_hit_pose(const DefenseState *d,float age,DefenseState *blend){
    if(age<0 || age>=HIT_SHAKE_MS)return d;
    if(age<HIT_STOP_MS)return &defense_hit.pose;
    float mix=(age-HIT_STOP_MS)/(HIT_SHAKE_MS-HIT_STOP_MS);
    mix=mix*(2-mix);
    const DefenseState *hold=&defense_hit.pose;
    *blend=*d;
    blend->elapsed=hold->elapsed+(int)((d->elapsed-hold->elapsed)*mix);
    for(int i=0;i<MAX_PLAYERS;i++){
        blend->pawns[i].x=hold->pawns[i].x+(int)((d->pawns[i].x-hold->pawns[i].x)*mix);
        blend->pawns[i].y=hold->pawns[i].y+(int)((d->pawns[i].y-hold->pawns[i].y)*mix);
    }
    return blend;
}

void render_defense_field(SDL_Renderer *r,const DefenseState *d,int count,int viewer,int humans){
    if(!resize_frame(r))return;
    int seat=viewer>=0 && viewer<count?viewer:0;
    int watched=d->kind==DEFENSE_DODGE && viewer<0?(1<<humans)-1:1<<seat;
    float hit_age=defense_hit_age(d,watched,SDL_GetPerformanceCounter());
    HitVisual hit=hit_visual(hit_age);
    DefenseState blend;
    const DefenseState *pose=defense_hit_pose(d,hit_age,&blend);
    DefenseAttack attack=defense_attack(d,defense_wave(d));
    DefenseAttack pose_attack=defense_attack(pose,defense_wave(pose));
    SDL_Point focal={0};
    arena_height=defense_arena_view.h;
    defense_hit_view=hit;
    begin_software_frame(r);
    map_work_begin(0xffddd8e5u);
    if(d->kind==DEFENSE_DODGE)draw_dodge(pose,pose_attack,count);
    else focal=draw_duel(pose,pose_attack,seat);
    map_work_finish();
    copy_frame_to(r,&defense_arena_view);
    defense_first_person=false;
    defense_zoom=0;
    defense_hit_view=(HitVisual){0};
    if(d->kind!=DEFENSE_DODGE)
        draw_duel_cue(r,pose,pose_attack,seat,focal);
    if(hit_age>=0 && hit_age<230){
        box(r,0,0,WINDOW_WIDTH,4,0xec716d);
        box(r,0,4,4,defense_arena_view.h-4,0xec716d);
        box(r,WINDOW_WIDTH-4,4,4,defense_arena_view.h-4,0xec716d);
    }
    int y=DEFENSE_FIELD_HEIGHT;
    box(r,0,y,WINDOW_WIDTH,WINDOW_HEIGHT-y,defense_hud);
    float seconds=(d->duration-d->elapsed)*.001f;
    char text[24];
    snprintf(text,sizeof text,"%.1f",seconds);
    label(r,21,y+16,text,3,white);
    float time=1-defense_fraction(d->elapsed,attack.cue_ms,attack.impact_ms);
    panel(r,133,y+20,356,10,5,0x655875);
    if(d->elapsed>=attack.cue_ms)
        panel(r,133,y+20,(int)(356*time),10,5,0xffda74);
    for(int i=0;i<count;i++){
        int cx=567+i*83;
        bool active=(d->active_mask&(1<<i))!=0;
        panel(r,cx-24,y+10,69,28,7,i==seat?0x66547d:0x493e5d);
        circle(r,cx-10,y+24,5,active?seat_color(i):0x7e7787);
        snprintf(text,sizeof text,"%d / %d",d->pawns[i].hits,DEFENSE_WAVES);
        label_centered(r,cx+16,y+16,text,2,white);
    }
    draw_hit_flash(r,hit);
}
