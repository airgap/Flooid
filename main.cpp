#include "raylib.h"
#include "rlgl.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <iostream>
#include <string>
#include <map>

const int GRID_SIZE = 140; 
const int CELL_SIZE = 5;
const int SCREEN_SIZE = GRID_SIZE * CELL_SIZE;
const int MAX_BULLETS = 250;

enum GameState { LOBBY, PLAYING, LEVEL_UP, GAME_OVER, VICTORY };
enum WeaponType { REPEATER = 0, RAILGUN = 1, MORTAR = 2 };
enum CardType { MULTISHOT, HIGH_PRESSURE, REACTIVE_SHELLS, BOILING_WAKE };

struct WeaponData { WeaponType type; int tier; int count; bool equipped; };
struct Card { CardType type; std::string name; std::string desc; };
struct Cell { float water, terrain, flash; };
struct Bullet { Vector2 pos, prevPos, vel; float power, radius; bool active; bool isMortar; float timer; WeaponType wType; };

std::map<WeaponType, WeaponData> inventory = {
    {REPEATER, {REPEATER, 1, 4, true}}, 
    {RAILGUN, {RAILGUN, 1, 1, false}}, 
    {MORTAR, {MORTAR, 1, 2, false}}
};

Sound sndRepeater = {0}, sndRailgun = {0}, sndMortar = {0}, sndImpact = {0}, sndLevelUp = {0};
bool audioReady = false;

Wave GenerateBeep(float freq, float duration, float volume) {
    int sampleRate = 44100;
    int frameCount = (int)(sampleRate * duration);
    Wave wave = { 0 };
    wave.frameCount = frameCount;
    wave.sampleRate = sampleRate;
    wave.sampleSize = 16;
    wave.channels = 1;
    wave.data = RL_MALLOC(frameCount * sizeof(short));
    if (!wave.data) return wave;
    short *d = (short *)wave.data;
    for (int i = 0; i < frameCount; i++) {
        float t = (float)i / sampleRate;
        float envelope = 1.0f - (float)i / frameCount;
        d[i] = (short)(sinf(2.0f * PI * freq * t) * 28000.0f * volume * envelope);
    }
    return wave;
}

Wave GenerateNoise(float duration, float volume) {
    int sampleRate = 44100;
    int frameCount = (int)(sampleRate * duration);
    Wave wave = { 0 };
    wave.frameCount = frameCount;
    wave.sampleRate = sampleRate;
    wave.sampleSize = 16;
    wave.channels = 1;
    wave.data = RL_MALLOC(frameCount * sizeof(short));
    if (!wave.data) return wave;
    short *d = (short *)wave.data;
    for (int i = 0; i < frameCount; i++) {
        float envelope = 1.0f - (float)i / frameCount;
        d[i] = (short)((float)GetRandomValue(-28000, 28000) * volume * envelope);
    }
    return wave;
}

void InitGenerativeSFX() {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;
    Wave w;
    w = GenerateBeep(880, 0.05f, 0.3f); if(w.data) { sndRepeater = LoadSoundFromWave(w); UnloadWave(w); }
    w = GenerateBeep(220, 0.12f, 0.5f); if(w.data) { sndRailgun = LoadSoundFromWave(w); UnloadWave(w); }
    w = GenerateNoise(0.15f, 0.4f); if(w.data) { sndMortar = LoadSoundFromWave(w); UnloadWave(w); }
    w = GenerateNoise(0.02f, 0.15f); if(w.data) { sndImpact = LoadSoundFromWave(w); UnloadWave(w); }
    w = GenerateBeep(660, 0.3f, 0.3f); if(w.data) { sndLevelUp = LoadSoundFromWave(w); UnloadWave(w); }
    audioReady = true;
}

void PlaySFX(Sound s) {
    if (!audioReady || s.frameCount <= 0) return;
    SetSoundPitch(s, 0.95f + (float)GetRandomValue(0, 10)/100.0f);
    PlaySound(s);
}

class FluidSim {
public:
    Cell grid[GRID_SIZE * GRID_SIZE];
    Cell next_grid[GRID_SIZE * GRID_SIZE];
    float timer = 0;

