#include "Dungeon2D.hpp"

#include <algorithm>
#include <cstdint>
#include <random>
#include <stdexcept>

// CONVENÇÃO DESTE ARQUIVO (e do TileMap::loadFromDungeon):
// um Rect usa índices de CÉLULA com os cantos INCLUSIVOS, ou seja, a largura é
// (right - left + 1) e a altura é (bottom - top + 1).

namespace {

constexpr int MIN_ROOM       = 5;                 // menor sala: 5 x 5 tiles
constexpr int CORRIDOR_WIDTH = 3;                 // corredores com 3 tiles de largura
constexpr int ROOM_MARGIN    = 1;                 // folga de parede entre sala e borda da região
constexpr int MIN_REGION     = MIN_ROOM + 2 * ROOM_MARGIN;  // menor região de uma folha (7)
constexpr int MAX_LEAF       = 16;                // regiões maiores que isso são sempre divididas
constexpr int SPLIT_CHANCE   = 70;                // % de dividir uma região já "pequena"

int rectW(const Rect& r) { return r.right - r.left + 1; }
int rectH(const Rect& r) { return r.bottom - r.top + 1; }

/// Inteiro uniforme em [lo, hi]. Usa só o mt19937 (especificado pelo padrão),
/// então a mesma semente gera a mesma masmorra em qualquer plataforma.
int randRange(std::mt19937& rng, int lo, int hi) {
    if (hi <= lo) return lo;
    return lo + static_cast<int>(rng() % static_cast<std::uint32_t>(hi - lo + 1));
}

// --- Fase 1: particionar o espaço (árvore BSP) -----------------------------
void split(BSPNode& node, std::mt19937& rng) {
    const int w = rectW(node.region);
    const int h = rectH(node.region);
    const bool canSplitX = w >= 2 * MIN_REGION;   // linha de corte vertical
    const bool canSplitY = h >= 2 * MIN_REGION;   // linha de corte horizontal

    if (!canSplitX && !canSplitY) return;                          // folha
    const bool mustSplit = std::max(w, h) > MAX_LEAF;
    if (!mustSplit && randRange(rng, 1, 100) > SPLIT_CHANCE) return;  // folha por sorte

    bool splitX;
    if (canSplitX && !canSplitY)      splitX = true;
    else if (!canSplitX && canSplitY) splitX = false;
    else if (w > h * 5 / 4)           splitX = true;     // região larga: corta em x
    else if (h > w * 5 / 4)           splitX = false;    // região alta: corta em y
    else                              splitX = randRange(rng, 0, 1) == 0;

    node.left  = std::make_unique<BSPNode>();
    node.right = std::make_unique<BSPNode>();
    const Rect& r = node.region;

    if (splitX) {
        const int s = randRange(rng, r.left + MIN_REGION - 1, r.right - MIN_REGION);
        node.left->region  = Rect{r.left, r.top, s,       r.bottom};
        node.right->region = Rect{s + 1,  r.top, r.right, r.bottom};
    } else {
        const int s = randRange(rng, r.top + MIN_REGION - 1, r.bottom - MIN_REGION);
        node.left->region  = Rect{r.left, r.top,  r.right, s};
        node.right->region = Rect{r.left, s + 1,  r.right, r.bottom};
    }
    split(*node.left, rng);
    split(*node.right, rng);
}

// --- Fase 2: uma sala por folha ---------------------------------------------
void carveRooms(BSPNode& node, std::mt19937& rng) {
    if (!node.isLeaf()) {
        carveRooms(*node.left, rng);
        carveRooms(*node.right, rng);
        return;
    }
    const Rect& r = node.region;
    const int availW = rectW(r) - 2 * ROOM_MARGIN;   // >= MIN_ROOM por construção
    const int availH = rectH(r) - 2 * ROOM_MARGIN;
    const int w = randRange(rng, MIN_ROOM, availW);
    const int h = randRange(rng, MIN_ROOM, availH);
    const int x = r.left + ROOM_MARGIN + randRange(rng, 0, availW - w);
    const int y = r.top  + ROOM_MARGIN + randRange(rng, 0, availH - h);
    node.room = Rect{x, y, x + w - 1, y + h - 1};
}

// --- Fase 3: corredores ------------------------------------------------------
struct Point { int x; int y; };

Point center(const Rect& r) {
    return Point{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
}

Rect clampRect(Rect r, int width, int height) {
    r.left   = std::max(r.left, 0);
    r.top    = std::max(r.top, 0);
    r.right  = std::min(r.right, width - 1);
    r.bottom = std::min(r.bottom, height - 1);
    return r;
}

/// Corredor horizontal de 3 tiles de altura, no centro da linha y.
Rect hSegment(int x0, int x1, int y) {
    const int half = CORRIDOR_WIDTH / 2;
    return Rect{std::min(x0, x1) - half, y - half, std::max(x0, x1) + half, y + half};
}

/// Corredor vertical de 3 tiles de largura, no centro da coluna x.
Rect vSegment(int x, int y0, int y1) {
    const int half = CORRIDOR_WIDTH / 2;
    return Rect{x - half, std::min(y0, y1) - half, x + half, std::max(y0, y1) + half};
}

/// Liga dois pontos com um corredor em "L" (dois segmentos de 3 tiles).
void connect(std::vector<Corridor>& out, const Point& a, const Point& b,
             bool horizontalFirst, int width, int height) {
    if (horizontalFirst) {
        out.push_back(clampRect(hSegment(a.x, b.x, a.y), width, height));
        if (a.y != b.y) out.push_back(clampRect(vSegment(b.x, a.y, b.y), width, height));
    } else {
        out.push_back(clampRect(vSegment(a.x, a.y, b.y), width, height));
        if (a.x != b.x) out.push_back(clampRect(hSegment(a.x, b.x, b.y), width, height));
    }
}

/// Em cada nó interno liga uma sala da subárvore esquerda a uma da direita.
/// Devolve uma sala representativa da subárvore. Como cada subárvore já é
/// conexa e o corredor une duas salas dela, o conjunto todo fica conexo.
const Rect& joinSubtrees(BSPNode& node, std::vector<Corridor>& corridors,
                         std::mt19937& rng, int width, int height) {
    if (node.isLeaf()) return node.room;

    const Rect& a = joinSubtrees(*node.left,  corridors, rng, width, height);
    const Rect& b = joinSubtrees(*node.right, corridors, rng, width, height);
    connect(corridors, center(a), center(b), randRange(rng, 0, 1) == 0, width, height);
    return (randRange(rng, 0, 1) == 0) ? a : b;
}

} // namespace

Dungeon2D::Dungeon2D(int widthTiles, int heightTiles)
    : width(widthTiles), height(heightTiles) {
    if (widthTiles <= 0 || heightTiles <= 0) {
        throw std::invalid_argument("Dungeon2D: largura e altura devem ser > 0");
    }
}

void Dungeon2D::generate(unsigned seed) {
    if (width < MIN_REGION || height < MIN_REGION) {
        throw std::invalid_argument(
            "Dungeon2D::generate: area pequena demais para uma sala de 5x5 (minimo 7x7)");
    }

    std::mt19937 rng(seed);
    corridors.clear();

    root = std::make_unique<BSPNode>();
    root->region = Rect{0, 0, width - 1, height - 1};

    split(*root, rng);
    carveRooms(*root, rng);
    joinSubtrees(*root, corridors, rng, width, height);
}
