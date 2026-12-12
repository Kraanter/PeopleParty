#include "marble_mania_mini_game.h"

// 50 ms (20 fps): the frontend's NETWORK_TICK_MS = 50 interpolates at this rate, keep them matched
MarbleMania_MiniGame::MarbleMania_MiniGame(Game *game) : MiniGame(game, 50 MILLISECONDS) {
    // Initialize map with extended world bounds for much longer procedural maps
    Vector2D worldMin(-400, -300);
    Vector2D worldMax(400, 5000);  // Extended from 800 to 5000 for much longer maps
    float finishLine = 4950.0f; // Finish line near the end of the extended world
    float finishLineOffset = 15.0f; // Offset to require marbles to cross further into finish line

    // The map is generated from pp::rng(), so pp::seed() reproduces it
    map = new MarbleManiaMap(worldMin, worldMax, finishLine, finishLineOffset);

    // Initialize game state
    placementPhaseComplete = false;
    result_duration = 5 SECONDS;
}

MarbleMania_MiniGame::~MarbleMania_MiniGame() {
    delete map;
}

void MarbleMania_MiniGame::on_pause_changed(bool is_paused) {
    // set sended_obstacles to false to resend obstacles on resume
    if (!is_paused) sended_obstacles = false;
}

void MarbleMania_MiniGame::client_resumed(Client* client) {
    MiniGame::client_resumed(client);

    // a reconnected host has no obstacles yet: resend them with the next host update
    if (client == host()) sended_obstacles = false;
}

void MarbleMania_MiniGame::on_start() {
    map->CreatePlayers(game->get_clients());

    // 15 seconds to place marbles
    countdown.start(15 SECONDS);
}

void MarbleMania_MiniGame::process_input(const MiniGamePayloadType *payload, Client *from) {
    switch(payload->gamestatetype()) {
        case GameStateType_MarbleManiaPlayerInput: {
            auto input = payload->gamestatepayload_as_MarbleManiaPlayerInputPayload();
            
            // Handle marble lock-in during placement phase
            if (map->GetCurrentPhase() == GamePhase::PLACEMENT) {
                if (input->lock()) {
                    map->SetPlayerReady(from, true);
                }
            }
            break;
        }
        case GameStateType_JoystickData: {
            auto input = payload->gamestatepayload_as_JoystickDataPayload();
            
            // Handle marble movement during placement phase
            if (map->GetCurrentPhase() == GamePhase::PLACEMENT) {
                float x = input->x_pos();
                float y = -input->y_pos(); // invert Y axis for screen coordinates
                
                // Store the joystick direction; the map applies it as a velocity every update
                map->SetPlayerInput(from, x, y);
            }
            break;
        }
        default:
            break;
    }
}

void MarbleMania_MiniGame::on_tick(int delta_time) {
    float deltaTimeSeconds = delta_time / 1000.0f;

    // Update map
    map->Update(deltaTimeSeconds);

    // Handle placement phase
    if (map->GetCurrentPhase() == GamePhase::PLACEMENT) {
        // Check if all players are ready or time is up
        if (map->AllPlayersReady() || countdown.expired()) {
            map->StartPhysicsSimulation();
            placementPhaseComplete = true;
            // no public timer while the marbles roll (the map ends the race after 90 s)
            countdown.stop();
        }
    }
    
    // Send updates to clients
    send_host_update();
    
    // Send individual updates to players
    for (const auto& pair : map->GetPlayerMarbles()) {
        send_player_update(pair.first);
    }

    // Check if game is finished: the finish stays on screen for 2 seconds before the results
    if (map->GetCurrentPhase() == GamePhase::FINISHED) {
        end_game(2 SECONDS);
        return;
    }
}

