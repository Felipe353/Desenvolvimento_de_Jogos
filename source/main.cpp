// Jogo de plataforma em SFML 2.x construído sobre as classes do projeto:
//   Vector2D, Transform2D (câmera), RigidBody2D (física), Collision2D (AABB),
//   Entity (jogador e objetivo), NPC (inimigos com sprite),
//   TileMap (nível, carregado de CSV) e BehaviorTree (IA dos inimigos).
//
// Controles: setas ESQUERDA/DIREITA andam, seta CIMA pula, seta BAIXO atira.
// A seta BAIXO lança um projétil circular na direção em que o jogador está
// virado; se ele encostar num inimigo, o inimigo morre. Encostar num inimigo
// (inclusive na cabeça dele) faz o jogador perder: ele volta ao início e todos
// os inimigos voltam (vivos, nas posições iniciais).
// Pouco antes do segundo buraco há uma zona de GELO (chão azul-claro): enquanto o
// jogador pisa nela, a velocidade horizontal com que ele entrou é mantida e as
// setas não alteram o movimento. No ar (pulo) ou fora do gelo o controle volta.
// Sobre o segundo buraco há uma zona de vento (faixa branca translúcida) que
// empurra o jogador para trás (esquerda).
// Chegue ao quadrado amarelo para vencer (o nível reinicia).
//
// Observação: NPC.hpp usa sf::Sprite construído por padrão, o que só existe
// no SFML 2.x; por isso este jogo exige SFML 2.x.
#include <SFML/Graphics.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "BehaviorTree.hpp"
#include "Collision2D.hpp"
#include "Entity.hpp"
#include "Global.hpp"
#include "NPC.hpp"
#include "RigidBody2D.hpp"
#include "TileMap.hpp"
#include "Transform2D.hpp"
#include "Vector2D.hpp"

namespace {

// ---------------------------------------------------------------- Constantes
constexpr unsigned WINDOW_W = 1024;
constexpr unsigned WINDOW_H = 640;
constexpr float    ZOOM     = 1.0f;

constexpr float GRAVITY         = 2400.0f;  // px/s²
constexpr float MAX_FALL        = 1100.0f;  // px/s
constexpr float MOVE_SPEED      = 300.0f;   // px/s
constexpr float JUMP_SPEED      = 900.0f;   // px/s
constexpr float ENEMY_SPEED     = 100.0f;   // px/s
constexpr float PROJECTILE_RADIUS   = 14.0f;   // px
constexpr float PROJECTILE_SPEED    = 700.0f;  // px/s
constexpr float PROJECTILE_LIFETIME = 1.2f;    // s
constexpr float SHOOT_COOLDOWN      = 0.3f;    // s entre disparos

// Gelo: colunas do chão pouco antes do 2º buraco (que está nas colunas 30 a 32)
constexpr int ICE_COL_MIN = 23;
constexpr int ICE_COL_MAX = 29;

// Vento sobre o 2º buraco do nível (colunas 30 a 32 do level.csv)
constexpr float WIND_SPEED   = 90.0f;   // px/s empurrando para a esquerda ("para trás")
constexpr int   WIND_COL_MIN = 30;
constexpr int   WIND_COL_MAX = 34;
constexpr float FIXED_DT        = 1.0f / 60.0f;

// Posições (em células) usadas pelo nível level.csv
constexpr int PLAYER_COL = 2,  PLAYER_ROW = 8;
constexpr int GOAL_COL   = 48, GOAL_ROW   = 8;
constexpr int MIN_MAP_W  = 50, MIN_MAP_H  = 10;

// ------------------------------------------------------------------- Estado
/// Inimigo: um NPC (Entity + sprite) com seus limites de patrulha.
struct Enemy {
    NPC   npc;
    float minX{0.0f};      ///< Limite esquerdo da patrulha (x do centro).
    float maxX{0.0f};      ///< Limite direito da patrulha (x do centro).
    float dir{1.0f};       ///< +1 direita, -1 esquerda.
    bool  onGround{false};

