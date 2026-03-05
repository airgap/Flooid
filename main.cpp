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

enum GameState { LOBBY, PLAYING, LEVEL_UP, GAME_OVER, VICTORY, SUMMONING };
enum WeaponType { REPEATER = 0, RAILGUN = 1, MORTAR = 2 };
enum Rarity { COMMON, RARE, EPIC, LEGENDARY };
enum CardType { MULTISHOT, HIGH_PRESSURE, THERMAL_SHOCK, BOILING_WAKE, MAGNETISM, REINFORCED_HULL, SPEED_BOOST, SENSORY_RANGE, AUTO_REPAIR, PLATING, OVERCLOCKED, NANO_MAGNETS };
enum CardTarget { TARGET_FRAME, TARGET_REPEATER, TARGET_RAILGUN, TARGET_MORTAR };

struct WeaponMod {
    int extraMultishot = 0;
    float damageMult = 1.0f;
    float fireRateMult = 1.0f;
    float radiusMult = 1.0f;
};

struct WeaponData { WeaponType type; int tier; int count; bool equipped; Rarity rarity; };
struct Card { CardType type; std::string name; std::string desc; CardTarget target; };
struct Cell { float water, terrain, flash; };
struct Bullet { Vector2 pos, prevPos, vel; float power, radius; bool active; bool isMortar; float timer; WeaponType wType; };
struct XPShard { Vector2 pos; float timer; bool active; float value; };
struct Droplet { Vector2 pos; float z; bool active; };

int nanoCredits = 500;
std::map<WeaponType, WeaponData> inventory = {
    {REPEATER, {REPEATER, 1, 1, true, COMMON}}, 
    {RAILGUN, {RAILGUN, 1, 0, false, COMMON}}, 
    {MORTAR, {MORTAR, 1, 0, false, COMMON}}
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
    std::vector<XPShard> shards;
    std::vector<Droplet> droplets;
    float timer = 0;

    FluidSim() { Reset(); }
    void Reset() { 
        for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) grid[i] = {0,0,0}; 
        shards.clear();
        droplets.clear();
        timer=0; 
    }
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

    void SpawnShard(int x, int y, float value, int chance) {
        if(GetRandomValue(0, 100) < chance) {
            for(auto& s : shards) if(!s.active) {
                s = {(Vector2){(float)x*CELL_SIZE, (float)y*CELL_SIZE}, 0, true, value};
                return;
            }
            shards.push_back({(Vector2){(float)x*CELL_SIZE, (float)y*CELL_SIZE}, 0, true, value});
        }
    }

    void AddDensity(int x, int y, float amt, int r) {
        bool hitSomething = false;
        float densityCleared = 0.0f;
        for(int dy=-r; dy<=r; dy++) for(int dx=-r; dx<=r; dx++) {
            int tx = x + dx; int ty = y + dy;
            if (tx >= 0 && tx < GRID_SIZE && ty >= 0 && ty < GRID_SIZE) {
                int i = ty * GRID_SIZE + tx;
                float d = std::sqrt((float)(dx*dx + dy*dy));
                if (d <= (float)r) {
                    if (grid[i].water > 0.1f) {
                        hitSomething = true;
                        densityCleared += std::min(grid[i].water, -amt / (1.0f + d));
                    }
                    grid[i].water = std::max(0.0f, grid[i].water + amt / (1.0f + d));
                    if (amt < 0) {
                        grid[i].flash = 0.4f;
                    }
                }
            }
        }
        if (amt < 0 && hitSomething) {
            PlaySFX(sndImpact);
            int spawnChance = (int)(densityCleared * 4.0f);
            float shardValue = 10.0f * (1.0f + log1pf(densityCleared * 0.5f));
            SpawnShard(x, y, shardValue, std::clamp(spawnChance, 3, 100));
            if (densityCleared > 3.0f) SpawnShard(x+1, y+1, shardValue*0.5f, 15);
        }
    }

    void Update(float dt, Vector2 heroPos) {
        timer += dt;
        if (timer < 115.0f) {
            int spawnCount = 1 + (int)(timer / 40.0f);
            if (GetRandomValue(0, 100) < 18) {
                for(int i=0; i<spawnCount; i++) {
                    int rx = GetRandomValue(10, GRID_SIZE-11);
                    int ry = GetRandomValue(10, GRID_SIZE-11);
                    bool found = false;
                    for(auto& d : droplets) if(!d.active) {
                        d = {(Vector2){(float)rx*CELL_SIZE, (float)ry*CELL_SIZE}, 400.0f, true};
                        found = true; break;
                    }
                    if(!found) droplets.push_back({(Vector2){(float)rx*CELL_SIZE, (float)ry*CELL_SIZE}, 400.0f, true});
                }
            }
        }

        for(auto& d : droplets) {
            if(!d.active) continue;
            d.z -= 280.0f * dt;
            if(d.z <= 0) {
                d.active = false;
                AddDensity((int)(d.pos.x/CELL_SIZE), (int)(d.pos.y/CELL_SIZE), 120.0f, 2);
                grid[idx((int)(d.pos.x/CELL_SIZE), (int)(d.pos.y/CELL_SIZE))].flash = 1.0f;
                float dist = std::sqrt(powf(d.pos.x - heroPos.x, 2) + powf(d.pos.y - heroPos.y, 2));
                if (dist < 20.0f) grid[idx((int)(d.pos.x/CELL_SIZE), (int)(d.pos.y/CELL_SIZE))].flash = 2.0f; 
            }
        }

        for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) next_grid[i] = grid[i];
        float viscosity = 0.5f; 
        float flow_speed = 12.0f * (1.0f - viscosity);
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
                            float flow = h_diff * dt * flow_speed;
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
            next_grid[i].water = std::clamp(next_grid[i].water, 0.0f, 50.0f);
            grid[i] = next_grid[i];
        }
        for(auto& s : shards) {
            if(!s.active) continue;
            s.timer += dt;
            if(s.timer > 8.0f) s.active = false;
        }
    }

    void Draw() {
        for(const auto& d : droplets) {
            if(!d.active) continue;
            Vector2 screenPos = { d.pos.x, d.pos.y - d.z };
            float alpha = std::clamp(1.0f - (d.z / 400.0f), 0.2f, 1.0f);
            DrawLineEx(screenPos, {screenPos.x, screenPos.y + 12.0f}, 2.5f, Fade(LIME, alpha));
            DrawCircleLinesV(d.pos, 6.0f * (d.z / 400.0f), Fade(YELLOW, 0.4f * (1.0f - d.z/400.0f)));
        }
    }
};

