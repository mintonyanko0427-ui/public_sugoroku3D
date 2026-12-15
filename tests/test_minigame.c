#define SDL_MAIN_HANDLED
#include "mini_render.h"
#include "battle.h"
#include "defense.h"
#include "game.h"
#include "npc.h"
#include "drawing.h"
#include "render.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void save(SDL_Renderer *r, const char *name) {
    if (!getenv("MINIGAME_SCREENSHOTS"))
        return;
    SDL_Surface *surface =
        SDL_CreateRGBSurfaceWithFormat(0, 880, 480, 32, SDL_PIXELFORMAT_ARGB8888);
    assert(surface);
    assert(SDL_RenderReadPixels(r, NULL, surface->format->format, surface->pixels,
                                surface->pitch) == 0);
    assert(SDL_SaveBMP(surface, name) == 0);
    SDL_FreeSurface(surface);
}

static Uint32 defense_hud_pixel(SDL_Renderer *r) {
    Uint32 pixel=0;
    SDL_Rect at={2,WINDOW_HEIGHT-2,1,1};
    assert(SDL_RenderReadPixels(r,&at,SDL_PIXELFORMAT_ARGB8888,&pixel,sizeof pixel)==0);
    return pixel&0xffffffu;
}

static void test_defense_hit_flash(SDL_Renderer *r) {
    DefenseState state;
    defense_start(&state,DEFENSE_GUARD,21,3,2,0);
    DefenseAttack attack=defense_attack(&state,0);
    defense_input(&state,0,attack.direction,attack.cue_ms);
    defense_update(&state,attack.settle_ms);
    assert(!state.pawns[0].hits && state.pawns[1].hits==1);
    render_defense_field(r,&state,2,0,2);
    Uint32 no_flash=defense_hud_pixel(r);
    assert(no_flash==0x302843);
    render_defense_field(r,&state,2,1,2);
    Uint32 flashed=defense_hud_pixel(r);
    assert((flashed&255)>(no_flash&255)+100);
    save(r,"enemy-hit-flash.bmp");
    SDL_Delay(275);
    render_defense_field(r,&state,2,1,2);
    assert(defense_hud_pixel(r)==no_flash);
}

static void test_arrows(void) {
    ArrowField field;
    InputState idle[MAX_PLAYERS]={0};
    arrow_field_start(&field,4,123);
    field.drops[0]=(ArrowDrop){.x=field.players[0].x,.z=field.players[0].z,
                               .height=.75f,.speed=3,.id=1};
    arrow_field_update(&field,idle,.02f);
    assert(field.players[0].out && !field.done && arrow_field_survivors(&field)==3);
    assert(field.players[0].knock_age==0);
    idle[0].right=true;
    float hit_x=field.players[0].x;
    arrow_field_update(&field,idle,.2f);
    assert(field.players[0].knock_age>0 && field.players[0].x==hit_x);
    field.elapsed=ARROW_DURATION-.01f;
    for(int i=0;i<4 && !field.done;i++)arrow_field_update(&field,idle,.25f);
    assert(field.done && field.elapsed==ARROW_DURATION);
    for(int i=1;i<4;i++)assert(field.players[i].score==ARROW_DURATION*ARROW_SCORE_HZ);
    assert(field.players[0].score<field.players[1].score);

    arrow_field_start(&field,1,123);
    field.drops[0]=(ArrowDrop){.x=field.players[0].x,.z=field.players[0].z,
                               .height=.75f,.speed=3,.id=1};
    idle[0].right=false;
    arrow_field_update(&field,idle,.02f);
    assert(field.players[0].out && !field.done);
    for(int i=0;i<4;i++)arrow_field_update(&field,idle,.25f);
    assert(field.done && field.players[0].knock_age>=ARROW_FLIGHT_OUT);

    arrow_field_start(&field,1,123);
    arrow_field_update(&field,idle,.25f);
    assert(field.spawned==0);
    for(int i=0;i<3;i++)arrow_field_update(&field,idle,.25f);
    int early=field.spawned;
    assert(early==8);
    field.elapsed=ARROW_DURATION-2.5f;
    field.next_wave=field.elapsed;
    arrow_field_update(&field,idle,.02f);
    assert(field.spawned-early>=12 && !field.players[0].out);
}

static void test_npc_dodges(void){
    ArrowField field;
    arrow_field_start(&field,1,42);
    field.players[0].z=0;
    field.drops[0]=(ArrowDrop){.id=1,.height=2.5f,.speed=5};
    for(int i=0;i<26;i++){
        InputState input[MAX_PLAYERS]={npc_arrows(&field,0)};
        arrow_field_update(&field,input,.02f);
    }
    assert(!field.players[0].out && !field.drops[0].id);

    DefenseState d;
    defense_start(&d,DEFENSE_DODGE,1,1,1,0);
    for(unsigned ms=0;ms<=(unsigned)d.duration;ms+=20){
        defense_input(&d,0,npc_defense(&d,0,ms),ms);
        defense_update(&d,ms);
    }
    assert(!d.pawns[0].hits);
}