    FluidSim() { Reset(); }
    void Reset() { for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) grid[i] = {0,0,0}; timer=0; }
    inline int idx(int x, int y) {
        int tx = (x < 0) ? 0 : (x >= GRID_SIZE ? GRID_SIZE - 1 : x);
        int ty = (y < 0) ? 0 : (y >= GRID_SIZE ? GRID_SIZE - 1 : y);
        return ty * GRID_SIZE + tx;
    }

    float GetWaterInterpolated(float x, float y) {
        int x0 = (int)x; int y0 = (int)y;
        if (x0 < 0 || x0 >= GRID_SIZE - 1 || y0 < 0 || y0 >= GRID_SIZE - 1) return 0;
        float sx = x - (float)x0; float sy = y - (float)y0;
        float v0 = grid[y0 * GRID_SIZE + x0].water;
        float v1 = grid[y0 * GRID_SIZE + (x0 + 1)].water;
        float v2 = grid[(y0 + 1) * GRID_SIZE + x0].water;
        float v3 = grid[(y0 + 1) * GRID_SIZE + (x0 + 1)].water;
        return v0*(1-sx)*(1-sy) + v1*sx*(1-sy) + v2*(1-sx)*sy + v3*sx*sy;
    }

    void AddDensity(int x, int y, float amt, int r) {
        bool hitSomething = false;
        for(int dy=-r; dy<=r; dy++) for(int dx=-r; dx<=r; dx++) {
            int tx = x + dx; int ty = y + dy;
            if (tx >= 0 && tx < GRID_SIZE && ty >= 0 && ty < GRID_SIZE) {
                int i = ty * GRID_SIZE + tx;
                float d = std::sqrt((float)(dx*dx + dy*dy));
                if (d <= (float)r) {
                    if (grid[i].water > 0.1f) hitSomething = true;
                    grid[i].water = std::max(0.0f, grid[i].water + amt / (1.0f + d));
                    if (amt < 0) grid[i].flash = 0.4f;
                }
            }
        }
        if (amt < 0 && hitSomething) PlaySFX(sndImpact);
    }

    void Update(float dt) {
        timer += dt;
        if (timer < 115.0f) {
            int drops = 1 + (int)(timer / 40.0f);
            for(int i=0; i<drops; i++) {
                int rx = GetRandomValue(10, GRID_SIZE-11);
                int ry = GetRandomValue(10, GRID_SIZE-11);
                AddDensity(rx, ry, 25.0f, 10);
                grid[idx(rx, ry)].flash = 1.0f;
            }
        }
        for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) next_grid[i] = grid[i];
        for(int y=0; y<GRID_SIZE; y++) {
            for(int x=0; x<GRID_SIZE; x++) {
                int me = y * GRID_SIZE + x;
                float w = grid[me].water;
                if(w < 0.001f) continue;
                int nx_coords[] = {x+1, x-1, x, x};
                int ny_coords[] = {y, y, y+1, y-1};
                for(int k=0; k<4; k++) {
                    int tx = nx_coords[k], ty = ny_coords[k];
                    if(tx>=0 && tx<GRID_SIZE && ty>=0 && ty<GRID_SIZE) {
                        int ni = ty*GRID_SIZE + tx;
                        float h_diff = w - grid[ni].water;
                        if(h_diff > 0.001f) {
                            float flow = h_diff * dt * 12.0f;
                            if(grid[ni].water < 0.2f && w < 1.5f) flow *= 0.02f; 
                            flow = std::min(flow, w * 0.35f);
                            next_grid[me].water -= flow; next_grid[ni].water += flow;
                        }
                    }
                }
            }
        }
        for (int i = 0; i < GRID_SIZE * GRID_SIZE; i++) {
            next_grid[i].flash *= 0.7f;
            next_grid[i].water = std::clamp(next_grid[i].water, 0.0f, 15.0f);
            grid[i] = next_grid[i];
        }
    }
};