class Hero {
public:
    Vector2 pos;
    float health = 100.0f;
    float maxHealth = 100.0f;
    float xp = 0.0f;
    int level = 1;
    Bullet bullets[MAX_BULLETS];
    float fireTimers[3] = {0, 0, 0};
    WeaponMod weaponMods[3]; 
    float gunRotation = 0.0f;
    float magnetRadius = 160.0f;
    float moveSpeed = 250.0f;
    float sensoryRange = 60.0f;
    float autoRepair = 0.0f;
    float dmgReduction = 1.0f;
    bool boilingWake = false;
    bool thermalShock = false;

    Hero() { Reset(); }
    void Reset() {
        pos = {SCREEN_SIZE/2.0f, SCREEN_SIZE/2.0f}; health=100; maxHealth=100; xp=0; level=1;
        gunRotation = 0.0f; magnetRadius = 160.0f; moveSpeed = 250.0f; sensoryRange = 60.0f;
        autoRepair = 0.0f; dmgReduction = 1.0f; boilingWake = false; thermalShock = false;
        for(int i=0; i<3; i++) weaponMods[i] = {0, 1.0f, 1.0f, 1.0f};
        for(int i=0; i<MAX_BULLETS; i++) bullets[i].active = false;
        for(int i=0; i<3; i++) fireTimers[i] = 0;
    }

