#include "marble_mania_map.h"
#include <algorithm>
#include <sstream>
#include <cmath>

static b2Vec2 toB2(const Vector2D& v){ return b2Vec2(v.x, v.y); }
static Vector2D toV2(const b2Vec2& v){ return Vector2D{v.x, v.y}; }

static constexpr float WALL_RESTITUTION = 0.3f;
static constexpr float MARBLE_RADIUS = 15.0f;
// The band a marble's centre stays in before the drop, below the world's top edge
static constexpr float DROP_ZONE_TOP = 20.0f;
static constexpr float DROP_ZONE_BOTTOM = 120.0f;
// World units per second at full joystick deflection during placement
static constexpr float PLACEMENT_SPEED = 250.0f;

MarbleManiaMap::MarbleManiaMap(const Vector2D& worldMin, const Vector2D& worldMax, float finishLineY, float finishLineOffset)
: world_(b2Vec2(0.0f, 5.0f)) // normal is 9.8, but then the marbles fall too fast
, worldMin_(worldMin)
, worldMax_(worldMax)
, finishLineY_(finishLineY)
, finishLineOffset_(finishLineOffset)
{
    createWorldBounds_();
    generateObstacles_();
}

MarbleManiaMap::~MarbleManiaMap() {
    // world_ owns bodies/joints; obstacle/marble wrappers clean up first
}

void MarbleManiaMap::createWorldBounds_() {
    // Static borders (edge shapes) - convert to physics scale
    Vector2D physicsMin = ToPhysicsCoords(worldMin_);
    Vector2D physicsMax = ToPhysicsCoords(worldMax_);
    
    b2BodyDef bd;
    b2Body* bounds = world_.CreateBody(&bd);

    b2EdgeShape edge;
    b2FixtureDef fd;
    fd.shape = &edge;
    fd.friction = 0.6f;
    fd.restitution = WALL_RESTITUTION;

    // bottom
    edge.SetTwoSided(b2Vec2(physicsMin.x, physicsMax.y), b2Vec2(physicsMax.x, physicsMax.y));
    bounds->CreateFixture(&fd);
    // top
    edge.SetTwoSided(b2Vec2(physicsMin.x, physicsMin.y), b2Vec2(physicsMax.x, physicsMin.y));
    bounds->CreateFixture(&fd);
    // left
    edge.SetTwoSided(b2Vec2(physicsMin.x, physicsMin.y), b2Vec2(physicsMin.x, physicsMax.y));
    bounds->CreateFixture(&fd);
    // right
    edge.SetTwoSided(b2Vec2(physicsMax.x, physicsMin.y), b2Vec2(physicsMax.x, physicsMax.y));
    bounds->CreateFixture(&fd);
}

void MarbleManiaMap::generateObstacles_() {
    // Create map generator
    float marbleRadius = 15.0f;  // Should match marble radius
    MarbleManiaMapGenerator generator(worldMin_.x, worldMax_.x, worldMin_.y, worldMax_.y, marbleRadius);
    
    // Optional: customize generation parameters
    generator.SetObstacleDensity(0.00003f);  // Very sparse obstacle placement
    generator.SetPlatformInterval(1000.0f);   // Platform every 1000 units
    generator.SetMinTilt(0.08f);            // Minimum ~4.5 degrees
    generator.SetMaxTilt(0.35f);            // Maximum ~20 degrees
    
    // Generate obstacles
    auto obstacleInfos = generator.GenerateObstacles();
    
    // Create actual obstacles from the generated info
    for (const auto& info : obstacleInfos) {
        Vector2D physicsPos = ToPhysicsCoords(info.position);
        float physicsWidth = ToPhysicsScale(info.width);
        float physicsHeight = ToPhysicsScale(info.height);
        
        obstacles_.push_back(std::make_unique<MarbleManiaObstacle>(
            world_, info.id, info.type, physicsPos,
            physicsWidth, physicsHeight, info.rotation));
    }
}

