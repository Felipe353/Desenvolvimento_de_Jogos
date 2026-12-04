#include "Vector2D.hpp"

#include <stdexcept>

Vector2D Vector2D::normalized() const {
    const float len = length();
    if (len <= EPSILON) {
        throw std::domain_error("Vector2D::normalized: vetor nulo não tem direção");
    }
    return {x / len, y / len};
}

void Vector2D::normalize() {
    *this = normalized();
}

bool Vector2D::equals(const Vector2D& rhs, float tolerance) const noexcept {
    return std::abs(x - rhs.x) <= tolerance && std::abs(y - rhs.y) <= tolerance;
}

Vector2D Vector2D::operator+(const Vector2D& rhs) const noexcept { return {x + rhs.x, y + rhs.y}; }
Vector2D Vector2D::operator-(const Vector2D& rhs) const noexcept { return {x - rhs.x, y - rhs.y}; }
Vector2D Vector2D::operator*(float s) const noexcept             { return {x * s, y * s}; }

Vector2D Vector2D::operator/(float s) const {
    if (std::abs(s) <= EPSILON) {
        throw std::domain_error("Vector2D::operator/: divisão por escalar ~0");
    }
    return {x / s, y / s};
}

Vector2D& Vector2D::operator+=(const Vector2D& rhs) noexcept { x += rhs.x; y += rhs.y; return *this; }
Vector2D& Vector2D::operator-=(const Vector2D& rhs) noexcept { x -= rhs.x; y -= rhs.y; return *this; }
Vector2D& Vector2D::operator*=(float s) noexcept             { x *= s; y *= s; return *this; }

Vector2D& Vector2D::operator/=(float s) {
    if (std::abs(s) <= EPSILON) {
        throw std::domain_error("Vector2D::operator/=: divisão por escalar ~0");
    }
    x /= s;
    y /= s;
    return *this;
}

Vector2D operator*(float scalar, const Vector2D& vec) noexcept {
    return vec * scalar;
}
