static Vec3 combat_ring_point(Vec3 center,Vec3 circle,float radius){
    return (Vec3){center.x+circle.x*radius,center.y+.76f*circle.z*radius,
                  center.z+.65f*circle.z*radius};
}

static void combat_ring(Vec3 center,float radius,float width,unsigned color){
    for(int i=0;i<24;i++){
        Vec3 a=disc_ring[i],b=disc_ring[(i+1)%24];
        Vec3 p=combat_ring_point(center,a,radius+width);
        Vec3 q=combat_ring_point(center,b,radius+width);
        Vec3 s=combat_ring_point(center,b,radius-width);
        Vec3 t=combat_ring_point(center,a,radius-width);
        quad(p,q,s,t,color);
    }
}

static void combat_controller(const MiniRound *round,double clock){
    const AttackRound *attack=&round->attack;
    AttackDirection direction=ATTACK_NEUTRAL;
    float wave=0,stick=0;
    if(round->kind==MINI_ATTACK_PRESS){
        int index=attack->progress;
        if(index>=0 && index<attack->length && index<ATTACK_MAX_ARROWS && attack->finished_at<0){
            direction=attack->arrows[index];
            float phase=fmodf(round->elapsed,.80f)/.80f;
            stick=.66f*sinf(phase*3.14159265f);
        }
    }else if(round->elapsed>0 && round->kind==MINI_ATTACK_CUT){
        /* Raise the controller first, then swing through the ring overlap. */
        float t=fminf(1,fmaxf(0,(1.26f-combat_ring_scale(round->elapsed))/.36f));
        wave=cosf(t*3.14159265f);
    }else{
        float speed=round->kind==MINI_ATTACK_CHARGE?13.0f:5.4f;
        wave=sinf((float)clock*speed);
    }
    float dx=(direction==ATTACK_RIGHT)-(direction==ATTACK_LEFT);
    float dy=(direction==ATTACK_UP)-(direction==ATTACK_DOWN);
    ModelRotation body_turn=rotation(-.32f+.38f*wave,.30f);
    ModelRotation stick_turn=rotation(dy*stick,-dx*stick);
    float roll=.42f*wave, rc=cosf(roll),rs=sinf(roll);
    // Local origin of Stick_R in the supplied GLB, transformed to game axes.
    const Vec3 pivot={.015f,-.058f,-.066f};
    TimberModel *parts[]={&joycon_body,&joycon_stick};
    for(int part=0;part<2;part++){
        TimberModel *mesh=parts[part];
        for(int i=0;i<mesh->vertices;i++){
            Vec3 v=mesh->poses[i];
            if(part){
                v=rotate_model((Vec3){v.x-pivot.x,v.y-pivot.y,v.z-pivot.z},stick_turn);
                v=(Vec3){v.x+pivot.x,v.y+pivot.y,v.z+pivot.z};
            }
            v=rotate_model(v,body_turn);
            mesh->scratch[i]=project((Vec3){3.84f+.14f*dx*stick+1.86f*(rc*v.x-rs*v.y),
                                             1.86f+.14f*dy*stick+1.86f*(rs*v.x+rc*v.y),
                                             -.10f+1.72f*v.z});
        }
        draw_mesh(mesh,0,0,-1);
    }
}

void render_combat_field(SDL_Renderer *r,const MiniRound *round,EnemyKind enemy,int seat){
    if(!resize_frame(r))return;
    const AttackRound *attack=&round->attack;
    float effect=attack->finished_at<0?0:fmaxf(0,round->elapsed-attack->finished_at);
    float hit=attack->hit_at<0?2:fmaxf(0,round->elapsed-attack->hit_at);
    float impact=round->kind==MINI_ATTACK_CHARGE?
                 (attack->finished_at<0 || effect<.52f || !round->score?2:effect-.52f):hit;
    float recoil=impact<.4f?sinf(impact/.4f*3.14159265f):0;
    const float enemy_scale=1.59f;
    const Vec3 target={0,enemy_center_height[enemy]*enemy_scale,2.55f};
    const Vec3 front={target.x,target.y+.24f,target.z-1.03f};
    const Vec3 orb_start={-1.72f,1.18f,.15f};
    double clock=SDL_GetPerformanceCounter()/(double)SDL_GetPerformanceFrequency();
    begin_software_frame(r);
    map_work_begin(0xfff3f6f2u);
    arena_height=WINDOW_HEIGHT;
    defense_zoom=1380;
    defense_center_y=341;
    defense_platform(3.5f,3.65f);

    TimberModel *foe=&enemy_models[enemy];
    ModelRotation turn=rotation(-.34f*recoil,.10f+.25f*recoil);
    for(int i=0;i<foe->vertices;i++){
        Vec3 v=rotate_model(foe->poses[i],turn);
        foe->scratch[i]=project((Vec3){v.x*enemy_scale,v.y*enemy_scale+.12f*recoil,
                                      target.z+v.z*enemy_scale+.37f*recoil});
    }
    disc((Vec3){0,.017f,target.z},.97f,0x9f91b3);
    draw_mesh(foe,0,0,-1);

    float lunge=round->kind==MINI_ATTACK_CHARGE?0:.35f*recoil;
    arena_pawn(render_jobs[seat],seat,(Vec3){-2.28f+lunge,0,-.66f+lunge},
               rotation(-.20f*recoil,.65f),1.16f,1,clock,0);
    if(round->kind==MINI_ATTACK_CUT && attack->finished_at<0){
        Vec3 rings={0,target.y+1.5f*.65f,target.z-1.5f*.76f};
        combat_ring(rings,.76f,.027f,0x86601b);
        rings.z-=.016f;
        combat_ring(rings,.76f,.052f,0xffdc4c);
        rings.z-=.018f;
        combat_ring(rings,.76f*combat_ring_scale(round->elapsed),.031f,0x296e86);
    }else if(round->kind==MINI_ATTACK_CHARGE && (attack->finished_at<0 || effect<.52f)){
        float flight=effect/.52f;
        Vec3 p={orb_start.x*(1-flight),orb_start.y+(front.y-orb_start.y)*flight+.48f*sinf(flight*3.14159265f),
                orb_start.z+(front.z-orb_start.z)*flight};
        float radius=.105f+.78f*attack->progress/(attack->progress+7.0f);
        sphere(p,radius,0x26a7db);
        p.z-=radius*.82f;
        sphere(p,radius*.42f,0xc5f8ff);
    }
    if(impact<.62f){
        unsigned color=round->kind==MINI_ATTACK_CHARGE?0x48cafa:0xffc044;
        float strength=round->kind==MINI_ATTACK_CHARGE?.25f+round->score*.013f:1.0f;
        float radius=.15f+impact*strength*2;
        combat_ring(front,radius,.04f,color);
        if(round->kind==MINI_ATTACK_CHARGE){
            combat_ring(front,radius*.78f,.031f,0xb8eeff);
            if(impact<.16f)sphere(front,(.16f-impact)*strength*2.5f,0xf5ffff);
        }
        battle_sparks(front,impact/.62f,color);
        if(round->kind==MINI_ATTACK_CUT && impact<.22f){
            Vec3 a={-.95f,.48f,front.z-.05f},b={.75f,2.48f,front.z+.16f},c={.35f,1.69f,front.z-.17f};
            triangle(a,b,c,0xffefac);
        }
    }
    combat_controller(round,clock);
    defense_zoom=0;
    map_work_finish();
    copy_software_frame(r);
}
