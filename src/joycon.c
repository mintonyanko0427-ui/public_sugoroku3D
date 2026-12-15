#define _POSIX_C_SOURCE 200809L
#include "joycon.h"
#ifdef __linux__
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
static pid_t reader_pid = -1;
static int events_fd = -1;
static int stick_x, stick_y;

// joyconlibの機器待ちを描画・通信ループから分離する。
void joycon_start(void) {
    const char *path = "./joycon_buttons";
    if (access(path, X_OK) != 0)
        return;
    int pipe_fd[2];
    if (pipe(pipe_fd) < 0) {
        perror("Joy-Con pipe");
        return;
    }
    posix_spawn_file_actions_t actions;
    int err = posix_spawn_file_actions_init(&actions);
    if (!err) {
        err = posix_spawn_file_actions_addclose(&actions, pipe_fd[0]);
        if (!err)
            err = posix_spawn_file_actions_adddup2(&actions, pipe_fd[1], STDOUT_FILENO);
        if (!err && pipe_fd[1] != STDOUT_FILENO)
            err = posix_spawn_file_actions_addclose(&actions, pipe_fd[1]);
        if (!err && fcntl(pipe_fd[0], F_SETFL, O_NONBLOCK) < 0)
            err = errno;
        char *const args[] = {"joycon_buttons", NULL};
        if (!err)
            err = posix_spawn(&reader_pid, path, &actions, NULL, args, environ);
        posix_spawn_file_actions_destroy(&actions);
    }
    close(pipe_fd[1]);
    if (err) {
        reader_pid = -1;
        close(pipe_fd[0]);
        fprintf(stderr, "Joy-Con reader could not start (%d)\n", err);
        return;
    }
    events_fd = pipe_fd[0];
}

void joycon_stop(void) {
    if (events_fd >= 0)
        close(events_fd);
    events_fd = -1;
    stick_x = stick_y = 0;
    if (reader_pid > 0) {
        kill(reader_pid, SIGTERM);
        while (waitpid(reader_pid, NULL, 0) < 0 && errno == EINTR) {
        }
        reader_pid = -1;
    }
}

void joycon_poll(InputState *input) {
    if (events_fd < 0)
        return;
    char buttons[64];
    ssize_t n = read(events_fd, buttons, sizeof buttons);
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
        joycon_stop();
        return;
    }
    for (ssize_t i = 0; i < n; i++) {
        if (buttons[i] == 'X')
            input->switch_view = true;
        if (buttons[i] == 'Y')input->prepare_dice=true;
        if (buttons[i] == 'A'){input->confirm=true;input->open_items=true;}
        if (buttons[i] == '+')input->open_map=true;
        if (buttons[i] == 'B')
            input->joycon_back = true;
        if (buttons[i] == 'S')input->timber_swing=true;
        if (buttons[i] == 'P' || buttons[i] == 'S')input->parry_swing=true;
        if (buttons[i] == 'j')input->defense_gesture=DEFENSE_GUARD_LEFT;
        if (buttons[i] == 'l')input->defense_gesture=DEFENSE_GUARD_RIGHT;
        if (buttons[i] == 'i')input->defense_gesture=DEFENSE_GUARD_UP;
        if (buttons[i] == 'k')input->defense_gesture=DEFENSE_GUARD_DOWN;
        if (buttons[i] == 'L')
            stick_x = -1;
        if (buttons[i] == 'R')
            stick_x = 1;
        if (buttons[i] == 'H')
            stick_x = 0;
        if (buttons[i] == 'U')
            stick_y = 1;
        if (buttons[i] == 'D')
            stick_y = -1;
        if (buttons[i] == 'V')
            stick_y = 0;
    }
    input->left |= stick_x < 0;
    input->right |= stick_x > 0;
    input->up |= stick_y > 0;
    input->down |= stick_y < 0;
}
#else
void joycon_start(void) {}
void joycon_poll(InputState *input) { (void)input; }
void joycon_stop(void) {}
#endif
