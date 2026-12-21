//
// Created by itssiem on 5/14/24.
//

#include "crazycounting_entity.h"
#include "../../util/random.h"

// Braces, not parentheses: a braced list is evaluated left to right, so x is drawn before y on
// every compiler (function arguments have no fixed order)
CrazyCounting_Entity::CrazyCounting_Entity() : CrazyCounting_Entity{(float) pp::random_unit(), (float) pp::random_unit()} {
}

CrazyCounting_Entity::CrazyCounting_Entity(float x, float y) {
    position = Vector2D(x, y);
    velocity = Vector2D(0, 0);
    heading = Vector2D(0, 0);

    behaviour = new EntityBehaviour(this);
}

void CrazyCounting_Entity::update(unsigned long delta_time) {
    if (behaviour != nullptr) {
        behaviour->update(delta_time);
    }
}