void MarbleManiaMap::CreatePlayers(const std::vector<Client*>& clients) {
    marbles_.clear();
    ready_.clear();
    input_.clear();

    std::vector<Client*> players;
    for (Client* c : clients) {
        if (c && !c->isHost) players.push_back(c);
    }
    const int count = static_cast<int>(players.size());
    if (count == 0) return;

    // A grid in the drop zone, so no two marbles start on top of each other: up to 26 marbles
    // fit in a row and 4 rows in the zone's height. The rows are filled evenly and each is centred.
    // Past 104 marbles they overlap, which separateMarbles_() resolves at the drop.
    const float width = worldMax_.x - worldMin_.x;
    const float centreX = (worldMin_.x + worldMax_.x) / 2.0f;
    // At spacing width / n, centred, n marbles neither touch nor pass the walls while n <= width / 2r
    const int perRowMax = static_cast<int>(width / (2.0f * MARBLE_RADIUS)); // 26
    const int rows = std::clamp((count + perRowMax - 1) / perRowMax, 1, 4);

    int idx = 0;
    for (int row = 0; row < rows; ++row) {
        const int inRow = count / rows + (row < count % rows ? 1 : 0);
        // Today's six columns for a small party, tighter as the row fills
        const float spacing = std::min(width / 6.0f, width / static_cast<float>(inRow));
        // One row where a lone row always was; more rows spread over the drop zone's band
        const float y = rows == 1 ? worldMin_.y + 40.0f
                                  : worldMin_.y + DROP_ZONE_TOP + (DROP_ZONE_BOTTOM - DROP_ZONE_TOP) * static_cast<float>(row) / static_cast<float>(rows - 1);
        for (int i = 0; i < inRow; ++i, ++idx) {
            Client* c = players[idx];
            const float x = centreX + (static_cast<float>(i) - static_cast<float>(inRow - 1) / 2.0f) * spacing;

            std::stringstream ss; ss << "marble_" << (idx + 1);
            Vector2D physicsPos = ToPhysicsCoords(Vector2D{x, y});
            marbles_[c] = std::make_unique<MarbleManiaMarble>(world_, ss.str(), physicsPos, ToPhysicsScale(MARBLE_RADIUS));
            ready_[c] = false;
            input_[c] = Vector2D{0.0f, 0.0f};
        }
    }
}

Vector2D MarbleManiaMap::clampToDropZone_(const Vector2D& p) const {
    // Horizontal band near the top; adjust to taste
    float minY = worldMin_.y + DROP_ZONE_TOP;
    float maxY = worldMin_.y + DROP_ZONE_BOTTOM;
    Vector2D out = p;
    out.x = std::max(worldMin_.x + MARBLE_RADIUS, std::min(worldMax_.x - MARBLE_RADIUS, out.x));
    out.y = std::max(minY, std::min(maxY, out.y));
    return out;
}

void MarbleManiaMap::SetPlayerInput(Client* client, float x, float y) {
    if (phase_ != GamePhase::PLACEMENT) return;
    auto it = input_.find(client);
    if (it == input_.end()) return;

    it->second = Vector2D{std::max(-1.0f, std::min(1.0f, x)), std::max(-1.0f, std::min(1.0f, y))};
}

void MarbleManiaMap::applyPlacementInput_(float dt) {
    // Joystick direction applied as a velocity every tick, so holding the stick keeps the marble
    // moving at a steady speed (the joystick only sends new input while the finger moves).
    for (auto& [client, input] : input_) {
        if (input.x == 0.0f && input.y == 0.0f) continue;
        auto ready = ready_.find(client);
        if (ready != ready_.end() && ready->second) continue;
        auto it = marbles_.find(client);
        if (it == marbles_.end()) continue;

        Vector2D cur = ToWorldCoords(it->second->GetPosition());
        Vector2D next { cur.x + input.x * PLACEMENT_SPEED * dt, cur.y + input.y * PLACEMENT_SPEED * dt };
        it->second->Teleport(ToPhysicsCoords(clampToDropZone_(next)));
    }
}

void MarbleManiaMap::SetPlayerReady(Client* client, bool ready) {
    if (phase_ != GamePhase::PLACEMENT) return;
    auto it = ready_.find(client);
    if (it != ready_.end()) it->second = ready;

    // Locking in unmounts the phone's joystick without a release event, so stop the marble here
    auto input = input_.find(client);
    if (ready && input != input_.end()) input->second = Vector2D{0.0f, 0.0f};
}

bool MarbleManiaMap::AllPlayersReady() const {
    if (ready_.empty()) return false;
    for (const auto& kv : ready_) {
        if (!kv.second) return false;
    }
    return true;
}

void MarbleManiaMap::separateMarbles_() {
    // Marbles may overlap freely during placement. Left to Box2D, that overlap is resolved in a
    // single solver step once gravity turns on, which can shove a marble that touches a side wall
    // straight through the thin edge shape. Spread overlapping marbles apart here instead, clamped
    // to the drop zone, so the simulation starts from a non-overlapping state.
    std::vector<MarbleManiaMarble*> marbles;
    std::vector<Vector2D> positions; // world coords
    for (auto& kv : marbles_) {
        marbles.push_back(kv.second.get());
        positions.push_back(kv.second->GetWorldPosition());
    }
    if (marbles.size() < 2) return;

    const float minDistance = marbles[0]->GetWorldRadius() * 2.0f;
    const float tolerance = 0.01f;
    const int maxIterations = 32;

    for (int iteration = 0; iteration < maxIterations; ++iteration) {
        bool moved = false;
        for (size_t i = 0; i < positions.size(); ++i) {
            for (size_t j = i + 1; j < positions.size(); ++j) {
                float dx = positions[j].x - positions[i].x;
                float dy = positions[j].y - positions[i].y;
                float distance = std::sqrt(dx * dx + dy * dy);
                if (distance >= minDistance - tolerance) continue;

                // Coinciding centres have no direction to push along: split them along an angle that
                // differs per marble (the golden angle), so a stack spreads in every direction, not
                // only sideways along one row
                const float angle = 2.39996323f * static_cast<float>(j);
                float nx = std::cos(angle);
                float ny = std::sin(angle);
                if (distance > 0.001f) {
                    nx = dx / distance;
                    ny = dy / distance;
                }

                float push = (minDistance - distance) / 2.0f;
                positions[i].x -= nx * push;
                positions[i].y -= ny * push;
                positions[j].x += nx * push;
                positions[j].y += ny * push;
                moved = true;
            }
        }

        // Marbles pushed against a wall get clamped there, so the others keep moving inwards
        for (auto& position : positions) {
            position = clampToDropZone_(position);
        }

        if (!moved) break;
    }

    for (size_t i = 0; i < marbles.size(); ++i) {
        marbles[i]->Teleport(ToPhysicsCoords(positions[i]));
    }
}

