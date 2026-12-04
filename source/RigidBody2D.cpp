#include "RigidBody2D.hpp"

#include <cassert>

void RigidBody2D::integrate(float dt) noexcept {
    assert(dt > 0.0f);

    // Euler semi-implícito (simplético): atualiza a velocidade primeiro e
    // usa a velocidade já atualizada para mover a posição.
    velocity += acceleration * dt;
    position += velocity * dt;
}
