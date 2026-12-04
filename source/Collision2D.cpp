#include "Collision2D.hpp"

bool AABB::intersects(const AABB& o) const noexcept {
    // Bordas se tocando contam como sobreposição (<= / >=).
    return min.x <= o.max.x && max.x >= o.min.x &&
           min.y <= o.max.y && max.y >= o.min.y;
}

AABB Collision2D::bounds(const Vector2D& position) const noexcept {
    return { position - halfExtents, position + halfExtents };
}
