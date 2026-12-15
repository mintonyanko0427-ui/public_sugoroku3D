CC = gcc
CFLAGS = -std=c11 -O3 -Wall -Wextra -Wpedantic
CPPFLAGS += -Isrc
SDL_CFLAGS = $(shell sdl2-config --cflags)
SDL_LIBS = $(shell sdl2-config --libs)

ifeq ($(OS),Windows_NT)
SOCKET_LIBS = -lws2_32
endif

CORE = timber_field rope_field herb_field arrow_field game scene turn map tile player inventory npc boss battle defense combat minigame mini_session network protocol net audio
CORE_OBJS = $(addprefix src/,$(addsuffix .o,$(CORE)))
APP_OBJS = src/lobby.o src/music.o src/motion.o src/joycon.o src/app.o src/input.o src/render.o src/ui.o src/drawing.o src/mini_render.o src/online_menu.o src/title.o src/job_menu.o
OBJS = tests/test_timber_field.o tests/test_map_culling.o tests/test_lobby.o tests/test_rooms.o tests/test_rope_field.o tests/test_board_ui.o src/main.o src/server.o src/client.o $(CORE_OBJS) $(APP_OBJS) tests/test_game.o tests/test_lan.o tests/test_minigame.o tests/test_mini_lan.o tests/test_view.o tests/test_motion.o tests/test_dice.o tools/benchmark_render.o tests/test_herb_field.o

.PHONY: all run test test-network clean
all: server client sugoroku

# University Linux machines with joyconlib (right Joy-Con).
.PHONY: joycon
joycon: all joycon_buttons
JOYCON_LIBS ?= -ljoyconlib -lhidapi-hidraw -lm
joycon_buttons: src/joycon_buttons.c src/joycon_swing.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(JOYCON_LIBS)
server: src/server.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SOCKET_LIBS) -lm
client: src/client.o $(APP_OBJS) libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SDL_LIBS) $(SOCKET_LIBS) -lm
sugoroku: src/main.o $(APP_OBJS) libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SDL_LIBS) $(SOCKET_LIBS) -lm
libgame.a: $(CORE_OBJS)
	$(AR) rcs $@ $^
$(APP_OBJS) tests/test_minigame.o tests/test_view.o: CPPFLAGS += $(SDL_CFLAGS)
%.o: %.c Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
test_game: tests/test_game.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ -lm
test_lan: tests/test_lan.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SOCKET_LIBS) -lm
test_minigame: tests/test_minigame.o src/mini_render.o src/drawing.o src/render.o src/motion.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SDL_LIBS) -lm
.PHONY: test-minigames
test-minigames: test_minigame
	./test_minigame
test_mini_lan: tests/test_mini_lan.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SOCKET_LIBS) -lm
.PHONY: test-mini-network
test-mini-network: test_mini_lan
	./test_mini_lan
test-network: test_lan
	./test_lan
test: test_game
	./test_game
run: sugoroku
	./sugoroku
clean:
	$(RM) $(OBJS) $(OBJS:.o=.d) libgame.a server client sugoroku test_game test_lan test_minigame test_mini_lan test_view test_motion test_dice benchmark_render test_herb_field test_board_ui test_rope_field test_rooms test_lobby test_map_culling test_timber_field joycon_buttons

-include $(OBJS:.o=.d)



.PHONY: test-view
test_view: tests/test_view.o src/motion.o src/render.o src/input.o src/joycon.o src/mini_render.o src/drawing.o src/job_menu.o src/title.o src/lobby.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SDL_LIBS) $(SOCKET_LIBS) -lm
test-view: test_view
	./test_view

.PHONY: test-motion
test_motion: tests/test_motion.o src/motion.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ -lm
test-motion: test_motion
	./test_motion

# Presentation regression: Enter, all six faces, delay and movement.
tests/test_dice.o tools/benchmark_render.o: CPPFLAGS += $(SDL_CFLAGS)
test_dice: tests/test_dice.o src/render.o src/motion.o src/input.o src/joycon.o src/drawing.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SDL_LIBS) -lm
test-dice: test_dice
	./test_dice
benchmark_render: tools/benchmark_render.o src/render.o src/motion.o src/drawing.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SDL_LIBS) -lm
benchmark: benchmark_render
	./benchmark_render
.PHONY: test-dice benchmark
-include tests/test_dice.d tools/benchmark_render.d

test_herb_field: tests/test_herb_field.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SOCKET_LIBS) -lm
test-herbs: test_herb_field
	./test_herb_field
.PHONY: test-herbs
-include tests/test_herb_field.d

# Board commands, hidden/prepared die, map rendering and LAN preparation.
tests/test_board_ui.o: CPPFLAGS += $(SDL_CFLAGS)
test_board_ui: tests/test_board_ui.o src/render.o src/motion.o src/input.o src/joycon.o src/drawing.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SDL_LIBS) $(SOCKET_LIBS) -lm
test-board-ui: test_board_ui
	./test_board_ui
.PHONY: test-board-ui

test_rope_field: tests/test_rope_field.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SOCKET_LIBS) -lm
test-rope: test_rope_field
	./test_rope_field
.PHONY: test-rope

test_rooms: tests/test_rooms.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SOCKET_LIBS) -lm
test-rooms: test_rooms
	./test_rooms
.PHONY: test-rooms

.PHONY: test-lobby
test-lobby: tests/test_lobby.o src/lobby.o src/title.o src/drawing.o libgame.a
	$(CC) $(LDFLAGS) -o test_lobby $^ $(SDL_LIBS) $(SOCKET_LIBS) -lm
	./test_lobby
tests/test_lobby.o: CPPFLAGS += $(SDL_CFLAGS)



.PHONY: test-map-culling
test_map_culling: tests/test_map_culling.o src/motion.o src/drawing.o libgame.a
	$(CC) $(LDFLAGS) -o $@ $^ $(SDL_LIBS) $(SOCKET_LIBS) -lm
tests/test_map_culling.o: CPPFLAGS += $(SDL_CFLAGS)
test-map-culling: test_map_culling
	./test_map_culling

.PHONY: test-timber
test_timber_field: tests/test_timber_field.o src/timber_field.o
	$(CC) $(LDFLAGS) -o $@ $^ -lm
test-timber: test_timber_field
	./test_timber_field