static void test_solo_with_cpus(void){
    /* One confirm at the instructions is sufficient for all three CPU seats. */
    for(int game=0;game<MINI_COUNT;game++){
        MiniMenu menu;
        mini_menu_init(&menu,MAX_PLAYERS);
        menu.human_players=1;
        menu.screen=MENU_GAMES;
        menu.selection=game;
        mini_menu_update(&menu,(InputState){.confirm=true},0,0);
        assert(menu.screen==MENU_READY);
        mini_menu_update(&menu,(InputState){.confirm=true},1,0);
        for(unsigned t=21;menu.screen!=MENU_RESULT && t<95000;t+=20)
            mini_menu_update(&menu,(InputState){0},t,.02f);
        assert(menu.screen==MENU_RESULT);
        int total=0;
        for(int seat=1;seat<MAX_PLAYERS;seat++){
            total+=menu.scores[seat];
            if(mini_is_attack((MiniKind)game) || game==MINI_TREE || game==MINI_ROPE)
                assert(menu.scores[seat]>0);
        }
        if(mini_is_defense((MiniKind)game)){
            assert(total<(MAX_PLAYERS-1)*DEFENSE_BOSS_ATTACK);
        }else assert(total>0);
    }
}

static void test_practice(void){
    MiniMenu menu;
    mini_menu_init(&menu,4);
    menu.human_players=1;
    menu.screen=MENU_READY;
    minigame_start(&menu.round,MINI_TREE);
    mini_menu_update(&menu,(InputState){.prepare_dice=true},100,.02f);
    assert(menu.screen==MENU_READY && menu.timber.count==1 && menu.timber.players[0].busy);
    mini_menu_update(&menu,(InputState){.confirm=true},120,.02f);
    assert(menu.screen==MENU_PLAY && menu.timber.count==4 && !menu.timber.players[0].busy);
    menu.screen=MENU_READY;
    minigame_start(&menu.round,MINI_ROPE);
    mini_menu_update(&menu,(InputState){.down=true},200,.1f);
    assert(menu.rope.count==1 && menu.rope.players[0].z<2.4f);
    menu.rope.players[0].z=rope_point(&menu.rope,.5f).z+.5f;
    mini_menu_update(&menu,(InputState){.prepare_dice=true},220,.02f);
    assert(menu.screen==MENU_READY && menu.rope.selected);
    mini_menu_update(&menu,(InputState){.confirm=true},240,.02f);
    assert(menu.screen==MENU_PLAY && menu.rope.count==4 && !menu.rope.selected);
}