    void Update(FluidSim& sim, float dt) {
        if (autoRepair > 0) health = std::min(maxHealth, health + autoRepair * dt);
        if (IsKeyDown(KEY_W)) { pos.y -= moveSpeed * dt; sim.AddDensity((int)(pos.x/CELL_SIZE), (int)(pos.y/CELL_SIZE), -2.0f, 3); }
        if (IsKeyDown(KEY_S)) { pos.y += moveSpeed * dt; sim.AddDensity((int)(pos.x/CELL_SIZE), (int)(pos.y/CELL_SIZE), -2.0f, 3); }
        if (IsKeyDown(KEY_A)) { pos.x -= moveSpeed * dt; sim.AddDensity((int)(pos.x/CELL_SIZE), (int)(pos.y/CELL_SIZE), -2.0f, 3); }
        if (IsKeyDown(KEY_D)) { pos.x += moveSpeed * dt; sim.AddDensity((int)(pos.x/CELL_SIZE), (int)(pos.y/CELL_SIZE), -2.0f, 3); }
        float targetRot = gunRotation;
        bool hasTarget = false;
        for (int wIdx = 0; wIdx < 3; wIdx++) {
            WeaponType wType = (WeaponType)wIdx;
            if (inventory.find(wType) == inventory.end() || inventory[wType].tier == 0 || !inventory[wType].equipped) continue;
            fireTimers[wIdx] -= dt;
            float maxW = 0.1f; int tx=-1, ty=-1;
            int hx=(int)(pos.x/CELL_SIZE), hy=(int)(pos.y/CELL_SIZE);
            int sRange = (int)(sensoryRange / CELL_SIZE);
            for(int dy=-sRange; dy<=sRange; dy+=4) for(int dx=-sRange; dx<=sRange; dx+=4) {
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
                    targetRot = atan2f(dir.y, dir.x);
                    hasTarget = true;
                    if (fireTimers[wIdx] <= 0) {
                        float rarityMult = 1.0f + (int)inventory[wType].rarity * 0.25f;
                        float bSpeed = (wType == RAILGUN) ? 2200 : 1200;
                        float rate = (wType == REPEATER) ? 0.12f : (wType == RAILGUN ? 1.4f : 2.2f);
                        rate /= (weaponMods[wIdx].fireRateMult * rarityMult);
                        float dmg = (wType == REPEATER) ? 10.0f : 35.0f;
                        dmg *= (1.0f + (inventory[wType].tier - 1) * 0.6f) * rarityMult * weaponMods[wIdx].damageMult;
                        float rad = (float)(wType == MORTAR ? 35 : 10);
                        rad *= (1.0f + (inventory[wType].tier - 1) * 0.2f) * weaponMods[wIdx].radiusMult;
                        if (thermalShock) rad *= 2.0f;
                        Vector2 fireDir = { cosf(gunRotation), sinf(gunRotation) };
                        if (wType == REPEATER) PlaySFX(sndRepeater);
                        else if (wType == RAILGUN) PlaySFX(sndRailgun);
                        else if (wType == MORTAR) PlaySFX(sndMortar);
                        int shots = 1 + weaponMods[wIdx].extraMultishot;
                        for(int s=0; s<shots; s++) {
                            for(int i=0; i<MAX_BULLETS; i++) if(!bullets[i].active) {
                                float spread = (s - (shots-1)/2.0f) * 0.15f;
                                Vector2 finalDir = { fireDir.x * cosf(spread) - fireDir.y * sinf(spread), 
                                                   fireDir.x * sinf(spread) + fireDir.y * cosf(spread) };
                                bullets[i] = {pos, pos, {finalDir.x*bSpeed, finalDir.y*bSpeed}, dmg, rad, true, (wType==MORTAR), 0, wType};
                                break;
                            }
                        }
                        fireTimers[wIdx] = rate;
                    }
                }
            }
        }
        if (hasTarget) {
            float angDiff = targetRot - gunRotation;
            while (angDiff > PI) angDiff -= 2 * PI;
            while (angDiff < -PI) angDiff += 2 * PI;
            gunRotation += angDiff * 15.0f * dt;
        }
        for(int i=0; i<MAX_BULLETS; i++) if(bullets[i].active) {
            bullets[i].prevPos = bullets[i].pos;
            bullets[i].pos.x += bullets[i].vel.x*dt; bullets[i].pos.y += bullets[i].vel.y*dt;
            if(bullets[i].isMortar) bullets[i].timer += dt;
            int gx = (int)(bullets[i].pos.x/CELL_SIZE), gy = (int)(bullets[i].pos.y/CELL_SIZE);
            if (gx < 0 || gx >= GRID_SIZE || gy < 0 || gy >= GRID_SIZE) bullets[i].active = false;
            else if (sim.grid[gy*GRID_SIZE+gx].water > 0.1f) {
                float r = bullets[i].radius;
                sim.AddDensity(gx, gy, -bullets[i].power, (int)r);
                bullets[i].active=false;
            }
        }
        for(auto& s : sim.shards) {
            if(!s.active) continue;
            float dx = pos.x - s.pos.x, dy = pos.y - s.pos.y;
            float dist = std::sqrt(dx*dx + dy*dy);
            if (dist < magnetRadius) {
                float pull = (1.0f - (dist / magnetRadius)) * 400.0f;
                s.pos.x += (dx / dist) * pull * dt;
                s.pos.y += (dy / dist) * pull * dt;
            }
            if(dist < 30.0f) {
                xp += s.value; s.active = false;
            }
        }
        int midx = std::clamp((int)(pos.x/CELL_SIZE), 0, GRID_SIZE-1) + std::clamp((int)(pos.y/CELL_SIZE), 0, GRID_SIZE-1)*GRID_SIZE;
        if(sim.grid[midx].water > 1.2f) health -= 85.0f * dt * dmgReduction;
        if(sim.grid[midx].flash >= 1.9f) health -= 8.0f; // Acid Splash Damage
        pos.x = std::clamp(pos.x, 10.0f, (float)SCREEN_SIZE-10.0f);
        pos.y = std::clamp(pos.y, 10.0f, (float)SCREEN_SIZE-10.0f);
    }

    void Draw(const FluidSim& sim) {
        for(int i=0; i<MAX_BULLETS; i++) if(bullets[i].active) {
            if (bullets[i].wType == RAILGUN) {
                DrawLineEx(bullets[i].prevPos, bullets[i].pos, 8.0f, Fade(SKYBLUE, 0.4f));
                DrawLineEx(bullets[i].prevPos, bullets[i].pos, 4.0f, SKYBLUE);
                DrawLineEx(bullets[i].prevPos, bullets[i].pos, 1.5f, WHITE);
                DrawCircleV(bullets[i].pos, 5.0f, SKYBLUE);
                DrawCircleV(bullets[i].pos, 2.0f, WHITE);
            } else if (bullets[i].wType == MORTAR) {
                float pulse = (sinf(GetTime() * 20.0f) + 1.0f) * 0.5f;
                DrawCircleV(bullets[i].pos, bullets[i].radius * 0.4f + pulse * 2.0f, Fade(ORANGE, 0.6f));
                DrawCircleV(bullets[i].pos, bullets[i].radius * 0.2f, RED);
                DrawCircleLinesV(bullets[i].pos, bullets[i].radius * 0.4f + 2.0f, MAROON);
            } else {
                DrawLineEx(bullets[i].prevPos, bullets[i].pos, 3.0f, ORANGE);
                DrawLineEx(bullets[i].prevPos, bullets[i].pos, 1.0f, WHITE);
            }
        }
        float time = (float)GetTime();
        for(const auto& s : sim.shards) {
            if(!s.active) continue;
            float scale = 0.6f + log1pf(s.value / 10.0f) * 0.2f; 
            float pulse = (sinf(time * 8.0f) + 1.0f) * 0.5f;
            Color glow = { 255, 255, 0, (unsigned char)(100 + pulse * 100) };
            DrawCircleGradient((int)s.pos.x, (int)s.pos.y, (8.0f + pulse * 4.0f) * scale, glow, {255, 255, 0, 0});
            float rot = time * 4.0f;
            float sz = 6.0f * scale;
            Vector2 v1 = { s.pos.x + cosf(rot)*sz, s.pos.y + sinf(rot)*sz };
            Vector2 v2 = { s.pos.x + cosf(rot + PI/2)*sz*0.7f, s.pos.y + sinf(rot + PI/2)*sz*0.7f };
            Vector2 v3 = { s.pos.x + cosf(rot + PI)*sz, s.pos.y + sinf(rot + PI)*sz };
            Vector2 v4 = { s.pos.x + cosf(rot + 3*PI/2)*sz*0.7f, s.pos.y + sinf(rot + 3*PI/2)*sz*0.7f };
            DrawTriangle(v1, v2, s.pos, GOLD);
            DrawTriangle(v2, v3, s.pos, YELLOW);
            DrawTriangle(v3, v4, s.pos, GOLD);
            DrawTriangle(v4, v1, s.pos, YELLOW);
            DrawPolyLines(s.pos, 4, sz + 0.5f, rot * RAD2DEG, WHITE);
        }
        DrawCircleV(pos, 14, SKYBLUE);
        DrawCircleLinesV(pos, 16, WHITE);
        Vector2 barrelEnd = { pos.x + cosf(gunRotation) * 20, pos.y + sinf(gunRotation) * 20 };
        DrawLineEx(pos, barrelEnd, 6.0f, DARKGRAY);
        DrawLineEx(pos, barrelEnd, 2.0f, LIGHTGRAY);
    }
};