void MarbleManiaMap::keepMarblesInBounds_() {
    // Safety net: whatever happens in the solver, a marble's centre never ends up beyond a side
    // wall, so it can't fall down outside the map.
    Vector2D physicsMin = ToPhysicsCoords(worldMin_);
    Vector2D physicsMax = ToPhysicsCoords(worldMax_);
    for (auto& kv : marbles_) {
        auto& marble = *kv.second;
        if (marble.HasFinished()) continue;
        marble.ClampX(physicsMin.x + marble.GetRadius(), physicsMax.x - marble.GetRadius(), WALL_RESTITUTION);
    }
}

void MarbleManiaMap::StartPhysicsSimulation() {
    if (phase_ != GamePhase::PLACEMENT) return;

    separateMarbles_();

    for (auto& kv : marbles_) {
        kv.second->EnableGravity(true);
        if (auto* b = kv.second->GetBody()) b->SetAwake(true);
    }

    phase_ = GamePhase::SIMULATION;
    simTime_ = 0.0f;
}

bool MarbleManiaMap::everyoneFinished_() const {
    for (const auto& kv : marbles_) {
        if (!kv.second->HasFinished()) return false;
    }
    return true;
}

void MarbleManiaMap::computeFinalPlacements_() {
    struct Row { Client* c; bool finished; float t; float y; };
    std::vector<Row> rows; rows.reserve(marbles_.size());

    for (const auto& kv : marbles_) {
        Client* c = kv.first;
        const auto& m = *kv.second;
        rows.push_back(Row{ c, m.HasFinished(), m.GetTimeToFinish(), m.GetWorldPosition().y });
    }

    // Stable, over rows in client_id order (marbles_ is ClientIdLess-ordered): marbles that tie
    // (same finish tick) keep that order on every run and every standard library
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b){
        if (a.finished != b.finished) return a.finished > b.finished; // finished first
        if (a.finished) return a.t < b.t;                             // faster is better
        return a.y > b.y;                                             // farther down
    });

    finalPlacements_.clear();
    int rank = 1;
    for (auto& r : rows) {
        finalPlacements_.push_back({ r.c, rank++ });
    }
}

void MarbleManiaMap::Update(float dt) {
    // Static obstacles need no per-frame work
    if (phase_ == GamePhase::PLACEMENT) {
        applyPlacementInput_(dt);
    }
    world_.Step(dt, /*velocityIterations=*/10, /*positionIterations=*/8);
    keepMarblesInBounds_();
    simTime_ += dt;

    if (phase_ == GamePhase::SIMULATION) {
        // Finish line check (y increases downward) - convert to world coords for comparison
        // Use finish line + offset so marbles must cross further into the finish line
        float physicsFinishLine = ToPhysicsScale(finishLineY_ + finishLineOffset_);
        for (auto& kv : marbles_) {
            auto& m = *kv.second;
            if (!m.HasFinished() && m.GetPosition().y >= physicsFinishLine) {
                m.MarkFinished(simTime_);
            }
        }
        if (everyoneFinished_() || simTime_ >= maxSimTime_) {
            computeFinalPlacements_();
            phase_ = GamePhase::FINISHED;
        }
    }
}

// Helper functions for coordinate scaling
Vector2D MarbleManiaMap::ToPhysicsCoords(const Vector2D& worldCoords) const {
    return Vector2D{worldCoords.x / PHYSICS_SCALE, worldCoords.y / PHYSICS_SCALE};
}

Vector2D MarbleManiaMap::ToWorldCoords(const Vector2D& physicsCoords) const {
    return Vector2D{physicsCoords.x * PHYSICS_SCALE, physicsCoords.y * PHYSICS_SCALE};
}

float MarbleManiaMap::ToPhysicsScale(float worldValue) const {
    return worldValue / PHYSICS_SCALE;
}

float MarbleManiaMap::ToWorldScale(float physicsValue) const {
    return physicsValue * PHYSICS_SCALE;
}