    Vector2D spawnPos;     ///< Posição inicial (para voltar quando o jogador morre).
    float    spawnDir{1.0f};
};

/// Projétil circular: uma Entity (corpo + caixa de colisão) com tempo de vida.
struct Projectile {
    Entity entity;
    float  timeLeft{0.0f};
};

struct World {
    TileMap                 map;
    Entity                  player;
    bool                    playerOnGround{false};
    float                   playerFacing{1.0f};   ///< +1 direita, -1 esquerda.
    float                   shootCooldown{0.0f};
    Entity                  goal;
    AABB                    iceZone{};            ///< Chão de gelo (em pixels).
    bool                    playerOnIce{false};   ///< Pisando no gelo no passo anterior.
    float                   iceVx{0.0f};          ///< Velocidade x mantida no gelo.
    AABB                    windZone{};           ///< Região do vento (em pixels).
    float                   windTime{0.0f};       ///< Só para animar o desenho do vento.
    std::vector<Enemy>      enemies;
    std::vector<Projectile> projectiles;
    EntityId                nextId{INITIAL_ENTITY_ID};
};

struct Stats {
    int deaths{0};
    int defeated{0};
    int wins{0};
};

// --------------------------------------------------------------- Mapa/física
AABB tileBox(int col, int row) {
    return AABB{Vector2D(col * TILE_SIZE, row * TILE_SIZE),
                Vector2D((col + 1) * TILE_SIZE, (row + 1) * TILE_SIZE)};
}

/// True se o ponto está num tile sólido. Colunas fora do mapa contam como
/// parede; abaixo ou acima do mapa é vazio.
bool solidAt(const TileMap& map, const Vector2D& p) {
    int col = 0, row = 0;
    map.toIndices(p, col, row);
    if (col < 0 || col >= map.width()) return true;
    if (row < 0 || row >= map.height()) return false;
    return map.isWall(col, row);
}

/// Contato "de verdade": sobreposição maior que EPSILON nos dois eixos
/// (bordas apenas encostando não contam).
bool overlapsStrictly(const AABB& a, const AABB& b) {
    if (!a.intersects(b)) return false;
    const float ox = std::min(a.max.x, b.max.x) - std::max(a.min.x, b.min.x);
    const float oy = std::min(a.max.y, b.max.y) - std::max(a.min.y, b.min.y);
    return ox > EPSILON && oy > EPSILON;
}

/// True se o ponto está dentro da caixa.
bool containsPoint(const AABB& box, const Vector2D& p) {
    return p.x >= box.min.x && p.x < box.max.x && p.y >= box.min.y && p.y <= box.max.y;
}

/// Círculo x retângulo: compara o raio com a distância ao ponto mais próximo.
bool circleHitsBox(const Vector2D& center, float radius, const AABB& box) {
    const Vector2D closest(std::clamp(center.x, box.min.x, box.max.x),
                           std::clamp(center.y, box.min.y, box.max.y));
    return (center - closest).length_squared() <= radius * radius;
}

struct Contact {
    bool ground{false};
    bool wall{false};
};

/// Resolve a sobreposição da entidade com os tiles sólidos em UM eixo.
void resolveAxis(Entity& e, const TileMap& map, bool horizontal, Contact& contact) {
    int c0 = 0, r0 = 0, c1 = 0, r1 = 0;
    AABB b = e.bounds();
    map.toIndices(b.min, c0, r0);
    map.toIndices(b.max, c1, r1);
    c0 = std::max(c0, 0);
    r0 = std::max(r0, 0);
    c1 = std::min(c1, map.width() - 1);
    r1 = std::min(r1, map.height() - 1);

    for (int row = r0; row <= r1; ++row) {
        for (int col = c0; col <= c1; ++col) {
            if (!map.isWall(col, row)) continue;

            b = e.bounds();                       // pode ter mudado
            const AABB t = tileBox(col, row);
            if (!b.intersects(t)) continue;

            // Penetração REAL (bordas apenas encostando não contam).
            const float ox = std::min(b.max.x, t.max.x) - std::max(b.min.x, t.min.x);
            const float oy = std::min(b.max.y, t.max.y) - std::max(b.min.y, t.min.y);
            if (ox <= EPSILON || oy <= EPSILON) continue;

            const Vector2D tc((t.min.x + t.max.x) * 0.5f, (t.min.y + t.max.y) * 0.5f);
            if (horizontal) {
                e.body.position.x += (e.body.position.x < tc.x) ? -ox : ox;
                e.body.velocity.x = 0.0f;
                contact.wall = true;
            } else {
                if (e.body.position.y < tc.y) {   // tile abaixo: pousou
                    e.body.position.y -= oy;
                    contact.ground = true;
                } else {                          // tile acima: bateu a cabeça
                    e.body.position.y += oy;
                }
                e.body.velocity.y = 0.0f;
            }
        }
    }
}

/// Integra o RigidBody2D e resolve colisões com o TileMap, um eixo por vez.
Contact moveAndCollide(Entity& e, const TileMap& map, float dt) {
    Contact contact;
    const Vector2D prev = e.body.position;

    e.body.integrate(dt);
    e.body.velocity.y = std::min(e.body.velocity.y, MAX_FALL);
    const Vector2D target = e.body.position;

    e.body.position = Vector2D(target.x, prev.y);   // eixo X
    resolveAxis(e, map, true, contact);

    e.body.position.y = target.y;                   // eixo Y
    resolveAxis(e, map, false, contact);
    return contact;
}

// ----------------------------------------------------------------- Mundo/IA
/// Árvore de comportamento dos inimigos: vira ao bater numa parede, ao chegar
/// no limite da patrulha ou na beira de um buraco; senão, anda para frente.
BehaviorTree makeEnemyAI() {
    return BehaviorTree(
        Selector(
            Sequence(Condition("CollisionWall"), Action("TurnAround")),
            Sequence(Condition("PatrolLimit"),   Action("TurnAround")),
            Sequence(Condition("NoGroundAhead"), Action("TurnAround")),
            Action("WalkForward")));
}

void updateEnemy(Enemy& e, const TileMap& map, const BehaviorTree& ai, float dt) {
    if (!e.npc.active) return;

    if (e.onGround) {
        const Vector2D pos  = e.npc.body.position;
        const Vector2D half = e.npc.collision.halfExtents;
        const float probeX  = pos.x + e.dir * (half.x + 2.0f);

        const BTContext context{
            {"CollisionWall", solidAt(map, Vector2D(probeX, pos.y)) ? 1 : 0},
            {"PatrolLimit",   ((e.dir > 0.0f && pos.x >= e.maxX) ||
                               (e.dir < 0.0f && pos.x <= e.minX)) ? 1 : 0},
            {"NoGroundAhead", solidAt(map, Vector2D(probeX, pos.y + half.y + 2.0f)) ? 0 : 1},
        };

        const std::string command = ai.tick(context);
        if (command == "TurnAround") e.dir = -e.dir;
        e.npc.body.velocity.x =
            (command == "WalkForward" || command == "TurnAround") ? e.dir * ENEMY_SPEED : 0.0f;
    }

    e.npc.body.acceleration = Vector2D(0.0f, GRAVITY);
    e.onGround = moveAndCollide(e.npc, map, dt).ground;
}

void spawnEnemy(World& w, const sf::Texture& texture,
                int col, int row, int minCol, int maxCol, float dir) {
    Enemy e;
    e.npc.id            = w.nextId++;
    e.npc.body.position = w.map.toWorld(col, row);
    e.minX = w.map.toWorld(minCol, row).x;
    e.maxX = w.map.toWorld(maxCol, row).x;
    e.dir  = dir;
    e.spawnPos = e.npc.body.position;
    e.spawnDir = dir;
    e.npc.sprite.setTexture(texture);
    e.npc.sprite.setOrigin(0.5f, 0.5f);               // textura 1x1: centro
    e.npc.sprite.setColor(sf::Color(220, 40, 40));    // inimigos: vermelho
    w.enemies.push_back(e);
}

void respawnPlayer(World& w) {
    w.player.body = RigidBody2D{};
    w.player.body.position = w.map.toWorld(PLAYER_COL, PLAYER_ROW);
    w.playerOnGround = false;
    w.playerOnIce    = false;
    w.iceVx          = 0.0f;
}

/// Todos os inimigos voltam vivos para a posição e a direção iniciais.
void respawnEnemies(World& w) {
    for (Enemy& e : w.enemies) {
        e.npc.active   = true;
        e.npc.body     = RigidBody2D{};
        e.npc.body.position = e.spawnPos;
        e.dir          = e.spawnDir;
        e.onGround     = false;
    }
}

/// Morte do jogador: conta a morte, volta ao início e ressuscita os inimigos.
void killPlayer(World& w, Stats& stats) {
    ++stats.deaths;
    respawnPlayer(w);
    respawnEnemies(w);
    w.projectiles.clear();
    w.shootCooldown = 0.0f;
}

/// Recria jogador, objetivo e inimigos (o TileMap já deve estar carregado).
void resetWorld(World& w, const sf::Texture& texture) {
    w.enemies.clear();
    w.projectiles.clear();
    w.shootCooldown = 0.0f;
    w.playerFacing  = 1.0f;
    w.nextId = INITIAL_ENTITY_ID;

    // Zona de gelo: a fileira do chão (última linha do mapa), colunas ICE_COL_MIN..MAX.
    const int groundRow = w.map.height() - 1;
    w.iceZone = AABB{tileBox(ICE_COL_MIN, groundRow).min, tileBox(ICE_COL_MAX, groundRow).max};

    // Zona de vento: da coluna 30 à 32, do topo ao fundo do mapa.
    w.windZone = AABB{tileBox(WIND_COL_MIN, 0).min,
                      tileBox(WIND_COL_MAX, w.map.height() - 1).max};

    w.player.id        = PLAYER_ID;
    w.player.active    = true;
    w.player.collision = Collision2D{};   // forma padrão 64 x 64
    respawnPlayer(w);

    w.goal.id            = w.nextId++;
    w.goal.active        = true;
    w.goal.body          = RigidBody2D{};
    w.goal.body.position = w.map.toWorld(GOAL_COL, GOAL_ROW);

    //                      col row minC maxC dir
    spawnEnemy(w, texture,   9, 8,   3,  12,  1.0f);   // chão, início
    spawnEnemy(w, texture,   7, 6,   6,   9, -1.0f);   // plataforma baixa
    spawnEnemy(w, texture,  26, 8,  22,  28,  1.0f);   // chão, sob plataforma
    spawnEnemy(w, texture,  24, 4,  23,  26,  1.0f);   // plataforma alta
    spawnEnemy(w, texture,  34, 8,  33,  35,  1.0f);   // chão, junto ao degrau
    spawnEnemy(w, texture,  45, 8,  44,  46, -1.0f);   // chão, antes do objetivo
}

/// Cria um projétil à frente do jogador, na direção em que ele está virado.
void spawnProjectile(World& w) {
    Projectile pr;
    pr.entity.id = w.nextId++;
    pr.entity.collision.halfExtents = Vector2D(PROJECTILE_RADIUS, PROJECTILE_RADIUS);
    const float offset = w.player.collision.halfExtents.x + PROJECTILE_RADIUS + 2.0f;
    pr.entity.body.position = w.player.body.position + Vector2D(w.playerFacing * offset, 0.0f);
    pr.entity.body.velocity = Vector2D(w.playerFacing * PROJECTILE_SPEED, 0.0f);  // sem gravidade
    pr.timeLeft = PROJECTILE_LIFETIME;
    w.projectiles.push_back(pr);
}

/// Move os projéteis, remove os que batem em parede ou expiram e mata os
/// inimigos atingidos.
void updateProjectiles(World& w, Stats& stats, float dt) {
    for (Projectile& pr : w.projectiles) {
        Entity& e = pr.entity;
        e.body.integrate(dt);                      // aceleração zero: linha reta
        pr.timeLeft -= dt;

        const float dir = (e.body.velocity.x >= 0.0f) ? 1.0f : -1.0f;
        const Vector2D tip = e.body.position + Vector2D(dir * PROJECTILE_RADIUS, 0.0f);
        if (pr.timeLeft <= 0.0f || solidAt(w.map, e.body.position) || solidAt(w.map, tip)) {
            e.active = false;
            continue;
        }

        const AABB pb = e.bounds();                // fase larga (Collision2D)
        for (Enemy& enemy : w.enemies) {
            if (!enemy.npc.active) continue;
            const AABB eb = enemy.npc.bounds();
            if (pb.intersects(eb) && circleHitsBox(e.body.position, PROJECTILE_RADIUS, eb)) {
                enemy.npc.active = false;          // inimigo morre
                e.active = false;                  // projétil some
                ++stats.defeated;
                break;
            }
        }
    }
    w.projectiles.erase(
        std::remove_if(w.projectiles.begin(), w.projectiles.end(),
                       [](const Projectile& pr) { return !pr.entity.active; }),
        w.projectiles.end());
}

/// Avança a simulação um passo fixo. Retorna true se o jogador venceu.
bool stepWorld(World& w, const BehaviorTree& ai, Stats& stats,
               bool left, bool right, bool jump, bool shoot, float dt) {
    // --- Jogador
    w.windTime += dt;
    Entity& p = w.player;
    const float wind = containsPoint(w.windZone, p.body.position) ? -WIND_SPEED : 0.0f;
    const float inputVx = ((right ? 1.0f : 0.0f) - (left ? 1.0f : 0.0f)) * MOVE_SPEED;

    // Gelo: "pisando no chão" (sonda logo abaixo dos pés) dentro da zona de gelo.
    const Vector2D feet(p.body.position.x, p.body.position.y + p.collision.halfExtents.y + 2.0f);
    const bool onIce = w.playerOnGround && containsPoint(w.iceZone, feet);
    if (onIce) {
        if (!w.playerOnIce) w.iceVx = p.body.velocity.x;   // velocidade inicial ao pisar no gelo
        p.body.velocity.x = w.iceVx;                       // as setas não mudam nada aqui
    } else {
        p.body.velocity.x = inputVx + wind;
    }
    w.playerOnIce = onIce;
    if (left != right) w.playerFacing = right ? 1.0f : -1.0f;   // a mira continua seguindo as setas
    p.body.acceleration = Vector2D(0.0f, GRAVITY);
    if (jump && w.playerOnGround) p.body.velocity.y = -JUMP_SPEED;
    w.playerOnGround = moveAndCollide(p, w.map, dt).ground;

    // --- Disparo (seta para baixo)
    w.shootCooldown = std::max(0.0f, w.shootCooldown - dt);
    if (shoot && w.shootCooldown <= 0.0f) {
        spawnProjectile(w);
        w.shootCooldown = SHOOT_COOLDOWN;
    }

    // --- Inimigos e projéteis
    for (Enemy& e : w.enemies) updateEnemy(e, w.map, ai, dt);
    updateProjectiles(w, stats, dt);

    // --- Queda no buraco
    if (p.body.position.y > (w.map.height() + 2) * TILE_SIZE) {
        killPlayer(w, stats);
        return false;
    }

    // --- Jogador x inimigos: qualquer contato (inclusive na cabeça) = derrota
    const AABB pb = p.bounds();
    for (const Enemy& e : w.enemies) {
        if (!e.npc.active) continue;
        if (overlapsStrictly(pb, e.npc.bounds())) {
            killPlayer(w, stats);
            return false;
        }
    }

    // --- Objetivo
    return w.goal.active && p.bounds().intersects(w.goal.bounds());
}

// ------------------------------------------------------------------- Câmera
float centerClamp(float v, float halfView, float total) {
    if (halfView * 2.0f >= total) return total * 0.5f;
    return std::clamp(v, halfView, total - halfView);
}

/// Mundo -> tela: translada para o foco, aplica o zoom e centraliza na janela.
/// (Composição da esquerda para a direita: o primeiro fator é aplicado antes.)
Transform2D makeCamera(const World& w) {
    const float worldW = static_cast<float>(w.map.width())  * TILE_SIZE;
    const float worldH = static_cast<float>(w.map.height()) * TILE_SIZE;
    const Vector2D focus(
        centerClamp(w.player.body.position.x, WINDOW_W * 0.5f / ZOOM, worldW),
        centerClamp(w.player.body.position.y, WINDOW_H * 0.5f / ZOOM, worldH));

    return Transform2D::translation(-focus.x, -focus.y)
         * Transform2D::scale(ZOOM, ZOOM)
         * Transform2D::translation(WINDOW_W * 0.5f, WINDOW_H * 0.5f);
}

// ------------------------------------------------------------------ Desenho
void drawBox(sf::RenderWindow& win, sf::RectangleShape& shape,
             const Transform2D& cam, const AABB& box, sf::Color color) {
    const Vector2D pos  = cam.transform_point(box.min);
    const Vector2D size = cam.transform_vector(box.max - box.min);
    if (pos.x + size.x < 0.0f || pos.x > static_cast<float>(WINDOW_W)) return;

    shape.setPosition(pos.x, pos.y);
    shape.setSize(sf::Vector2f(size.x, size.y));
    shape.setFillColor(color);
    win.draw(shape);
}

/// Chão de gelo: faixa azul-clara com um brilho no topo.
void drawIce(sf::RenderWindow& win, sf::RectangleShape& shape,
             const Transform2D& cam, const World& w) {
    drawBox(win, shape, cam, w.iceZone, sf::Color(150, 210, 245));
    const AABB shine{w.iceZone.min, Vector2D(w.iceZone.max.x, w.iceZone.min.y + 8.0f)};
    drawBox(win, shape, cam, shine, sf::Color(235, 248, 255));
}

/// Faixa translúcida sobre a zona de vento, com riscos que correm para a esquerda.
void drawWind(sf::RenderWindow& win, sf::RectangleShape& shape,
              const Transform2D& cam, const World& w) {
    const AABB& z = w.windZone;
    drawBox(win, shape, cam, z, sf::Color(255, 255, 255, 50));

    const float zoneW = z.max.x - z.min.x;
    const float zoneH = z.max.y - z.min.y;
    constexpr int   STREAKS = 9;
    constexpr float LENGTH  = 40.0f;
    for (int i = 0; i < STREAKS; ++i) {
        const float phase = std::fmod(w.windTime * 240.0f + static_cast<float>(i) * zoneW * 0.19f, zoneW);
        const float x0 = z.max.x - phase;                       // anda para a esquerda
        const float y  = z.min.y + zoneH * (static_cast<float>((i * 5) % STREAKS) + 0.5f) / STREAKS;
        const AABB streak{Vector2D(x0, y), Vector2D(std::min(x0 + LENGTH, z.max.x), y + 4.0f)};
        if (streak.max.x > streak.min.x)
            drawBox(win, shape, cam, streak, sf::Color(255, 255, 255, 170));
    }
}

void render(sf::RenderWindow& win, World& w) {
    const Transform2D cam = makeCamera(w);
    sf::RectangleShape shape;

    win.clear(sf::Color(135, 206, 235));

    for (int row = 0; row < w.map.height(); ++row)
        for (int col = 0; col < w.map.width(); ++col)
            if (w.map.isWall(col, row))
                drawBox(win, shape, cam, tileBox(col, row), sf::Color(90, 65, 40));

    drawIce(win, shape, cam, w);                                          // gelo antes do vento
    drawWind(win, shape, cam, w);                                         // vento sobre o 2º buraco
    drawBox(win, shape, cam, w.goal.bounds(), sf::Color(250, 210, 30));   // objetivo: amarelo

    for (Enemy& e : w.enemies) {                                          // inimigos: NPC.sprite
        if (!e.npc.active) continue;
        const Vector2D pos  = cam.transform_point(e.npc.body.position);
        const AABB     b    = e.npc.bounds();
        const Vector2D size = cam.transform_vector(b.max - b.min);
        e.npc.sprite.setPosition(pos.x, pos.y);
        e.npc.sprite.setScale(size.x, size.y);                            // textura 1x1
        win.draw(e.npc.sprite);
    }

    sf::CircleShape circle;                                               // projéteis: círculos
    for (const Projectile& pr : w.projectiles) {
        const Vector2D pos = cam.transform_point(pr.entity.body.position);
        const float    r   = cam.transform_vector(Vector2D(PROJECTILE_RADIUS, 0.0f)).x;
        circle.setRadius(r);
        circle.setOrigin(r, r);
        circle.setPosition(pos.x, pos.y);
        circle.setFillColor(sf::Color(255, 140, 0));
        win.draw(circle);
    }

    drawBox(win, shape, cam, w.player.bounds(), sf::Color(40, 80, 220));  // jogador: azul
    win.display();
}

} // namespace