int main(void) {
    test_practice();
    test_npc_dodges();
    test_solo_with_cpus();
    test_arrows();
    InputState idle = {0}, confirm = {.confirm = true};
    MiniMenu menu;
    mini_menu_init(&menu, 4);
    mini_menu_update(&menu, (InputState){.down = true}, 100, .01f);
    mini_menu_update(&menu, confirm, 101, .01f);
    assert(menu.screen == MENU_GAMES);
    assert(MINI_STANDARD_COUNT==4 && MINI_COUNT==10);
    for(int i=0;i<MINI_COUNT;i++){
        int slot=i+(i>=MINI_ATTACK_CUT);
        assert(mini_gallery_pick(&menu,100+196*(slot%4),140+115*(slot/4)));
        assert(menu.selection==i);
    }
    assert(!mini_gallery_pick(&menu,100,440));
    assert(mini_gallery_pick(&menu,710,161) && menu.selection==MINI_ARROWS);
    mini_menu_update(&menu,(InputState){.left=true},102,0);
    assert(menu.selection==MINI_ROPE);
    menu.selection=MINI_TREE; /* All players swing simultaneously. */
    mini_menu_update(&menu, confirm, 102, .01f);
    assert(menu.screen == MENU_READY);
    mini_menu_update(&menu,confirm,103,.01f);
    assert(menu.screen==MENU_PLAY && menu.timber.count==4);
    for(int frame=0;frame<2000 && menu.screen==MENU_PLAY;frame++){
        for(int i=0;i<4;i++)menu.local_inputs[i].confirm=!menu.timber.players[i].busy;
        mini_menu_update(&menu,menu.local_inputs[0],104+frame*20,.02f);
    }
    assert(menu.screen==MENU_RESULT && menu.player==3 && menu.timber.phase==TIMBER_DONE);
    for(int i=0;i<4;i++)assert(menu.timber.players[i].swings==5 && menu.scores[i]==menu.timber.players[i].score);
    mini_menu_update(&menu,confirm,50000,.01f);
    assert(menu.screen == MENU_GAMES);

    mini_menu_init(&menu,4);menu.screen=MENU_READY;
    mini_menu_update(&menu,confirm,0,.01f);assert(menu.field.count==4);
    for(int i=0;i<1502;i++)mini_menu_update(&menu,idle,i*20,.02f);
    assert(menu.screen==MENU_RESULT && menu.player==3 && menu.field.done);
    mini_menu_update(&menu,confirm,30000,.01f);assert(menu.screen==MENU_GAMES);

    mini_menu_init(&menu,4);minigame_start(&menu.round,MINI_ROPE);menu.screen=MENU_READY;
    mini_menu_update(&menu,confirm,0,.01f);assert(menu.rope.count==4);
    for(int i=0;i<5000 && menu.screen==MENU_PLAY;i++)mini_menu_update(&menu,idle,i*20,.02f);
    assert(menu.screen==MENU_RESULT && menu.player==3 && menu.rope.phase==ROPE_DONE);
    for(int i=0;i<4;i++)assert(menu.scores[i]==0);
    mini_menu_update(&menu,confirm,100000,.01f);assert(menu.screen==MENU_GAMES);

    menu.selection=MINI_ARROWS;
    mini_menu_update(&menu,confirm,100001,.01f);assert(menu.screen==MENU_READY);
    mini_menu_update(&menu,confirm,100002,.01f);assert(menu.screen==MENU_PLAY && menu.arrows.count==4);
    menu.arrows.elapsed=ARROW_DURATION-.01f;
    mini_menu_update(&menu,idle,100023,.02f);
    assert(menu.screen==MENU_RESULT && menu.player==3);
    for(int i=0;i<4;i++)assert(menu.scores[i]==ARROW_DURATION*ARROW_SCORE_HZ);
    mini_menu_update(&menu,confirm,100024,.01f);assert(menu.screen==MENU_GAMES);

    menu.selection=MINI_PARRY;
    assert(mini_gallery_pick(&menu,500,250) && menu.selection==MINI_DODGE);
    mini_menu_update(&menu,confirm,105000,.01f);
    assert(menu.screen==MENU_READY && menu.prepared_mask==0);
    mini_menu_update(&menu,confirm,105010,.01f);
    mini_menu_update(&menu,idle,120000,.01f);
    assert(menu.screen==MENU_READY && menu.prepared_mask==1 && menu.countdown==0);
    for(int i=1;i<4;i++)menu.local_inputs[i].confirm=true;
    mini_menu_update(&menu,idle,120010,.01f);
    assert(menu.countdown==3 && menu.prepared_mask==15);
    for(int i=1;i<4;i++)menu.local_inputs[i].confirm=false;
    mini_menu_update(&menu,idle,123009,.01f);
    assert(menu.screen==MENU_READY && menu.countdown==1);
    mini_menu_update(&menu,idle,123010,.01f);
    assert(menu.screen==MENU_PLAY && menu.defense.kind==DEFENSE_DODGE && menu.defense.active_mask==15);
    mini_menu_update(&menu,idle,123010+menu.defense.duration,.01f);
    assert(menu.screen==MENU_RESULT && menu.scores[0]==DEFENSE_BOSS_ATTACK);
    mini_menu_update(&menu,confirm,144010,.01f);
    assert(menu.screen==MENU_GAMES && menu.selection==MINI_DODGE);

    mini_menu_init(&menu,1);
    menu.screen=MENU_GAMES;
    menu.selection=MINI_ATTACK_CHARGE;
    mini_menu_update(&menu,confirm,150000,0);
    assert(menu.screen==MENU_READY && menu.round.kind==MINI_ATTACK_CHARGE);
    mini_menu_update(&menu,confirm,150001,0);
    mini_menu_update(&menu,idle,153001,0);
    assert(menu.screen==MENU_PLAY);
    mini_menu_update(&menu,confirm,153501,.5f);
    assert(menu.round.attack.progress==1);

    mini_menu_init(&menu,1);
    menu.board_round=true;
    mini_menu_start_battle_attack(&menu,MINI_ATTACK_PRESS,160000);
    mini_menu_update(&menu,idle,160000+BATTLE_CUE_MS-1,.01f);
    assert(menu.screen==MENU_READY && menu.attack_rounds[0].elapsed==0);
    mini_menu_update(&menu,idle,160000+BATTLE_CUE_MS,.01f);
    assert(menu.screen==MENU_PLAY && menu.attack_rounds[0].elapsed==0);
    mini_menu_update(&menu,idle,169000,6);
    assert(menu.screen==MENU_RESULT);
    mini_menu_update(&menu,idle,169000+BATTLE_ATTACK_RESULT_MS,0);
    assert(menu.screen==MENU_BOARD);

    // A board-triggered round returns to the board after all local seats play.
    for (int n=1;n<=4;n++) {
        mini_menu_init(&menu,n);menu.board_round=true;
        menu.screen=MENU_READY;
        mini_menu_update(&menu,(InputState){.joycon_back=true},0,0);
        assert(menu.screen==MENU_READY);
        for (int seat=0;seat<n;seat++) {
            menu.player=seat;menu.screen=MENU_RESULT;
            mini_menu_update(&menu,confirm,0,0);
            assert(menu.screen==(seat+1==n?MENU_BOARD:MENU_READY));
        }
        menu.screen=MENU_READY;
        mini_menu_update(&menu,(InputState){.back=true},0,0);
        assert(menu.screen==MENU_BOARD);
    }
    SDL_SetMainReady();
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    SDL_Window *w = SDL_CreateWindow("test", 0, 0, 880, 480, 0);
    SDL_Renderer *r = SDL_CreateRenderer(w, -1, SDL_RENDERER_SOFTWARE);
    assert(r);
    SDL_RenderSetLogicalSize(r, 880, 480);
    assert(render_init(r));
    mini_menu_init(&menu, 4);
    mini_menu_draw(r, &menu);
    save(r, "mode.bmp");
    menu.screen = MENU_GAMES;
    mini_menu_draw(r, &menu);
    save(r, "select.bmp");
    for (int i = 0; i < MINI_COUNT; i++) {
        char name[40];
        minigame_start(&menu.round, (MiniKind)i);
        menu.screen = MENU_READY;
        mini_menu_draw(r, &menu);
        snprintf(name, sizeof name, "ready%d.bmp", i);
        save(r, name);
        menu.screen = MENU_PLAY;
        if(mini_is_defense((MiniKind)i)){
            defense_start(&menu.defense,mini_defense_kind((MiniKind)i),1,15,4,0);
            DefenseAttack attack=defense_attack(&menu.defense,0);
            defense_update(&menu.defense,attack.cue_ms+(menu.defense.kind==DEFENSE_PARRY?48:1720));
        }else if(i==MINI_ARROWS){
            arrow_field_start(&menu.arrows,4,123);
            menu.arrows.elapsed=52;
            menu.arrows.next_wave=52;
            for(int j=0;j<39;j++)arrow_field_update(&menu.arrows,menu.local_inputs,.02f);
        }else if(i==MINI_HERBS)herb_field_start(&menu.field,4);
        else if(i==MINI_TREE)timber_start(&menu.timber,4,123);
        else if(i==MINI_ROPE)rope_field_start(&menu.rope,4,123,true);
        if(mini_is_attack((MiniKind)i))combat_start_rounds(menu.attack_rounds,4,(MiniKind)i,123);
        mini_menu_draw(r, &menu);
        snprintf(name, sizeof name, "play%d.bmp", i);
        save(r, name);
    }
    menu.screen = MENU_RESULT;
    menu.player = 3;
    mini_menu_draw(r, &menu);
    save(r, "result.bmp");
    mini_menu_init(&menu,1);
    menu.board_round=true;
    menu.battle_enemy=ENEMY_GOLEM;
    mini_menu_start_battle_attack(&menu,MINI_ATTACK_CUT,0);
    mini_menu_draw(r,&menu);
    save(r,"attack-cue.bmp");

    GameState game;
    game_reset(&game);
    game.turn.phase=PHASE_BATTLE;
    game.battle.phase=BATTLE_DEFENSE_COUNTDOWN;
    game.battle.enemy=ENEMY_KING;
    defense_start(&game.battle.defense,DEFENSE_PARRY,1,1,1,0);
    render_update_board(&game,SDL_GetPerformanceCounter());
    render_frame(r,&game);
    save(r,"defense-cue.bmp");
    DefenseState sample;
    defense_start(&sample,DEFENSE_DODGE,1,15,4,0);
    DefenseAttack drop=defense_attack(&sample,0);
    defense_update(&sample,drop.impact_ms-320);
    render_defense_field(r,&sample,4,0,4);
    SDL_RenderPresent(r);
    save(r,"dodge-falling.bmp");
    defense_start(&sample,DEFENSE_PARRY,1,1,1,0);
    DefenseAttack charge=defense_attack(&sample,0);
    defense_input(&sample,0,DEFENSE_CONFIRM,charge.impact_ms-20);
    defense_update(&sample,charge.impact_ms+145);
    render_defense_field(r,&sample,1,0,1);
    SDL_RenderPresent(r);
    save(r,"parry-success.bmp");
    test_defense_hit_flash(r);
    render_destroy();
    drawing_destroy();
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(w);
    SDL_Quit();
    puts("Minigames: scoring, timeouts, collisions, 4-player menu flow, rendering "
         "passed.");
}