class Hero {
public:
    Vector2 pos;
    float health = 100.0f;
    float xp = 0.0f;
    int level = 1;
    Bullet bullets[MAX_BULLETS];
    float fireTimers[3] = {0, 0, 0};
    int multishot = 0;
    float pressureMult = 1.0f;
    bool reactive = false;
    bool boilingWake = false;

    Hero() { Reset(); }
    void Reset() {
        pos = {SCREEN_SIZE/2.0f, SCREEN_SIZE/2.0f}; health=100; xp=0; level=1;
        multishot=0; pressureMult=1.0f; reactive=false; boilingWake=false;
        for(int i=0; i<MAX_BULLETS; i++) bullets[i].active = false;
        for(int i=0; i<3; i++) fireTimers[i] = 0;
    }

    void Update(FluidSim& sim, float dt) {
        float speed = 250.0f;
        if (IsKeyDown(KEY_W)) pos.y -= speed * dt;
        if (IsKeyDown(KEY_S)) pos.y += speed * dt;
        if (IsKeyDown(KEY_A)) pos.x -= speed * dt;
        if (IsKeyDown(KEY_D)) pos.x += speed * dt;

        for (int wIdx = 0; wIdx < 3; wIdx++) {
            WeaponType wType = (WeaponType)wIdx;
            if (inventory.find(wType) == inventory.end() || !inventory[wType].equipped) continue;

            fireTimers[wIdx] -= dt;
            if (fireTimers[wIdx] <= 0) {
                float maxW = 0.1f; int tx=-1, ty=-1;
                int hx=(int)(pos.x/CELL_SIZE), hy=(int)(pos.y/CELL_SIZE);
                for(int dy=-60; dy<=60; dy+=4) for(int dx=-60; dx<=60; dx+=4) {
                    int nx = hx+dx; int ny = hy+dy;
                    if(nx>=0 && nx<GRID_SIZE && ny>=0 && ny<GRID_SIZE) {
                        float w = sim.grid[ny*GRID_SIZE+nx].water;
                        if(w > maxW) { maxW=w; tx=nx; ty=ny; }
                    }
                }
                if(tx != -1) {
                    Vector2 tPos = {(float)tx*CELL_SIZE, (float)ty*CELL_SIZE};
                    Vector2 dir = {tPos.x-pos.x, tPos.y-pos.y};
                    float d = std::sqrt(dir.x*dir.x + dir.y*dir.y);
                    if (d > 0.1f) {
                        dir = {dir.x/d, dir.y/d};
                        float bSpeed = (wType == RAILGUN) ? 2200 : 1200;
                        float rate = (wType == REPEATER) ? 0.06f : (wType == RAILGUN ? 0.7f : 1.1f);
                        float dmg = (wType == REPEATER) ? 10.0f : 35.0f;
                        dmg *= (1.0f + (inventory[wType].tier - 1) * 0.5f) * pressureMult;
                        
                        if (wType == REPEATER) PlaySFX(sndRepeater);
                        else if (wType == RAILGUN) PlaySFX(sndRailgun);
                        else if (wType == MORTAR) PlaySFX(sndMortar);

                        for(int s=0; s<=multishot; s++) {
                            for(int i=0; i<MAX_BULLETS; i++) if(!bullets[i].active) {
                                float spread = (s - multishot/2.0f) * 0.15f;
                                bullets[i] = {pos, pos, {(dir.x+spread)*bSpeed, (dir.y-spread)*bSpeed}, dmg, (float)(wType==MORTAR ? 35 : 10), true, (wType==MORTAR), 0, wType};
                                break;
                            }
                        }
                        fireTimers[wIdx] = rate;
                    }
                }
            }
        }

        for(int i=0; i<MAX_BULLETS; i++) if(bullets[i].active) {
            bullets[i].prevPos = bullets[i].pos;
            bullets[i].pos.x += bullets[i].vel.x*dt; bullets[i].pos.y += bullets[i].vel.y*dt;
            if(bullets[i].isMortar) bullets[i].timer += dt;
            int gx = (int)(bullets[i].pos.x/CELL_SIZE), gy = (int)(bullets[i].pos.y/CELL_SIZE);
            if (gx < 0 || gx >= GRID_SIZE || gy < 0 || gy >= GRID_SIZE) bullets[i].active = false;
            else if (sim.grid[gy*GRID_SIZE+gx].water > 0.1f) {
                sim.AddDensity(gx, gy, -bullets[i].power, (int)bullets[i].radius);
                xp += 25.0f; bullets[i].active=false;
            }
        }
        int midx = std::clamp((int)(pos.x/CELL_SIZE), 0, GRID_SIZE-1) + std::clamp((int)(pos.y/CELL_SIZE), 0, GRID_SIZE-1)*GRID_SIZE;
        if(sim.grid[midx].water > 1.2f) health -= 75.0f * dt;
        pos.x = std::clamp(pos.x, 10.0f, (float)SCREEN_SIZE-10.0f);
        pos.y = std::clamp(pos.y, 10.0f, (float)SCREEN_SIZE-10.0f);
    }

