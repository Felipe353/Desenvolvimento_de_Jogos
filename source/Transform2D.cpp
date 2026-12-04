#include "Transform2D.hpp"

#include <cmath>

// Convenção: matrizes row-major, vetores-linha, translação na 3ª linha.

Transform2D Transform2D::translation(float tx, float ty) noexcept {
    Transform2D t;
    t.m[2][0] = tx;
    t.m[2][1] = ty;
    return t;
}

Transform2D Transform2D::rotation(float angle_rad) noexcept {
    const float c = std::cos(angle_rad);
    const float s = std::sin(angle_rad);
    Transform2D t;
    t.m[0][0] =  c;  t.m[0][1] = s;
    t.m[1][0] = -s;  t.m[1][1] = c;
    return t;
}

Transform2D Transform2D::scale(float sx, float sy) noexcept {
    Transform2D t;
    t.m[0][0] = sx;
    t.m[1][1] = sy;
    return t;
}

Transform2D Transform2D::operator*(const Transform2D& rhs) const noexcept {
    Transform2D out;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            out.m[i][j] = m[i][0] * rhs.m[0][j]
                        + m[i][1] * rhs.m[1][j]
                        + m[i][2] * rhs.m[2][j];
        }
    }
    return out;
}

Transform2D& Transform2D::operator*=(const Transform2D& rhs) noexcept {
    *this = *this * rhs;   // o produto usa uma cópia temporária: sem aliasing
    return *this;
}

Vector2D Transform2D::transform_point(const Vector2D& p) const noexcept {
    return {p.x * m[0][0] + p.y * m[1][0] + m[2][0],
            p.x * m[0][1] + p.y * m[1][1] + m[2][1]};
}

Vector2D Transform2D::transform_vector(const Vector2D& d) const noexcept {
    return {d.x * m[0][0] + d.y * m[1][0],
            d.x * m[0][1] + d.y * m[1][1]};
}
