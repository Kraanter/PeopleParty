#include "wander.h"

#include <cmath>
#include "../../../util/random.h"

Wander::Wander() {
    wander_radius = 0.1f;
    wander_distance = 0.2f;
    wander_jitter = 0.08f;
    wander_target = Vector2D(0, 0);
}

Vector2D Wander::Calculate() {
    // One draw per statement: function arguments have no fixed evaluation order, so the same seed
    // would jitter differently between compilers
    float jitter_x = randomClamped() * wander_jitter;
    float jitter_y = randomClamped() * wander_jitter;
    wander_target += Vector2D(jitter_x, jitter_y);
    wander_target.Normalize();

    wander_target *= wander_radius;

    return wander_target;
}

void Wander::FlipX() {
    wander_target.x = -wander_target.x;
}

void Wander::FlipY() {
    wander_target.y = -wander_target.y;
}

float Wander::randomClamped() {
    // Two statements: the operands of `-` have no fixed evaluation order either
    float a = (float) pp::random_unit();
    float b = (float) pp::random_unit();
    return a - b;
}