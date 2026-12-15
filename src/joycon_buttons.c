#define _POSIX_C_SOURCE 200809L
#include <joyconlib.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include "joycon_swing.h"

// One byte per physical press. Holding A across turns must not roll twice.
int main(void) {
    joyconlib_t device = {0};
    joycon_err err = joycon_open(&device, JOYCON_R);
    if (err != JOYCON_ERR_NONE) {
        fprintf(stderr, "Right Joy-Con unavailable (%d). Keyboard/mouse enabled.\n", err);
        return 1;
    }
    fprintf(stderr, "Right Joy-Con connected: A items/confirm, + map, Y dice, B back, X camera.\n");
    bool previous_a = false, previous_b = false, previous_view = false, previous_y_button=false, first = true;
    int previous_x = 0, previous_y = 0;
    bool previous_plus=false;
    JoyconSwing swing={.age_ms=2000};
    const struct timespec delay = {0, 5000000};
    for (;;) {
        joycon_get_state(&device);
        int motion=0;
        if(!first)
            for(int i=2;i>=0;i--)
                motion|=joycon_swing_sample(&swing,device.axis[i].gyro_x,device.axis[i].gyro_y,device.axis[i].gyro_z);
        if(motion){
            char command=(motion&JOYCON_TIMBER_SWING)?'S':'P';
            if(write(STDOUT_FILENO,&command,1)!=1)break;
            char direction=joycon_guard_direction(swing.last_direction[0],
                                                  swing.last_direction[1],
                                                  swing.last_direction[2]);
            if(direction && write(STDOUT_FILENO,&direction,1)!=1)break;
        }
        bool a = device.button.btn.A, b = device.button.btn.B;
        if (!first && b && !previous_b) {
            if (write(STDOUT_FILENO, "B", 1) != 1)
                break;
        } else if (!first && a && !previous_a) {
            if (write(STDOUT_FILENO, "A", 1) != 1)
                break;
        }
        bool view = device.button.btn.X;
        if (!first && view && !previous_view) {
            if (write(STDOUT_FILENO, "X", 1) != 1) break;
        }
        bool y_button=device.button.btn.Y;
        if(!first && y_button && !previous_y_button)if(write(STDOUT_FILENO,"Y",1)!=1)break;
        bool plus=device.button.btn.Plus;
        if(!first && plus && !previous_plus && write(STDOUT_FILENO,"+",1)!=1)break;
        previous_plus=plus;
        previous_y_button=y_button;
        previous_view = view;
        int x = device.stick.x > 0.35f ? 1 : device.stick.x < -0.35f ? -1 : 0;
        int y = device.stick.y > 0.35f ? 1 : device.stick.y < -0.35f ? -1 : 0;
        if (x != previous_x) {
            char command = x > 0 ? 'R' : x < 0 ? 'L' : 'H';
            if (write(STDOUT_FILENO, &command, 1) != 1)
                break;
        }
        if (y != previous_y) {
            // Match the right Joy-Con's reported vertical axis to screen directions.
            char command = y > 0 ? 'D' : y < 0 ? 'U' : 'V';
            if (write(STDOUT_FILENO, &command, 1) != 1)
                break;
        }
        previous_x = x;
        previous_y = y;
        first = false;
        previous_a = a;
        previous_b = b;
        nanosleep(&delay, NULL);
    }
    joycon_close(&device);
    return 0;
}
