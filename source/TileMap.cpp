#include "TileMap.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>

#include "Dungeon2D.hpp"

namespace {

/// Escreve EMPTY_TILE em todas as células do retângulo (cantos INCLUSIVOS, em
/// índices de célula), recortando o que ficar fora da matriz.
void carveRect(std::vector<int>& cells, int W, int H, const Rect& r) {
    const int x0 = std::max(r.left, 0);
    const int y0 = std::max(r.top, 0);
    const int x1 = std::min(r.right, W - 1);
    const int y1 = std::min(r.bottom, H - 1);
    for (int row = y0; row <= y1; ++row)
        for (int col = x0; col <= x1; ++col)
            cells[static_cast<std::size_t>(row) * W + col] = EMPTY_TILE;
}

/// Lê uma linha CSV estrita: inteiros separados por vírgula, sem campos vazios
/// (isso rejeita vírgula final) e sem espaços.
bool parseCsvLine(const std::string& line, std::vector<int>& out) {
    out.clear();
    std::size_t pos = 0;
    while (true) {
        const std::size_t comma = line.find(',', pos);
        const std::string field = line.substr(pos, comma == std::string::npos
                                                       ? std::string::npos : comma - pos);
        if (field.empty()) return false;
        std::size_t used = 0;
        int v = 0;
        try { v = std::stoi(field, &used); }
        catch (...) { return false; }
        if (used != field.size()) return false;
        out.push_back(v);
        if (comma == std::string::npos) return true;
        pos = comma + 1;
    }
}

} // namespace

void TileMap::loadFromDungeon(const Dungeon2D& dungeon) {
    const int W = std::max(dungeon.width, 0);
    const int H = std::max(dungeon.height, 0);
    std::vector<int> cells(static_cast<std::size_t>(W) * H, WALL_TILE);

    // Salas: percorre a árvore BSP e escava o room de cada folha.
    std::vector<const BSPNode*> stack;
    if (dungeon.root) stack.push_back(dungeon.root.get());
    while (!stack.empty()) {
        const BSPNode* node = stack.back();
        stack.pop_back();
        if (node->isLeaf()) {
            carveRect(cells, W, H, node->room);
        } else {
            if (node->left)  stack.push_back(node->left.get());
            if (node->right) stack.push_back(node->right.get());
        }
    }

    // Corredores.
    for (const Corridor& corridor : dungeon.corridors) carveRect(cells, W, H, corridor);

    m_width  = W;
    m_height = H;
    m_cells  = std::move(cells);
}

bool TileMap::saveCSV(const std::string& path) const {
    std::ofstream f(path, std::ios::trunc);
    if (!f) return false;
    for (int row = 0; row < m_height; ++row) {
        for (int col = 0; col < m_width; ++col) {
            if (col > 0) f << ',';
            f << m_cells[static_cast<std::size_t>(row) * m_width + col];
        }
        f << '\n';
    }
    f.flush();
    return static_cast<bool>(f);
}

bool TileMap::loadCSV(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;

    std::vector<int> cells, rowVals;
    int width = -1, height = 0;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();   // tolera CRLF
        if (!parseCsvLine(line, rowVals)) return false;
        if (width < 0) width = static_cast<int>(rowVals.size());
        else if (static_cast<int>(rowVals.size()) != width) return false;  // não retangular
        cells.insert(cells.end(), rowVals.begin(), rowVals.end());
        ++height;
    }
    if (f.bad() || width <= 0 || height == 0) return false;

    // Tudo validado: só agora o mapa é alterado.
    m_width  = width;
    m_height = height;
    m_cells  = std::move(cells);
    return true;
}

int TileMap::width()  const noexcept { return m_width; }
int TileMap::height() const noexcept { return m_height; }

int TileMap::at(int col, int row) const {
    assert(col >= 0 && col < m_width && row >= 0 && row < m_height);
    return m_cells[static_cast<std::size_t>(row) * m_width + col];
}

bool TileMap::isWall(int col, int row) const { return at(col, row) == WALL_TILE; }

const int* TileMap::data() const noexcept { return m_cells.data(); }

void TileMap::toIndices(const Vector2D& world, int& col, int& row) const noexcept {
    col = static_cast<int>(std::floor(world.x / TILE_SIZE));
    row = static_cast<int>(std::floor(world.y / TILE_SIZE));
}

Vector2D TileMap::toWorld(int col, int row) const noexcept {
    return {(static_cast<float>(col) + 0.5f) * TILE_SIZE,
            (static_cast<float>(row) + 0.5f) * TILE_SIZE};
}

void TileMap::randomEmptyCell(int& col, int& row) const {
    std::vector<std::size_t> empties;
    for (std::size_t i = 0; i < m_cells.size(); ++i)
        if (m_cells[i] == EMPTY_TILE) empties.push_back(i);

    if (empties.empty())
        throw std::logic_error("TileMap::randomEmptyCell: nenhum tile vazio");

    static thread_local std::mt19937 rng{std::random_device{}()};
    std::uniform_int_distribution<std::size_t> dist(0, empties.size() - 1);
    const std::size_t idx = empties[dist(rng)];
    col = static_cast<int>(idx % m_width);
    row = static_cast<int>(idx / m_width);
}