int main(int argc, char** argv) {
    const std::string levelPath = (argc > 1) ? argv[1] : "level.csv";

    World world;
    if (!world.map.loadCSV(levelPath)) {
        std::cerr << "Erro: nao foi possivel carregar o nivel '" << levelPath << "'.\n";
        return 1;
    }
    if (world.map.width() < MIN_MAP_W || world.map.height() < MIN_MAP_H) {
        std::cerr << "Erro: o nivel precisa ter pelo menos " << MIN_MAP_W << "x"
                  << MIN_MAP_H << " tiles.\n";
        return 1;
    }

    // Textura 1x1 branca: os sprites dos NPCs viram quadrados coloridos.
    sf::Image image;
    image.create(1, 1, sf::Color::White);
    sf::Texture texture;
    if (!texture.loadFromImage(image)) return 1;

    const BehaviorTree enemyAI = makeEnemyAI();
    resetWorld(world, texture);
    Stats stats;

    sf::RenderWindow window(sf::VideoMode(WINDOW_W, WINDOW_H), "Plataforma");
    window.setFramerateLimit(60);

    sf::Clock clock;
    float accumulator = 0.0f;
    bool  downWasPressed = false;   // para detectar o "apertar" (borda) da seta baixo
    bool  shootQueued    = false;

    while (window.isOpen()) {
        sf::Event event;
        while (window.pollEvent(event)) {
            if (event.type == sf::Event::Closed) window.close();
        }

        const bool left  = sf::Keyboard::isKeyPressed(sf::Keyboard::Left);
        const bool right = sf::Keyboard::isKeyPressed(sf::Keyboard::Right);
        const bool jump  = sf::Keyboard::isKeyPressed(sf::Keyboard::Up);
        const bool down  = sf::Keyboard::isKeyPressed(sf::Keyboard::Down);
        if (down && !downWasPressed) shootQueued = true;   // um disparo por aperto
        downWasPressed = down;

        accumulator += std::min(clock.restart().asSeconds(), 0.25f);
        while (accumulator >= FIXED_DT) {
            const bool shootNow = shootQueued;   // o disparo só é consumido num passo real
            shootQueued = false;
            if (stepWorld(world, enemyAI, stats, left, right, jump, shootNow, FIXED_DT)) {
                ++stats.wins;
                resetWorld(world, texture);
            }
            accumulator -= FIXED_DT;
        }

        render(window, world);
        window.setTitle("Plataforma | Mortes: " + std::to_string(stats.deaths) +
                        " | Inimigos derrotados: " + std::to_string(stats.defeated) +
                        " | Vitorias: " + std::to_string(stats.wins));
    }
    return 0;
}
