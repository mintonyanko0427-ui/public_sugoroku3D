#include "scene.h"

void scene_change(SceneState *scene, SceneType next) {
    scene->previous = scene->current;
    scene->current = next;
}