void MarbleMania_MiniGame::send_host_update()
{
    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<FBMarbleManiaEntity>> entities;

    // Helper: create FBVec2
    auto make_vec2 = [&](float x, float y) {
        return CreateFBVec2(builder, x, y);
    };

    // --- Player marbles ---
    for (const auto& pair : map->GetPlayerMarbles()) {
        const Client* client = pair.first;
        const MarbleManiaMarble* marble = pair.second.get();
        Vector2D p = marble->GetWorldPosition(); // Use world coordinates for frontend

        // Shape = circle
        auto circle = CreateFBCircle(builder, marble->GetWorldRadius());
        auto pos    = make_vec2(p.x, p.y);
        auto id     = builder.CreateString(marble->GetId());
        auto name   = builder.CreateString(client->name);

        auto entity = CreateFBMarbleManiaEntity(
            builder,
            id,
            FBEntityType::FBEntityType_Marble,
            pos,
            /*rotation=*/0.0f,                 // marbles visually don't need rotation
            /*finished=*/marble->HasFinished(),
            name,
            FBShape::FBShape_FBCircle,         // union type
            circle.Union()                    // union value
        );
        entities.push_back(entity);
    }

    // --- Obstacles (static) ---
    if (!sended_obstacles) {
        sended_obstacles = true;
        // add obstacles only once at start of simulation
        for (const auto& obsPtr : map->GetObstacles()) {
            const auto& obs = *obsPtr;
            Vector2D p = obs.GetWorldPosition(); // Use world coordinates for frontend
    
            flatbuffers::Offset<void> shape_value;
            FBShape shape_type = FBShape::FBShape_NONE;
    
            switch (obs.GetObstacleType()) {
                case ObstacleType::Circle: {
                    float radius = obs.GetWorldWidth() * 0.5f;
                    auto circle = CreateFBCircle(builder, radius);
                    shape_type  = FBShape::FBShape_FBCircle;
                    shape_value = circle.Union();
                    break;
                }
                case ObstacleType::Rectangle: {
                    auto rect = CreateFBRect(builder, obs.GetWorldWidth(), obs.GetWorldHeight());
                    shape_type  = FBShape::FBShape_FBRect;
                    shape_value = rect.Union();
                    break;
                }
                case ObstacleType::Triangle: {
                    // Provide polygon vertices in LOCAL space (pre-rotation) - use world scale
                    auto vertsLocal = obs.GetTriangleWorldLocalVerts();
                    std::vector<flatbuffers::Offset<FBVec2>> vertsFB;
                    vertsFB.reserve(vertsLocal.size());
                    for (auto& v : vertsLocal) {
                        vertsFB.push_back(CreateFBVec2(builder, v.x, v.y));
                    }
                    auto vertsVec = builder.CreateVector(vertsFB);
                    auto poly = CreateFBPoly(builder, vertsVec);
                    shape_type  = FBShape::FBShape_FBPoly;
                    shape_value = poly.Union();
                    break;
                }
            }
    
            auto pos  = make_vec2(p.x, p.y);
            auto id   = builder.CreateString(obs.GetId());
            auto name = builder.CreateString("");   // obstacles don't have names
    
            auto entity = CreateFBMarbleManiaEntity(
                builder,
                id,
                FBEntityType::FBEntityType_Obstacle,
                pos,
                /*rotation=*/obs.GetCurrentRotation(),
                /*finished=*/false,
                name,
                shape_type,
                shape_value
            );
            entities.push_back(entity);
        }
    }

    // --- Host payload ---
    auto entitiesVector = builder.CreateVector(entities);
    auto worldMin = map->GetWorldMin();   // add simple getters if you don't have them yet
    auto worldMax = map->GetWorldMax();

    auto payload = CreateMarbleManiaHostPayload(
        builder,
        entitiesVector,
        static_cast<uint8_t>(map->GetCurrentPhase()),
        countdown.remaining() / 1000.f,
        map->GetFinishLine(),
        CreateFBVec2(builder, worldMin.x, worldMin.y),
        CreateFBVec2(builder, worldMax.x, worldMax.y)
    );

    send(
        [this](Client* client) { return client == host(); },
        builder, payload
    );
}


void MarbleMania_MiniGame::send_player_update(Client *client) {
    flatbuffers::FlatBufferBuilder builder;

    // find the entity for this client
    auto marbleIt = map->GetPlayerMarbles().find(client);
    if (marbleIt == map->GetPlayerMarbles().end()) {
        // Client does not have a marble, skip sending update
        return;
    }

    auto hostPayload = CreateMarbleManiaPlayerPayload(builder, 
        builder.CreateString(marbleIt->second->GetId()),
        static_cast<uint8_t>(map->GetCurrentPhase()),
        countdown.remaining() / 1000.f,
        marbleIt->second->GetWorldPosition().y,  // Use world coordinates
        map->GetFinishLine());

    // Send payload to specific client
    send([client](Client* c) { return c == client; }, builder, hostPayload);
}

void MarbleMania_MiniGame::send_results()
{
    flatbuffers::FlatBufferBuilder builder;
    auto mini_game_result = getMinigameResult();
    
    // Create result pairs
    std::vector<flatbuffers::Offset<FBMarbleManiaResultPair>> results;
    
    for (const auto& pair : mini_game_result) {
        // Find the marble for this client to get timing information
        auto marbleIt = map->GetPlayerMarbles().find(pair.first);
        float timeToFinish = 0.0f;
        bool hasFinished = false;
        
        if (marbleIt != map->GetPlayerMarbles().end()) {
            timeToFinish = marbleIt->second->GetTimeToFinish();
            hasFinished = marbleIt->second->HasFinished();
        }
        
        auto resultPair = CreateFBMarbleManiaResultPair(builder,
            builder.CreateString(pair.first->name),
            pair.second,
            timeToFinish,
            hasFinished);
        results.push_back(resultPair);
    }
    
    // Create the result payload
    auto resultsVector = builder.CreateVector(results);
    auto resultPayload = CreateMarbleManiaResultPayload(builder, resultsVector);

    // Send result to everyone
    send([](Client*) { return true; }, builder, resultPayload);
}

std::vector<std::pair<Client *, int>> MarbleMania_MiniGame::getMinigameResult() {
    return map->GetFinalPlacements();
}