    void Draw() {
        for(int i=0; i<MAX_BULLETS; i++) if(bullets[i].active) {
            DrawLineEx(bullets[i].prevPos, bullets[i].pos, 3.0f, ORANGE);
            DrawLineEx(bullets[i].prevPos, bullets[i].pos, 1.0f, WHITE);
        }
        DrawCircleV(pos, 14, SKYBLUE);
        DrawCircleLinesV(pos, 16, WHITE);
    }
};

int main() {
    InitWindow(SCREEN_SIZE, SCREEN_SIZE, "TIDEBREAKER");
    SetTargetFPS(60);
    InitGenerativeSFX();
    
    FluidSim sim; Hero hero; GameState state = LOBBY;
    std::vector<Card> hand;
    std::vector<Card> deck = {
        {MULTISHOT, "Triple Stream", "Fire +1 additional projectile."},
        {HIGH_PRESSURE, "High Pressure", "+25% Evaporation Power."},
        {BOILING_WAKE, "Boiling Wake", "Leave a trail of steam."},
        {REACTIVE_SHELLS, "Reactive", "Bullets split on impact."}
    };

    Image fluidImage = GenImageColor(GRID_SIZE, GRID_SIZE, (Color){0,0,0,0});
    Texture2D fluidTexture = LoadTextureFromImage(fluidImage);
    SetTextureFilter(fluidTexture, TEXTURE_FILTER_BILINEAR);
    std::vector<Color> pixels(GRID_SIZE * GRID_SIZE, (Color){0,0,0,0});

    int heartbeat = 0;
    while(!WindowShouldClose()) {
        if (heartbeat++ % 60 == 0) std::cerr << "HEARTBEAT: State=" << state << " Frame=" << heartbeat << std::endl;
        float dt = std::min(GetFrameTime(), 0.1f);
        if(state == LOBBY) {
            BeginDrawing(); ClearBackground({20,20,30,255});
            DrawText("HANGAR", 20, 20, 40, GOLD);
            const char* names[] = {"REPEATER", "RAILGUN", "MORTAR"};
            for(int i=0; i<3; i++) {
                WeaponType t = (WeaponType)i;
                if (inventory.find(t) == inventory.end()) continue;
                Color col = inventory[t].equipped ? ORANGE : GRAY;
                Rectangle r = {20.0f, 100.0f + (float)i*80.0f, 300.0f, 60.0f};
                DrawRectangleRec(r, col);
                DrawText(TextFormat("%s (T%d) [%s]", names[i], inventory[t].tier, inventory[t].equipped ? "ACTIVE" : "OFF"), 30, (int)r.y+10, 20, WHITE);
                if(inventory[t].count >= 3) {
                    Rectangle mr = {340.0f, r.y, 100.0f, 60.0f}; DrawRectangleRec(mr, GREEN);
                    DrawText("MERGE", 355, (int)mr.y+20, 20, BLACK);
                    if(IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), mr)) {
                        inventory[t].count -= 3; inventory[t].tier++;
                    }
                }
                if(IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), r)) {
                    inventory[t].equipped = !inventory[t].equipped;
                }
            }
            Rectangle dr = {20.0f, (float)SCREEN_SIZE-80, 200.0f, 60.0f}; DrawRectangleRec(dr, SKYBLUE);
            DrawText("DEPLOY", 60, SCREEN_SIZE-60, 30, WHITE);
            if(IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), dr)) { state = PLAYING; sim.Reset(); hero.Reset(); }
            EndDrawing();
        } else if(state == PLAYING) {
            sim.Update(dt); hero.Update(sim, dt);
            float xpNeeded = hero.level * 1500.0f;
            if(hero.xp >= xpNeeded) { 
                hero.xp -= xpNeeded; hero.level++; state = LEVEL_UP; hand.clear(); 
                for(int i=0; i<3; i++) hand.push_back(deck[GetRandomValue(0, (int)deck.size()-1)]); 
                PlaySFX(sndLevelUp);
            }
            if(hero.health <= 0) state = GAME_OVER;
            if(sim.timer >= 120.0f) { for(auto& pair : inventory) if(pair.second.equipped) pair.second.count++; state = VICTORY; }
            
            for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) {
                float w = std::max(0.0f, sim.grid[i].water);
                if(w > 0.05f) {
                    float logW = log1pf(w);
                    float alpha = std::clamp(logW * 40.0f, 10.0f, 80.0f);
                    float depthF = std::clamp(logW * 0.4f, 0.0f, 1.0f);
                    pixels[i].r = (unsigned char)std::clamp(0 * (1.0f - depthF), 0.0f, 255.0f);
                    pixels[i].g = (unsigned char)std::clamp(80 * (1.0f - depthF), 0.0f, 255.0f);
                    pixels[i].b = (unsigned char)std::clamp(200 * (1.0f - depthF) + 100 * depthF, 0.0f, 255.0f);
                    pixels[i].a = (unsigned char)alpha;
                    if(sim.grid[i].flash > 0.05f) {
                        float f = std::clamp(sim.grid[i].flash, 0.0f, 1.0f);
                        pixels[i].r = (unsigned char)std::min(255, (int)(pixels[i].r + f * 150));
                        pixels[i].g = (unsigned char)std::min(255, (int)(pixels[i].g + f * 200));
                        pixels[i].b = (unsigned char)std::min(255, (int)(pixels[i].b + f * 255));
                    }
                } else pixels[i] = (Color){0,0,0,0};
            }
            UpdateTexture(fluidTexture, pixels.data());

            BeginDrawing(); ClearBackground({5, 5, 15, 255});
            
            for(int i=0; i<=SCREEN_SIZE; i += 40) {
                rlBegin(RL_LINES);
                for(int j=0; j<SCREEN_SIZE; j += 4) {
                    float gx = (float)i/CELL_SIZE; float gy = (float)j/CELL_SIZE;
                    float gx_n = (float)i/CELL_SIZE; float gy_n = (float)(j+4)/CELL_SIZE;
                    float nx=0, ny=0, nx_n=0, ny_n=0;
                    if(gx > 2 && gx < GRID_SIZE-3 && gy > 2 && gy < GRID_SIZE-3) {
                        nx = (sim.GetWaterInterpolated(gx+2, gy) - sim.GetWaterInterpolated(gx-2, gy)) * 2.5f; // VERY LOW IOR
                        ny = (sim.GetWaterInterpolated(gx, gy+2) - sim.GetWaterInterpolated(gx, gy-2)) * 2.5f;
                        nx_n = (sim.GetWaterInterpolated(gx_n+2, gy_n) - sim.GetWaterInterpolated(gx_n-2, gy_n)) * 2.5f;
                        ny_n = (sim.GetWaterInterpolated(gx_n, gy_n+2) - sim.GetWaterInterpolated(gx_n, gy_n-2)) * 2.5f;
                    }
                    rlColor4ub(0, 100, 200, 40);
                    rlVertex2f(i + nx, j + ny);
                    rlVertex2f(i + nx_n, j + 4 + ny_n);
                }
                rlEnd();
            }
            for(int j=0; j<=SCREEN_SIZE; j += 40) {
                rlBegin(RL_LINES);
                for(int i=0; i<SCREEN_SIZE; i += 4) {
                    float gx = (float)i/CELL_SIZE; float gy = (float)j/CELL_SIZE;
                    float gx_n = (float)(i+4)/CELL_SIZE; float gy_n = (float)j/CELL_SIZE;
                    float nx=0, ny=0, nx_n=0, ny_n=0;
                    if(gx > 2 && gx < GRID_SIZE-3 && gy > 2 && gy < GRID_SIZE-3) {
                        nx = (sim.GetWaterInterpolated(gx+2, gy) - sim.GetWaterInterpolated(gx-2, gy)) * 2.5f;
                        ny = (sim.GetWaterInterpolated(gx, gy+2) - sim.GetWaterInterpolated(gx, gy-2)) * 2.5f;
                        nx_n = (sim.GetWaterInterpolated(gx_n+2, gy_n) - sim.GetWaterInterpolated(gx_n-2, gy_n)) * 2.5f;
                        ny_n = (sim.GetWaterInterpolated(gx_n, gy_n+2) - sim.GetWaterInterpolated(gx_n, gy_n-2)) * 2.5f;
                    }
                    rlColor4ub(0, 100, 200, 40);
                    rlVertex2f(i + nx, j + ny);
                    rlVertex2f(i + 4 + nx_n, j + ny_n);
                }
                rlEnd();
            }

            rlSetBlendMode(RL_BLEND_ADDITIVE);
            DrawTextureEx(fluidTexture, {0,0}, 0, (float)CELL_SIZE, WHITE);
            rlSetBlendMode(RL_BLEND_ALPHA);
            hero.Draw();
            
            DrawRectangle(0,0,SCREEN_SIZE,40,{0,0,0,180});
            DrawRectangle(0,40,(int)(SCREEN_SIZE * (hero.xp / xpNeeded)), 5, GOLD);
            DrawRectangle(SCREEN_SIZE-210, 10, 200, 20, RED);
            DrawRectangle(SCREEN_SIZE-210, 10, (int)(std::clamp(hero.health, 0.0f, 100.0f) * 2.0f), 20, LIME);
            
            DrawText(TextFormat("LVL %d | TIME: %.0f", hero.level, 120-sim.timer), 10, 10, 20, GOLD);
            EndDrawing();
        } else if(state == LEVEL_UP) {
            BeginDrawing(); DrawRectangle(0,0,SCREEN_SIZE,SCREEN_SIZE,{0,0,0,200});
            DrawText("SYSTEM UPGRADE", 50, 50, 40, GREEN);
            for(int i=0; i<3; i++) {
                Rectangle r = {50.0f, 150.0f + (float)i*120.0f, (float)SCREEN_SIZE-100, 100.0f};
                DrawRectangleRec(r, {30,30,40,255}); DrawRectangleLinesEx(r, 2, GREEN);
                DrawText(hand[i].name.c_str(), 70, (int)r.y+10, 30, WHITE);
                if(IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), r)) {
                    if(hand[i].type == MULTISHOT) hero.multishot++;
                    if(hand[i].type == HIGH_PRESSURE) hero.pressureMult += 0.25f;
                    if(hand[i].type == BOILING_WAKE) hero.boilingWake = true;
                    if(hand[i].type == REACTIVE_SHELLS) hero.reactive = true;
                    state = PLAYING;
                }
            }
            EndDrawing();
        } else {
            BeginDrawing(); ClearBackground(BLACK);
            DrawText((state==VICTORY)?"MISSION COMPLETE":"CRITICAL FAILURE", 50, SCREEN_SIZE/2 - 50, 40, (state==VICTORY)?GOLD:RED);
            DrawText("CLICK TO RETURN TO HANGAR", 80, SCREEN_SIZE/2 + 60, 20, GRAY);
            if(IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) state = LOBBY;
            EndDrawing();
        }
    }
    if (audioReady) CloseAudioDevice();
    CloseWindow(); return 0;
}