WeaponData RollGacha() {
    int roll = GetRandomValue(0, 99);
    Rarity r = COMMON;
    if (roll < 1) r = LEGENDARY;
    else if (roll < 5) r = EPIC;
    else if (roll < 30) r = RARE;
    WeaponType t = (WeaponType)GetRandomValue(0, 2);
    return {t, 1, 1, false, r};
}

int main() {
    InitWindow(SCREEN_SIZE, SCREEN_SIZE, "TIDEBREAKER");
    SetTargetFPS(60);
    InitGenerativeSFX();
    FluidSim sim; Hero hero; GameState state = LOBBY;
    FluidSim menuSim;
    std::vector<Card> hand;
    WeaponData lastSummon = {REPEATER, 0, 0, false, COMMON};
    float summonTimer = 0;
    std::vector<Card> deck = {
        {MULTISHOT, "Burst Stream", "Fire +1 projectile.", TARGET_REPEATER},
        {OVERCLOCKED, "Superconductor", "Increase fire rate.", TARGET_REPEATER},
        {HIGH_PRESSURE, "Plasma Core", "Increase evaporation power.", TARGET_RAILGUN},
        {SENSORY_RANGE, "Long Range", "Increase targeting range.", TARGET_RAILGUN},
        {THERMAL_SHOCK, "Blast Radius", "Double impact radius.", TARGET_MORTAR},
        {MULTISHOT, "Cluster Bombs", "Fire +1 mortar.", TARGET_MORTAR},
        {MAGNETISM, "Magnetism", "Increase shard pickup radius.", TARGET_FRAME},
        {REINFORCED_HULL, "Reinforced Hull", "Increase max health.", TARGET_FRAME},
        {SPEED_BOOST, "Overdrive", "Increase movement speed.", TARGET_FRAME},
        {AUTO_REPAIR, "Nano-Bots", "Repair hull over time.", TARGET_FRAME},
        {PLATING, "Ablative Plating", "Reduce fluid damage.", TARGET_FRAME},
        {BOILING_WAKE, "Sensor Array", "Increase weapon range.", TARGET_FRAME}
    };
    Image fluidImage = GenImageColor(GRID_SIZE, GRID_SIZE, (Color){0,0,0,0});
    Texture2D fluidTexture = LoadTextureFromImage(fluidImage);
    Texture2D menuFluidTexture = LoadTextureFromImage(fluidImage);
    SetTextureFilter(fluidTexture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(menuFluidTexture, TEXTURE_FILTER_BILINEAR);
    std::vector<Color> pixels(GRID_SIZE * GRID_SIZE, (Color){0,0,0,0});

    const char* fluidShaderCode = 
        "#version 330\n"
        "in vec2 fragTexCoord;"
        "in vec4 fragColor;"
        "out vec4 finalColor;"
        "uniform sampler2D texture0;"
        "void main() {"
        "    vec4 texel = texture(texture0, fragTexCoord);"
        "    float alpha = texel.a;"
        "    float threshold = 0.25;"
        "    float softEdge = 0.04;"
        "    float mask = smoothstep(threshold - softEdge, threshold + softEdge, alpha);"
        "    float rim = smoothstep(threshold - softEdge, threshold, alpha) - smoothstep(threshold, threshold + softEdge * 5.0, alpha);"
        "    vec3 color = texel.rgb + (rim * vec3(0.4, 0.8, 0.2));"
        "    finalColor = vec4(color, mask * 0.95);"
        "}";

    Shader fluidShader = LoadShaderFromMemory(0, fluidShaderCode);
    int heartbeat = 0;

    while(!WindowShouldClose()) {
        if (heartbeat++ % 60 == 0) std::cerr << "HEARTBEAT: State=" << state << " Frame=" << heartbeat << std::endl;
        float dt = std::min(GetFrameTime(), 0.1f);
        if(state == LOBBY) {
            menuSim.Update(dt, { -100, -100 });
            for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) {
                float w = std::max(0.0f, menuSim.grid[i].water);
                if(w > 0.05f) {
                    float logW = log1pf(w);
                    float alpha = std::clamp(logW * 0.5f, 0.0f, 1.0f) * 255.0f;
                    pixels[i] = (Color){ 30, 180, 50, (unsigned char)alpha };
                } else pixels[i] = (Color){0,0,0,0};
            }
            UpdateTexture(menuFluidTexture, pixels.data());
            BeginDrawing(); ClearBackground({5, 5, 15, 255});
            rlSetBlendMode(RL_BLEND_ADDITIVE);
            BeginShaderMode(fluidShader);
            DrawTextureEx(menuFluidTexture, {0,0}, 0, (float)CELL_SIZE, WHITE);
            EndShaderMode();
            rlSetBlendMode(RL_BLEND_ALPHA);
            menuSim.Draw();
            for(int i=0; i<SCREEN_SIZE; i+=80) {
                DrawLine(i, 0, i, SCREEN_SIZE, {255, 255, 255, 10});
                DrawLine(0, i, SCREEN_SIZE, i, {255, 255, 255, 10});
            }
            DrawText("HANGAR", 20, 20, 40, GOLD);
            DrawText(TextFormat("CREDITS: %d", nanoCredits), SCREEN_SIZE - 200, 20, 20, SKYBLUE);
            const char* names[] = {"REPEATER", "RAILGUN", "MORTAR"};
            for(int i=0; i<3; i++) {
                WeaponType t = (WeaponType)i;
                if (inventory.find(t) == inventory.end()) continue;
                Color col = inventory[t].equipped ? ORANGE : (inventory[t].count > 0 ? GRAY : DARKGRAY);
                Rectangle r = {20.0f, 100.0f + (float)i*80.0f, 300.0f, 60.0f};
                DrawRectangleRec(r, col);
                const char* rNames[] = {"[C]", "[R]", "[E]", "[L]"};
                DrawText(TextFormat("%s %s (T%d) x%d", rNames[inventory[t].rarity], names[i], inventory[t].tier, inventory[t].count), 30, (int)r.y+10, 20, WHITE);
                DrawText(inventory[t].equipped ? "ACTIVE" : "OFF", 30, (int)r.y+32, 15, inventory[t].equipped ? YELLOW : LIGHTGRAY);
                if(inventory[t].count >= 3) {
                    Rectangle mr = {340.0f, r.y, 100.0f, 60.0f}; DrawRectangleRec(mr, GREEN);
                    DrawText("MERGE", 355, (int)mr.y+20, 20, BLACK);
                    if(IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), mr)) {
                        inventory[t].count -= 3; inventory[t].tier++;
                    }
                }
                if(inventory[t].count > 0 && IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), r)) {
                    inventory[t].equipped = !inventory[t].equipped;
                }
            }
            Rectangle sr = {SCREEN_SIZE - 220.0f, 100.0f, 200.0f, 60.0f};
            DrawRectangleRec(sr, (nanoCredits >= 100) ? PURPLE : DARKGRAY);
            DrawText("SUMMON (100)", (int)sr.x + 20, (int)sr.y + 20, 20, WHITE);
            if(nanoCredits >= 100 && IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), sr)) {
                nanoCredits -= 100; lastSummon = RollGacha(); state = SUMMONING; summonTimer = 2.0f;
            }
            bool anyEquipped = false;
            for(int i=0; i<3; i++) if(inventory[(WeaponType)i].equipped && inventory[(WeaponType)i].tier > 0) anyEquipped = true;
            Rectangle dr = {20.0f, (float)SCREEN_SIZE-80, 200.0f, 60.0f}; 
            DrawRectangleRec(dr, anyEquipped ? SKYBLUE : DARKGRAY);
            DrawText(anyEquipped ? "DEPLOY" : "SELECT WEAPON", 30, SCREEN_SIZE-60, anyEquipped ? 30 : 20, WHITE);
            if(anyEquipped && IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), dr)) { 
                state = PLAYING; sim.Reset(); hero.Reset(); 
            }
            EndDrawing();
        } else if(state == SUMMONING) {
            summonTimer -= dt;
            BeginDrawing(); ClearBackground(BLACK);
            if (summonTimer > 0.5f) {
                float rot = GetTime() * 10.0f;
                DrawPoly({SCREEN_SIZE/2.0f, SCREEN_SIZE/2.0f}, 6, 100 + sinf(GetTime()*20)*20, rot * RAD2DEG, PURPLE);
                DrawText("SCANNING...", SCREEN_SIZE/2 - 80, SCREEN_SIZE/2 + 140, 30, WHITE);
            } else {
                const char* names[] = {"REPEATER", "RAILGUN", "MORTAR"};
                const char* rNames[] = {"COMMON", "RARE", "EPIC", "LEGENDARY"};
                Color rCols[] = {LIGHTGRAY, LIME, BLUE, GOLD};
                DrawText("NEW TECH ACQUIRED", SCREEN_SIZE/2 - 150, 100, 30, rCols[lastSummon.rarity]);
                DrawText(names[lastSummon.type], SCREEN_SIZE/2 - 100, SCREEN_SIZE/2 - 20, 40, WHITE);
                DrawText(rNames[lastSummon.rarity], SCREEN_SIZE/2 - 60, SCREEN_SIZE/2 + 40, 25, rCols[lastSummon.rarity]);
                DrawText("CLICK TO CONTINUE", SCREEN_SIZE/2 - 100, SCREEN_SIZE - 100, 20, GRAY);
                if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
                    if (lastSummon.rarity > inventory[lastSummon.type].rarity) inventory[lastSummon.type].rarity = lastSummon.rarity;
                    inventory[lastSummon.type].count++; state = LOBBY;
                }
            }
            EndDrawing();
        } else if(state == PLAYING) {
            sim.Update(dt, hero.pos); hero.Update(sim, dt);
            float xpNeeded = hero.level * 1500.0f;
            if(hero.xp >= xpNeeded) { 
                hero.xp -= xpNeeded; hero.level++; state = LEVEL_UP; hand.clear(); 
                std::vector<Card> pool;
                for(const auto& c : deck) {
                    if (c.target == TARGET_FRAME) pool.push_back(c);
                    else if (c.target == TARGET_REPEATER && inventory[REPEATER].equipped) pool.push_back(c);
                    else if (c.target == TARGET_RAILGUN && inventory[RAILGUN].equipped) pool.push_back(c);
                    else if (c.target == TARGET_MORTAR && inventory[MORTAR].equipped) pool.push_back(c);
                }
                for(int i=0; i<3; i++) hand.push_back(pool[GetRandomValue(0, (int)pool.size()-1)]); 
                PlaySFX(sndLevelUp);
            }
            if(hero.health <= 0) state = GAME_OVER;
            if(sim.timer >= 120.0f) { 
                for(auto& pair : inventory) if(pair.second.equipped) pair.second.count++; 
                nanoCredits += 250; state = VICTORY; 
            }
            for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) {
                float w = std::max(0.0f, sim.grid[i].water);
                if(w > 0.05f) {
                    float logW = log1pf(w);
                    float alpha = std::clamp(logW * 0.5f, 0.0f, 1.0f) * 255.0f;
                    float depthF = std::clamp(logW * 0.4f, 0.0f, 1.0f);
                    pixels[i].r = (unsigned char)std::clamp(50.0f * (1.0f - depthF), 0.0f, 255.0f);
                    pixels[i].g = (unsigned char)std::clamp(180.0f + depthF * 75.0f, 0.0f, 255.0f);
                    pixels[i].b = (unsigned char)std::clamp(20.0f * (1.0f - depthF), 0.0f, 255.0f);
                    pixels[i].a = (unsigned char)alpha;
                    if(sim.grid[i].flash > 0.05f) {
                        float f = std::clamp(sim.grid[i].flash, 0.0f, 1.0f);
                        pixels[i].r = (unsigned char)std::min(255, (int)(pixels[i].r + f * 200));
                        pixels[i].g = (unsigned char)std::min(255, (int)(pixels[i].g + f * 200));
                        pixels[i].b = (unsigned char)std::max(0, (int)(pixels[i].b - f * 100));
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
                        nx = (sim.GetWaterInterpolated(gx+2, gy) - sim.GetWaterInterpolated(gx-2, gy)) * 2.5f; 
                        ny = (sim.GetWaterInterpolated(gx, gy+2) - sim.GetWaterInterpolated(gx, gy-2)) * 2.5f;
                        nx_n = (sim.GetWaterInterpolated(gx_n+2, gy_n) - sim.GetWaterInterpolated(gx_n-2, gy_n)) * 2.5f;
                        ny_n = (sim.GetWaterInterpolated(gx_n, gy_n+2) - sim.GetWaterInterpolated(gx_n, gy_n-2)) * 2.5f;
                    }
                    rlColor4ub(0, 200, 100, 40);
                    rlVertex2f(i + nx, j + ny); rlVertex2f(i + nx_n, j + 4 + ny_n);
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
                    rlColor4ub(0, 200, 100, 40);
                    rlVertex2f(i + nx, j + ny); rlVertex2f(i + 4 + nx_n, j + ny_n);
                }
                rlEnd();
            }
            rlSetBlendMode(RL_BLEND_ADDITIVE);
            BeginShaderMode(fluidShader);
            DrawTextureEx(fluidTexture, {0,0}, 0, (float)CELL_SIZE, WHITE);
            EndShaderMode();
            rlSetBlendMode(RL_BLEND_ALPHA);
            sim.Draw(); hero.Draw(sim);
            DrawRectangle(0,0,SCREEN_SIZE,40,{0,0,0,180});
            DrawRectangle(0,40,(int)(SCREEN_SIZE * (hero.xp / xpNeeded)), 5, GOLD);
            DrawRectangle(SCREEN_SIZE-210, 10, 200, 20, RED);
            DrawRectangle(SCREEN_SIZE-210, 10, (int)(std::clamp(hero.health, 0.0f, hero.maxHealth) * (200.0f/hero.maxHealth)), 20, LIME);
            DrawText(TextFormat("LVL %d | TIME: %.0f", hero.level, 120-sim.timer), 10, 10, 20, GOLD);
            EndDrawing();
        } else if(state == LEVEL_UP) {
            BeginDrawing(); DrawRectangle(0,0,SCREEN_SIZE,SCREEN_SIZE,{0,0,0,220});
            DrawText("SYSTEM UPGRADE", 50, 40, 40, GREEN);
            const char* wNames[] = {"REPEATER", "RAILGUN", "MORTAR"};
            for(int i=0; i<3; i++) {
                Rectangle r = {50.0f, 120.0f + (float)i*140.0f, (float)SCREEN_SIZE-100, 120.0f};
                DrawRectangleRec(r, {30,30,45,255}); DrawRectangleLinesEx(r, 2, GREEN);
                std::string title = (hand[i].target == TARGET_FRAME) ? "[FRAME] " : "[" + std::string(wNames[hand[i].target-1]) + "] ";
                title += hand[i].name;
                DrawText(title.c_str(), 70, (int)r.y+15, 25, WHITE);
                DrawText(hand[i].desc.c_str(), 70, (int)r.y+55, 20, GRAY);
                if(IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && CheckCollisionPointRec(GetMousePosition(), r)) {
                    int w = (int)hand[i].target - 1;
                    if(hand[i].type == MULTISHOT && w >= 0) hero.weaponMods[w].extraMultishot++;
                    if(hand[i].type == HIGH_PRESSURE && w >= 0) hero.weaponMods[w].damageMult += 0.3f;
                    if(hand[i].type == OVERCLOCKED && w >= 0) hero.weaponMods[w].fireRateMult += 0.2f;
                    if(hand[i].type == THERMAL_SHOCK && w >= 0) hero.weaponMods[w].radiusMult += 0.5f;
                    if(hand[i].type == BOILING_WAKE) hero.boilingWake = true;
                    if(hand[i].type == MAGNETISM) hero.magnetRadius += 60.0f;
                    if(hand[i].type == REINFORCED_HULL) { hero.maxHealth += 25.0f; hero.health += 25.0f; }
                    if(hand[i].type == SPEED_BOOST) hero.moveSpeed += 40.0f;
                    if(hand[i].type == SENSORY_RANGE && w >= 0) hero.sensoryRange += 40.0f;
                    if(hand[i].type == AUTO_REPAIR) hero.autoRepair += 2.0f;
                    if(hand[i].type == PLATING) hero.dmgReduction *= 0.8f;
                    if(hand[i].type == NANO_MAGNETS) hero.magnetRadius += 150.0f;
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
