#include "raylib.h"
#include "rlgl.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <iostream>
#include <string>
#include <map>
#include <random>

const int GRID_SIZE = 140; 
const int CELL_SIZE = 5;
const int SCREEN_SIZE = GRID_SIZE * CELL_SIZE;
const int MAX_BULLETS = 250;

enum GameState { LOBBY, PLAYING, LEVEL_UP, GAME_OVER, VICTORY, SUMMONING };
enum WeaponType { REPEATER = 0, RAILGUN = 1, MORTAR = 2 };
enum HeroType { SIPHON, SEEKER, TITAN, BLAST, GHOST, WHIRL, MIDAS, ION, SUSTAIN, TIDEBREAKER_FRAME };
enum Rarity { COMMON, RARE, EPIC, LEGENDARY };
enum CardType { MULTISHOT, HIGH_PRESSURE, THERMAL_SHOCK, BOILING_WAKE, MAGNETISM, REINFORCED_HULL, SPEED_BOOST, SENSORY_RANGE, AUTO_REPAIR, PLATING, OVERCLOCKED, NANO_MAGNETS };
enum CardTarget { TARGET_FRAME, TARGET_REPEATER, TARGET_RAILGUN, TARGET_MORTAR };
enum ShardType { SHARD_XP, SHARD_WEAPON, SHARD_HERO_FRAGMENT };

struct WeaponMod {
    int extraMultishot = 0;
    float damageMult = 1.0f;
    float fireRateMult = 1.0f;
    float radiusMult = 1.0f;
};

struct WeaponData { WeaponType type; int tier; int count; bool equipped; Rarity rarity; };
struct HeroData { HeroType type; bool unlocked; int shards; };
struct Card { CardType type; std::string name; std::string desc; CardTarget target; };
struct Cell { float water, terrain, flash; };
struct Bullet { Vector2 pos, prevPos, vel; float power, radius; bool active; bool isMortar; float timer; WeaponType wType; };
struct XPShard { Vector2 pos; float timer; bool active; float value; ShardType type; int itemId; };
struct Droplet { Vector2 pos; float z; bool active; };

struct Shockwave { Vector2 pos; float radius; float maxRadius; float alpha; bool active; };
struct FloatingText { Vector2 pos; std::string text; Color col; float timer; bool active; };

struct HeroTemplate {
    std::string name;
    Rarity rarity;
    float health;
    float speed;
    float magnet;
    float sensory;
    std::string traitDesc;
    int shardsRequired;
    int weight;
};

std::map<HeroType, HeroTemplate> heroRegistry = {
    {SIPHON, {"Siphon", COMMON, 100, 250, 160, 60, "Balanced Core", 5, 100}},
    {SEEKER, {"Seeker", COMMON, 80, 320, 140, 70, "Light Frame", 5, 100}},
    {TITAN, {"Titan", COMMON, 160, 200, 180, 50, "Heavy Armor", 5, 100}},
    {BLAST, {"Blast", COMMON, 110, 230, 160, 60, "+25% Impact Radius", 5, 100}},
    {GHOST, {"Ghost", RARE, 90, 270, 160, 80, "20% Acid Evasion", 15, 30}},
    {WHIRL, {"Whirl", RARE, 100, 250, 160, 60, "Heavy Wake", 15, 30}},
    {MIDAS, {"Midas", RARE, 100, 240, 220, 60, "+20% XP Gain", 15, 30}},
    {ION, {"Ion", EPIC, 120, 260, 180, 90, "+30% Fire Rate", 30, 10}},
    {SUSTAIN, {"Sustain", EPIC, 140, 230, 160, 60, "Built-in Repair", 30, 10}},
    {TIDEBREAKER_FRAME, {"Tidebreaker", LEGENDARY, 200, 300, 400, 120, "The Apex Frame", 50, 2}}
};

int nanoCredits = 500;
HeroType currentHeroType = SIPHON;
std::map<HeroType, HeroData> heroInventory = { {SIPHON, {SIPHON, true, 5}} };
std::map<WeaponType, WeaponData> inventory = {
    {REPEATER, {REPEATER, 1, 1, true, COMMON}}, 
    {RAILGUN, {RAILGUN, 1, 0, false, COMMON}}, 
    {MORTAR, {MORTAR, 1, 0, false, COMMON}}
};

Sound sndRepeater = {0}, sndRailgun = {0}, sndMortar = {0}, sndImpact = {0}, sndLevelUp = {0};
bool audioReady = false;

Wave GenerateBeep(float freq, float duration, float volume) {
    int sampleRate = 44100; int frameCount = (int)(sampleRate * duration); Wave wave = { 0 }; wave.frameCount = frameCount; wave.sampleRate = sampleRate; wave.sampleSize = 16; wave.channels = 1; wave.data = RL_MALLOC(frameCount * sizeof(short));
    if (!wave.data) return wave;
    short *d = (short *)wave.data;
    for (int i = 0; i < frameCount; i++) { float t = (float)i / sampleRate; float envelope = 1.0f - (float)i / frameCount; d[i] = (short)(sinf(2.0f * PI * freq * t) * 28000.0f * volume * envelope); }
    return wave;
}

Wave GenerateNoise(float duration, float volume) {
    int sampleRate = 44100; int frameCount = (int)(sampleRate * duration); Wave wave = { 0 }; wave.frameCount = frameCount; wave.sampleRate = sampleRate; wave.sampleSize = 16; wave.channels = 1; wave.data = RL_MALLOC(frameCount * sizeof(short));
    if (!wave.data) return wave;
    short *d = (short *)wave.data;
    for (int i = 0; i < frameCount; i++) { float envelope = 1.0f - (float)i / frameCount; d[i] = (short)((float)GetRandomValue(-28000, 28000) * volume * envelope); }
    return wave;
}

void InitGenerativeSFX() {
    InitAudioDevice(); if (!IsAudioDeviceReady()) return;
    Wave w;
    w = GenerateBeep(880, 0.05f, 0.3f); if(w.data) { sndRepeater = LoadSoundFromWave(w); UnloadWave(w); }
    w = GenerateBeep(220, 0.12f, 0.5f); if(w.data) { sndRailgun = LoadSoundFromWave(w); UnloadWave(w); }
    w = GenerateNoise(0.15f, 0.4f); if(w.data) { sndMortar = LoadSoundFromWave(w); UnloadWave(w); }
    w = GenerateNoise(0.02f, 0.15f); if(w.data) { sndImpact = LoadSoundFromWave(w); UnloadWave(w); }
    w = GenerateBeep(660, 0.3f, 0.3f); if(w.data) { sndLevelUp = LoadSoundFromWave(w); UnloadWave(w); }
    audioReady = true;
}

void PlaySFX(Sound s) { if (!audioReady || s.frameCount <= 0) return; SetSoundPitch(s, 0.95f + (float)GetRandomValue(0, 10)/100.0f); PlaySound(s); }

class FluidSim {
public:
    Cell grid[GRID_SIZE * GRID_SIZE];
    Cell next_grid[GRID_SIZE * GRID_SIZE];
    std::vector<XPShard> shards;
    std::vector<Droplet> droplets;
    float timer = 0;

    FluidSim() { Reset(); }
    void Reset() { 
        timer=0; shards.clear(); droplets.clear(); 
        for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) grid[i] = {0,0,0}; 
        Image noise = GenImagePerlinNoise(GRID_SIZE, GRID_SIZE, GetRandomValue(0, 1000), GetRandomValue(0, 1000), 4.0f);
        Color* colors = LoadImageColors(noise);
        for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) {
            grid[i].terrain = (float)colors[i].r / 255.0f * 15.0f; 
        }
        UnloadImageColors(colors); UnloadImage(noise);
    }
    inline int idx(int x, int y) {
        int tx = (x < 0) ? 0 : (x >= GRID_SIZE ? GRID_SIZE - 1 : x);
        int ty = (y < 0) ? 0 : (y >= GRID_SIZE ? GRID_SIZE - 1 : y);
        return ty * GRID_SIZE + tx;
    }

    float GetWaterInterpolated(float x, float y) {
        int x0 = (int)x; int y0 = (int)y; if (x0 < 0 || x0 >= GRID_SIZE - 1 || y0 < 0 || y0 >= GRID_SIZE - 1) return 0;
        float sx = x - (float)x0; float sy = y - (float)y0;
        float v0 = grid[y0 * GRID_SIZE + x0].water; float v1 = grid[y0 * GRID_SIZE + (x0 + 1)].water; float v2 = grid[(y0 + 1) * GRID_SIZE + x0].water; float v3 = grid[(y0 + 1) * GRID_SIZE + (x0 + 1)].water;
        return v0*(1-sx)*(1-sy) + v1*sx*(1-sy) + v2*(1-sx)*sy + v3*sx*sy;
    }

    float GetTerrainInterpolated(float x, float y) {
        int x0 = (int)x; int y0 = (int)y; if (x0 < 0 || x0 >= GRID_SIZE - 1 || y0 < 0 || y0 >= GRID_SIZE - 1) return 0;
        float sx = x - (float)x0; float sy = y - (float)y0;
        float v0 = grid[y0 * GRID_SIZE + x0].terrain; float v1 = grid[y0 * GRID_SIZE + (x0 + 1)].terrain; float v2 = grid[(y0 + 1) * GRID_SIZE + x0].terrain; float v3 = grid[(y0 + 1) * GRID_SIZE + (x0 + 1)].terrain;
        return v0*(1-sx)*(1-sy) + v1*sx*(1-sy) + v2*(1-sx)*sy + v3*sx*sy;
    }

    void SpawnShard(int x, int y, float value, int chance);

    void AddDensity(int x, int y, float amt, int r) {
        bool hitSomething = false; float densityCleared = 0.0f;
        for(int dy=-r; dy<=r; dy++) for(int dx=-r; dx<=r; dx++) {
            int tx = x + dx; int ty = y + dy;
            if (tx >= 0 && tx < GRID_SIZE && ty >= 0 && ty < GRID_SIZE) {
                int i = ty * GRID_SIZE + tx; float d = std::sqrt((float)(dx*dx + dy*dy));
                if (d <= (float)r) {
                    if (grid[i].water > 0.1f) { hitSomething = true; densityCleared += std::min(grid[i].water, -amt / (1.0f + d)); }
                    grid[i].water = std::max(0.0f, grid[i].water + amt / (1.0f + d));
                    if (amt < 0) grid[i].flash = 0.4f;
                }
            }
        }
        if (amt < 0 && hitSomething) {
            PlaySFX(sndImpact); int spawnChance = (int)(densityCleared * 4.0f); float shardValue = 10.0f * (1.0f + log1pf(densityCleared * 0.5f));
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
                    int rx = GetRandomValue(10, GRID_SIZE-11); int ry = GetRandomValue(10, GRID_SIZE-11);
                    float dx = (float)rx * CELL_SIZE - heroPos.x; float dy = (float)ry * CELL_SIZE - heroPos.y;
                    if (std::sqrt(dx*dx + dy*dy) < 80.0f) continue;
                    bool found = false;
                    for(auto& d : droplets) if(!d.active) { d = {(Vector2){(float)rx*CELL_SIZE, (float)ry*CELL_SIZE}, 400.0f, true}; found = true; break; }
                    if(!found) droplets.push_back({(Vector2){(float)rx*CELL_SIZE, (float)ry*CELL_SIZE}, 400.0f, true});
                }
            }
        }
        for(auto& d : droplets) {
            if(!d.active) continue;
            d.z -= 280.0f * dt;
            if(d.z <= 0) {
                d.active = false; AddDensity((int)(d.pos.x/CELL_SIZE), (int)(d.pos.y/CELL_SIZE), 120.0f, 2); grid[idx((int)(d.pos.x/CELL_SIZE), (int)(d.pos.y/CELL_SIZE))].flash = 1.0f;
                float dist = std::sqrt(powf(d.pos.x - heroPos.x, 2) + powf(d.pos.y - heroPos.y, 2));
                if (dist < 20.0f) grid[idx((int)(d.pos.x/CELL_SIZE), (int)(d.pos.y/CELL_SIZE))].flash = 2.0f; 
            }
        }
        for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) next_grid[i] = grid[i];
        float flow_speed = 12.0f; // Stabilized
        for(int y=0; y<GRID_SIZE; y++) {
            for(int x=0; x<GRID_SIZE; x++) {
                int me = y * GRID_SIZE + x; float w = grid[me].water;
                if(w < 0.001f) continue;
                float my_total = w + grid[me].terrain;
                int nx_coords[] = {x+1, x-1, x, x}; int ny_coords[] = {y, y, y+1, y-1};
                for(int k=0; k<4; k++) {
                    int tx = nx_coords[k], ty = ny_coords[k];
                    if(tx>=0 && tx<GRID_SIZE && ty>=0 && ty<GRID_SIZE) {
                        int ni = ty*GRID_SIZE + tx;
                        float target_total = grid[ni].water + grid[ni].terrain;
                        float h_diff = my_total - target_total;
                        if(h_diff > 0.001f) {
                            float flow = h_diff * dt * flow_speed;
                            if(grid[ni].water < 0.2f && w < 1.5f) flow *= 0.05f; 
                            flow = std::min(flow, w * 0.45f); next_grid[me].water -= flow; next_grid[ni].water += flow;
                        }
                    }
                }
            }
        }
        for (int i = 0; i < GRID_SIZE * GRID_SIZE; i++) { next_grid[i].flash *= 0.7f; next_grid[i].water = std::clamp(next_grid[i].water, 0.0f, 50.0f); grid[i] = next_grid[i]; }
        for(auto& s : shards) { if(!s.active) continue; if (s.type != SHARD_XP) { s.timer += dt; if(s.timer > 30.0f) s.active = false; } }
    }

    void Draw() {
        for(const auto& d : droplets) {
            if(!d.active) continue;
            Vector2 screenPos = { d.pos.x, d.pos.y - d.z }; float alpha = std::clamp(1.0f - (d.z / 400.0f), 0.2f, 1.0f);
            DrawLineEx(screenPos, {screenPos.x, screenPos.y + 12.0f}, 2.5f, Fade(LIME, alpha));
            DrawCircleLinesV(d.pos, 6.0f * (d.z / 400.0f), Fade(YELLOW, 0.4f * (1.0f - d.z/400.0f)));
        }
    }
};

float screenShake = 0.0f; float timeScale = 1.0f; std::vector<Shockwave> shockwaves; std::vector<FloatingText> fTexts;
void AddJuice(Vector2 pos, float shake, float timeSlow, std::string text, Color col) {
    screenShake = std::max(screenShake, shake); timeScale = std::min(timeScale, timeSlow);
    bool found = false; for(auto& s : shockwaves) if(!s.active) { s = {pos, 0, shake * 20.0f, 1.0f, true}; found=true; break; }
    if(!found) shockwaves.push_back({pos, 0, shake * 20.0f, 1.0f, true});
    found = false; for(auto& t : fTexts) if(!t.active) { t = {pos, text, col, 1.0f, true}; found=true; break; }
    if(!found) fTexts.push_back({pos, text, col, 1.0f, true});
}

class Hero {
public:
    Vector2 pos; float health = 100.0f; float maxHealth = 100.0f; float xp = 0.0f; int level = 1; Bullet bullets[MAX_BULLETS]; float fireTimers[3] = {0, 0, 0}; WeaponMod weaponMods[3]; 
    float gunRotation = 0.0f; float magnetRadius = 160.0f; float moveSpeed = 250.0f; float sensoryRange = 60.0f; float autoRepair = 0.0f; float dmgReduction = 1.0f; float fireRateMult = 1.0f; float xpMult = 1.0f; float splashEvasion = 0.0f; float displacementPower = -2.0f; bool boilingWake = false; bool thermalShock = false;

    Hero() { Reset(); }
    void Reset() {
        HeroTemplate t = heroRegistry[currentHeroType]; pos = {SCREEN_SIZE/2.0f, SCREEN_SIZE/2.0f}; health = t.health; maxHealth = t.health; xp = 0; level = 1; gunRotation = 0.0f; magnetRadius = t.magnet; moveSpeed = t.speed; sensoryRange = t.sensory; autoRepair = 0.0f; dmgReduction = 1.0f; fireRateMult = 1.0f; xpMult = 1.0f; splashEvasion = 0.0f; displacementPower = -2.0f; boilingWake = false; thermalShock = false;
        if (currentHeroType == BLAST) { for(int i=0; i<3; i++) weaponMods[i].radiusMult = 1.25f; }
        if (currentHeroType == GHOST) splashEvasion = 0.2f; if (currentHeroType == WHIRL) displacementPower = -5.0f; if (currentHeroType == MIDAS) xpMult = 1.2f; if (currentHeroType == ION) fireRateMult = 1.3f; if (currentHeroType == SUSTAIN) autoRepair = 5.0f; if (currentHeroType == TIDEBREAKER_FRAME) { displacementPower = -8.0f; fireRateMult = 1.2f; xpMult = 1.5f; }
        for(int i=0; i<3; i++) { weaponMods[i].extraMultishot = 0; weaponMods[i].damageMult = 1.0f; weaponMods[i].fireRateMult = 1.0f; weaponMods[i].radiusMult = (currentHeroType == BLAST) ? 1.25f : 1.0f; }
        for(int i=0; i<MAX_BULLETS; i++) bullets[i].active = false;
        for(int i=0; i<3; i++) fireTimers[i] = 0;
    }

    void Update(FluidSim& sim, float dt) {
        if (autoRepair > 0) health = std::min(maxHealth, health + autoRepair * dt);
        float gx = pos.x / CELL_SIZE; float gy = pos.y / CELL_SIZE; float h_me = sim.GetTerrainInterpolated(gx, gy);
        float h_nx = sim.GetTerrainInterpolated(gx + 1, gy) - h_me; float h_ny = sim.GetTerrainInterpolated(gx, gy + 1) - h_me; Vector2 gradient = { h_nx, h_ny };
        float steepness = std::sqrt(gradient.x*gradient.x + gradient.y*gradient.y);
        if (steepness > 0.1f) { float gravityPull = steepness * 120.0f; pos.x -= (gradient.x / steepness) * gravityPull * dt; pos.y -= (gradient.y / steepness) * gravityPull * dt; }
        Vector2 input = {0,0}; if (IsKeyDown(KEY_W)) input.y -= 1; if (IsKeyDown(KEY_S)) input.y += 1; if (IsKeyDown(KEY_A)) input.x -= 1; if (IsKeyDown(KEY_D)) input.x += 1;
        if (input.x != 0 || input.y != 0) {
            float dot = input.x * gradient.x + input.y * gradient.y; float finalSpeed = moveSpeed * (1.0f - dot * 0.8f); finalSpeed = std::clamp(finalSpeed, 40.0f, 600.0f);
            pos.x += input.x * finalSpeed * dt; pos.y += input.y * finalSpeed * dt;
            int ix = (int)gx; int iy = (int)gy; if(ix>=0 && ix<GRID_SIZE && iy>=0 && iy<GRID_SIZE) { float trample = 1.5f * dt; sim.grid[iy*GRID_SIZE+ix].terrain = std::max(0.0f, sim.grid[iy*GRID_SIZE+ix].terrain - trample); }
            sim.AddDensity((int)gx, (int)gy, displacementPower, 3);
        }
        float targetRot = gunRotation; bool hasTarget = false;
        for (int wIdx = 0; wIdx < 3; wIdx++) {
            WeaponType wType = (WeaponType)wIdx; if (inventory.find(wType) == inventory.end() || inventory[wType].tier == 0 || !inventory[wType].equipped) continue;
            fireTimers[wIdx] -= dt; float maxW = 0.1f; int tx=-1, ty=-1; int hx=(int)(pos.x/CELL_SIZE), hy=(int)(pos.y/CELL_SIZE); int sRange = (int)(sensoryRange / CELL_SIZE);
            for(int dy=-sRange; dy<=sRange; dy+=4) for(int dx=-sRange; dx<=sRange; dx+=4) { int nx = hx+dx; int ny = hy+dy; if(nx>=0 && nx<GRID_SIZE && ny>=0 && ny<GRID_SIZE) { float w = sim.grid[ny*GRID_SIZE+nx].water; if(w > maxW) { maxW=w; tx=nx; ty=ny; } } }
            if(tx != -1) {
                Vector2 tPos = {(float)tx*CELL_SIZE, (float)ty*CELL_SIZE}; Vector2 dir = {tPos.x-pos.x, tPos.y-pos.y}; float d = std::sqrt(dir.x*dir.x + dir.y*dir.y);
                if (d > 0.1f) {
                    targetRot = atan2f(dir.y, dir.x); hasTarget = true;
                    if (fireTimers[wIdx] <= 0) {
                        float rarityMult = 1.0f + (int)inventory[wType].rarity * 0.25f; float bSpeed = (wType == RAILGUN) ? 2200 : 1200; float rate = (wType == REPEATER) ? 0.12f : (wType == RAILGUN ? 1.4f : 2.2f); rate /= (weaponMods[wIdx].fireRateMult * rarityMult * fireRateMult); float dmg = (wType == REPEATER) ? 10.0f : 35.0f; dmg *= (1.0f + (inventory[wType].tier - 1) * 0.6f) * rarityMult * weaponMods[wIdx].damageMult; float rad = (float)(wType == MORTAR ? 35 : 10); rad *= (1.0f + (inventory[wType].tier - 1) * 0.2f) * weaponMods[wIdx].radiusMult; if (thermalShock) rad *= 1.3f;
                        Vector2 fireDir = { cosf(gunRotation), sinf(gunRotation) }; if (wType == REPEATER) PlaySFX(sndRepeater); else if (wType == RAILGUN) PlaySFX(sndRailgun); else if (wType == MORTAR) PlaySFX(sndMortar); int shots = 1 + weaponMods[wIdx].extraMultishot;
                        for(int s=0; s<shots; s++) { for(int i=0; i<MAX_BULLETS; i++) if(!bullets[i].active) { float spread = (s - (shots-1)/2.0f) * 0.15f; Vector2 finalDir = { fireDir.x * cosf(spread) - fireDir.y * sinf(spread), fireDir.x * sinf(spread) + fireDir.y * cosf(spread) }; bullets[i] = {pos, pos, {finalDir.x*bSpeed, finalDir.y*bSpeed}, dmg, rad, true, (wType==MORTAR), 0, wType}; break; } }
                        fireTimers[wIdx] = rate;
                    }
                }
            }
        }
        if (hasTarget) { float angDiff = targetRot - gunRotation; while (angDiff > PI) angDiff -= 2 * PI; while (angDiff < -PI) angDiff += 2 * PI; gunRotation += angDiff * 15.0f * dt; }
        for(int i=0; i<MAX_BULLETS; i++) if(bullets[i].active) { bullets[i].prevPos = bullets[i].pos; bullets[i].pos.x += bullets[i].vel.x*dt; bullets[i].pos.y += bullets[i].vel.y*dt; if(bullets[i].isMortar) bullets[i].timer += dt; int gx = (int)(bullets[i].pos.x/CELL_SIZE), gy = (int)(bullets[i].pos.y/CELL_SIZE); if (gx < 0 || gx >= GRID_SIZE || gy < 0 || gy >= GRID_SIZE) bullets[i].active = false; else if (sim.grid[gy*GRID_SIZE+gx].water > 0.1f) { float r = bullets[i].radius; sim.AddDensity(gx, gy, -bullets[i].power, (int)r); bullets[i].active=false; } }
        for(auto& s : sim.shards) { if(!s.active) continue; float dx = pos.x - s.pos.x, dy = pos.y - s.pos.y; float dist = std::sqrt(dx*dx + dy*dy); if (dist < magnetRadius) { float pull = (1.0f - (dist / magnetRadius)) * 400.0f; s.pos.x += (dx / dist) * pull * dt; s.pos.y += (dy / dist) * pull * dt; } if(dist < 30.0f) { if (s.type == SHARD_XP) xp += s.value * xpMult; else if (s.type == SHARD_WEAPON) { inventory[(WeaponType)s.itemId].count++; AddJuice(s.pos, 12.0f, 0.15f, "WEAPON TECH", PURPLE); PlaySFX(sndLevelUp); } else if (s.type == SHARD_HERO_FRAGMENT) { heroInventory[(HeroType)s.itemId].shards++; if(heroInventory[(HeroType)s.itemId].shards >= heroRegistry[(HeroType)s.itemId].shardsRequired) heroInventory[(HeroType)s.itemId].unlocked = true; AddJuice(s.pos, 20.0f, 0.05f, "FRAGMENT ACQUIRED", SKYBLUE); PlaySFX(sndLevelUp); } s.active = false; } }
        int midx = std::clamp((int)(pos.x/CELL_SIZE), 0, GRID_SIZE-1) + std::clamp((int)(pos.y/CELL_SIZE), 0, GRID_SIZE-1)*GRID_SIZE; if(sim.grid[midx].water > 1.2f) health -= 85.0f * dt * dmgReduction; if(sim.grid[midx].flash >= 1.9f) { if ((float)GetRandomValue(0, 100)/100.0f > splashEvasion) health -= 8.0f; }
        pos.x = std::clamp(pos.x, 10.0f, (float)SCREEN_SIZE-10.0f); pos.y = std::clamp(pos.y, 10.0f, (float)SCREEN_SIZE-10.0f);
    }

    void Draw(const FluidSim& sim) {
        for(int i=0; i<MAX_BULLETS; i++) if(bullets[i].active) { if (bullets[i].wType == RAILGUN) { DrawLineEx(bullets[i].prevPos, bullets[i].pos, 8.0f, Fade(SKYBLUE, 0.4f)); DrawLineEx(bullets[i].prevPos, bullets[i].pos, 4.0f, SKYBLUE); DrawLineEx(bullets[i].prevPos, bullets[i].pos, 1.5f, WHITE); DrawCircleV(bullets[i].pos, 5.0f, SKYBLUE); DrawCircleV(bullets[i].pos, 2.0f, WHITE); } else if (bullets[i].wType == MORTAR) { float pulse = (sinf(GetTime() * 20.0f) + 1.0f) * 0.5f; DrawCircleV(bullets[i].pos, bullets[i].radius * 0.4f + pulse * 2.0f, Fade(ORANGE, 0.6f)); DrawCircleV(bullets[i].pos, bullets[i].radius * 0.2f, RED); DrawCircleLinesV(bullets[i].pos, bullets[i].radius * 0.4f + 2.0f, MAROON); } else { DrawLineEx(bullets[i].prevPos, bullets[i].pos, 3.0f, ORANGE); DrawLineEx(bullets[i].prevPos, bullets[i].pos, 1.0f, WHITE); } }
        float time = (float)GetTime();
        for(const auto& s : sim.shards) { if(!s.active) continue; float scale = 0.6f + log1pf(s.value / 10.0f) * 0.2f; float pulse = (sinf(time * 8.0f) + 1.0f) * 0.5f; Color glowCol = YELLOW; Color coreCol = GOLD; if (s.type == SHARD_WEAPON) { glowCol = PURPLE; coreCol = VIOLET; scale *= 1.5f; } if (s.type == SHARD_HERO_FRAGMENT) { glowCol = SKYBLUE; coreCol = WHITE; scale *= 1.8f; } DrawCircleGradient((int)s.pos.x, (int)s.pos.y, (8.0f + pulse * 4.0f) * scale, Fade(glowCol, 0.6f), {0,0,0,0}); float rot = time * (s.type == SHARD_XP ? 4.0f : 8.0f); float sz = 6.0f * scale; Vector2 v1 = { s.pos.x + cosf(rot)*sz, s.pos.y + sinf(rot)*sz }; Vector2 v2 = { s.pos.x + cosf(rot + PI/2)*sz*0.7f, s.pos.y + sinf(rot + PI/2)*sz*0.7f }; Vector2 v3 = { s.pos.x + cosf(rot + PI)*sz, s.pos.y + sinf(rot + PI)*sz }; Vector2 v4 = { s.pos.x + cosf(rot + 3*PI/2)*sz*0.7f, s.pos.y + sinf(rot + 3*PI/2)*sz*0.7f }; DrawTriangle(v1, v2, s.pos, coreCol); DrawTriangle(v2, v3, s.pos, glowCol); DrawTriangle(v3, v4, s.pos, coreCol); DrawTriangle(v4, v1, s.pos, glowCol); DrawPolyLines(s.pos, 4, sz + 0.5f, rot * RAD2DEG, WHITE); }
        Color heroCol = SKYBLUE; if (currentHeroType == SEEKER) heroCol = YELLOW; else if (currentHeroType == TITAN) heroCol = GRAY; else if (currentHeroType == BLAST) heroCol = RED; else if (currentHeroType == GHOST) heroCol = Fade(WHITE, 0.6f); else if (currentHeroType == WHIRL) heroCol = PINK; else if (currentHeroType == MIDAS) heroCol = GOLD; else if (currentHeroType == ION) heroCol = LIME; else if (currentHeroType == SUSTAIN) heroCol = GREEN; else if (currentHeroType == TIDEBREAKER_FRAME) heroCol = PURPLE;
        float r1 = time * 2.0f; float r2 = -time * 3.5f; DrawCircleLinesV(pos, 18 + sinf(time*4)*2, Fade(heroCol, 0.4f));
        for(int i=0; i<3; i++) { float ang = r1 + (i*PI*2/3.0f); Vector2 p = { pos.x + cosf(ang)*20, pos.y + sinf(ang)*20 }; DrawCircleV(p, 3, heroCol); }
        for(int i=0; i<2; i++) { float ang = r2 + (i*PI); Vector2 p = { pos.x + cosf(ang)*15, pos.y + sinf(ang)*15 }; DrawRectanglePro({p.x, p.y, 6, 6}, {3,3}, r2*RAD2DEG, heroCol); }
        DrawPoly(pos, 6, 12, time*20, {30, 30, 40, 255}); DrawPolyLinesEx(pos, 6, 12, time*20, 2, WHITE); DrawCircleV(pos, 5 + sinf(time*10)*1.5f, heroCol); DrawCircleLinesV(pos, 7, WHITE);
        Vector2 barrelDir = { cosf(gunRotation), sinf(gunRotation) }; Vector2 perpDir = { -barrelDir.y, barrelDir.x }; Vector2 p1 = { pos.x + perpDir.x*4 + barrelDir.x*10, pos.y + perpDir.y*4 + barrelDir.y*10 }; Vector2 p2 = { pos.x - perpDir.x*4 + barrelDir.x*10, pos.y - perpDir.y*4 + barrelDir.y*10 }; Vector2 e1 = { pos.x + perpDir.x*4 + barrelDir.x*25, pos.y + perpDir.y*4 + barrelDir.y*25 }; Vector2 e2 = { pos.x - perpDir.x*4 + barrelDir.x*25, pos.y - perpDir.y*4 + barrelDir.y*25 };
        DrawLineEx(p1, e1, 3.0f, DARKGRAY); DrawLineEx(p2, e2, 3.0f, DARKGRAY); DrawLineEx(p1, e1, 1.0f, heroCol); DrawLineEx(p2, e2, 1.0f, heroCol); if ((int)(time*15)%2 == 0) DrawLineEx(e1, e2, 1.0f, Fade(heroCol, 0.8f));
    }
};

WeaponData RollGacha() { int roll = GetRandomValue(0, 100); Rarity r = COMMON; if (roll < 5) r = LEGENDARY; else if (roll < 15) r = EPIC; else if (roll < 40) r = RARE; WeaponType t = (WeaponType)GetRandomValue(0, 2); return {t, 1, 1, false, r}; }
HeroType RollHero() { int totalWeight = 0; for(auto const& [type, h] : heroRegistry) totalWeight += h.weight; int roll = GetRandomValue(0, totalWeight); int currentWeight = 0; for(auto const& [type, h] : heroRegistry) { currentWeight += h.weight; if (roll <= currentWeight) return type; } return SIPHON; }
void FluidSim::SpawnShard(int x, int y, float value, int chance) { if(GetRandomValue(0, 100) < chance) { ShardType sType = SHARD_XP; int itemId = -1; int itemRoll = GetRandomValue(0, 1000000); if (itemRoll < 150) { sType = SHARD_HERO_FRAGMENT; itemId = (int)RollHero(); } else if (itemRoll < 500) { sType = SHARD_WEAPON; itemId = GetRandomValue(0, 2); } for(auto& s : shards) if(!s.active) { s = {(Vector2){(float)x*CELL_SIZE, (float)y*CELL_SIZE}, 0, true, value, sType, itemId}; return; } shards.push_back({(Vector2){(float)x*CELL_SIZE, (float)y*CELL_SIZE}, 0, true, value, sType, itemId}); } }
float UI_Lerp(float a, float b, float t) { return a + (b - a) * t; }
struct UIState { float hover[3] = {0,0,0}; float entry[3] = {0,0,0}; float timer = 0; } levelUpUI;

int main() {
    InitWindow(SCREEN_SIZE, SCREEN_SIZE, "TIDEBREAKER"); SetTargetFPS(60); InitAudioDevice(); InitGenerativeSFX();
    FluidSim sim; Hero hero; GameState state = LOBBY; FluidSim menuSim; std::vector<Card> hand; WeaponData lastSummon = {REPEATER, 0, 0, false, COMMON}; HeroType lastHeroSummon = SIPHON; bool isHeroSummon = false; float summonTimer = 0; bool showHeroSelect = false;
    std::vector<Card> deck = { {MULTISHOT, "Burst Stream", "Fire +1 projectile.", TARGET_REPEATER}, {OVERCLOCKED, "Superconductor", "Increase fire rate.", TARGET_REPEATER}, {HIGH_PRESSURE, "Plasma Core", "Increase evaporation power.", TARGET_RAILGUN}, {SENSORY_RANGE, "Long Range", "Increase targeting range.", TARGET_RAILGUN}, {THERMAL_SHOCK, "Blast Radius", "+30% impact radius.", TARGET_MORTAR}, {MULTISHOT, "Cluster Bombs", "Fire +1 mortar.", TARGET_MORTAR}, {MAGNETISM, "Magnetism", "Increase shard pickup radius.", TARGET_FRAME}, {REINFORCED_HULL, "Reinforced Hull", "Increase max health.", TARGET_FRAME}, {SPEED_BOOST, "Overdrive", "Increase movement speed.", TARGET_FRAME}, {AUTO_REPAIR, "Nano-Bots", "Repair hull over time.", TARGET_FRAME}, {PLATING, "Ablative Plating", "Reduce fluid damage.", TARGET_FRAME}, {BOILING_WAKE, "Sensor Array", "Increase weapon range.", TARGET_FRAME} };
    Image fluidImage = GenImageColor(GRID_SIZE, GRID_SIZE, (Color){0,0,0,0}); Texture2D fluidTexture = LoadTextureFromImage(fluidImage); Texture2D menuFluidTexture = LoadTextureFromImage(fluidImage); SetTextureFilter(fluidTexture, TEXTURE_FILTER_BILINEAR); SetTextureFilter(menuFluidTexture, TEXTURE_FILTER_BILINEAR); Texture2D terrainTexture = LoadTextureFromImage(fluidImage); SetTextureFilter(terrainTexture, TEXTURE_FILTER_BILINEAR); std::vector<Color> pixels(GRID_SIZE * GRID_SIZE, (Color){0,0,0,0});
    const char* fluidShaderCode = "#version 330\nin vec2 fragTexCoord;in vec4 fragColor;out vec4 finalColor;uniform sampler2D texture0;void main() {vec4 texel = texture(texture0, fragTexCoord);float alpha = texel.a;float threshold = 0.25;float softEdge = 0.04;float mask = smoothstep(threshold - softEdge, threshold + softEdge, alpha);float rim = smoothstep(threshold - softEdge, threshold, alpha) - smoothstep(threshold, threshold + softEdge * 5.0, alpha);vec3 color = texel.rgb + (rim * vec3(0.4, 0.8, 0.2));finalColor = vec4(color, mask * 0.95);}";
    const char* terrainShaderCode = "#version 330\nin vec2 fragTexCoord;in vec4 fragColor;out vec4 finalColor;uniform sampler2D texture0;void main() {vec2 size = vec2(textureSize(texture0, 0));float h = texture(texture0, fragTexCoord).r;float h_r = texture(texture0, fragTexCoord + vec2(1.0/size.x, 0.0)).r;float h_d = texture(texture0, fragTexCoord + vec2(0.0, 1.0/size.y)).r;vec3 normal = normalize(vec3(h - h_r, h - h_d, 0.1));float light = dot(normal, normalize(vec3(0.5, 0.5, 1.0)));float contour = mod(h * 20.0, 1.0);float contourLine = smoothstep(0.1, 0.0, contour) + smoothstep(0.9, 1.0, contour);vec3 color = mix(vec3(0.05, 0.05, 0.1), vec3(0.1, 0.15, 0.25), h);color *= (light * 0.8 + 0.4);color += contourLine * vec3(0.0, 0.4, 0.8) * 0.3 * h;finalColor = vec4(color, 1.0);}";
    Shader fluidShader = LoadShaderFromMemory(0, fluidShaderCode); Shader terrainShader = LoadShaderFromMemory(0, terrainShaderCode); int heartbeat = 0;
    while(!WindowShouldClose()) {
        float dt = std::min(GetFrameTime(), 0.1f) * timeScale; timeScale = UI_Lerp(timeScale, 1.0f, 5.0f * GetFrameTime()); screenShake = UI_Lerp(screenShake, 0.0f, 10.0f * GetFrameTime());
        if(state == LOBBY) {
            menuSim.Update(dt, { -100, -100 }); for(int dy=0; dy<10; dy++) for(int dx=0; dx<10; dx++) { menuSim.grid[menuSim.idx(dx, dy)].water *= 0.9f; menuSim.grid[menuSim.idx(GRID_SIZE-1-dx, dy)].water *= 0.9f; menuSim.grid[menuSim.idx(dx, GRID_SIZE-1-dy)].water *= 0.9f; menuSim.grid[menuSim.idx(GRID_SIZE-1-dx, GRID_SIZE-1-dy)].water *= 0.9f; }
            for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) { float w = std::max(0.0f, menuSim.grid[i].water); if(w > 0.05f) { float logW = log1pf(w); float alpha = std::clamp(logW * 0.5f, 0.0f, 1.0f) * 255.0f; pixels[i] = (Color){ 30, 180, 50, (unsigned char)alpha }; } else pixels[i] = (Color){0,0,0,0}; }
            UpdateTexture(menuFluidTexture, pixels.data()); BeginDrawing(); ClearBackground({5, 5, 15, 255}); rlSetBlendMode(RL_BLEND_ADDITIVE); BeginShaderMode(fluidShader); DrawTextureEx(menuFluidTexture, {0,0}, 0, (float)CELL_SIZE, WHITE); EndShaderMode(); rlSetBlendMode(RL_BLEND_ALPHA); menuSim.Draw();
            for(int i=0; i<SCREEN_SIZE; i+=4) DrawLine(0, i, SCREEN_SIZE, i, {0, 0, 0, 25}); DrawText("HANGAR-OS v2.4", 20, 20, 40, GOLD); DrawText(TextFormat("CREDITS: %d", nanoCredits), SCREEN_SIZE - 200, 20, 20, SKYBLUE);
            Rectangle tabR = { 20, 80, 140, 35 }; Rectangle tabH = { 170, 80, 140, 35 }; bool hoverW = CheckCollisionPointRec(GetMousePosition(), tabR); bool hoverH = CheckCollisionPointRec(GetMousePosition(), tabH); DrawRectangleRec(tabR, !showHeroSelect ? (hoverW ? SKYBLUE : (Color){0, 121, 241, 200}) : (Color){40, 40, 50, 150}); DrawRectangleRec(tabH, showHeroSelect ? (hoverH ? SKYBLUE : (Color){0, 121, 241, 200}) : (Color){40, 40, 50, 150}); DrawText("WEAPONS", 35, 88, 20, WHITE); DrawText("HEROES", 195, 88, 20, WHITE);
            if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) { if (CheckCollisionPointRec(GetMousePosition(), tabR)) showHeroSelect = false; if (CheckCollisionPointRec(GetMousePosition(), tabH)) showHeroSelect = true; }
            if (!showHeroSelect) {
                const char* names[] = {"REPEATER", "RAILGUN", "MORTAR"};
                for(int i=0; i<3; i++) {
                    WeaponType t = (WeaponType)i; if (inventory.find(t) == inventory.end()) continue;
                    Rectangle r = {20.0f, 130.0f + (float)i*80.0f, 300.0f, 65.0f}; bool hovered = CheckCollisionPointRec(GetMousePosition(), r); Color col = inventory[t].equipped ? (hovered ? ORANGE : (Color){255, 161, 0, 180}) : (inventory[t].count > 0 ? (hovered ? GRAY : (Color){50, 50, 60, 150}) : DARKGRAY);
                    DrawRectangleRec(r, col); if (hovered) DrawRectangleLinesEx(r, 2, WHITE); const char* rNames[] = {"[C]", "[R]", "[E]", "[L]"}; DrawText(TextFormat("%s %s (T%d) x%d", rNames[inventory[t].rarity], names[i], inventory[t].tier, inventory[t].count), 30, (int)r.y+10, 20, WHITE); DrawText(inventory[t].equipped ? "ACTIVE" : "OFF", 30, (int)r.y+35, 15, inventory[t].equipped ? YELLOW : LIGHTGRAY);
                    if(inventory[t].count >= 3) { Rectangle mr = {340.0f, r.y, 100.0f, 65.0f}; bool hMerge = CheckCollisionPointRec(GetMousePosition(), mr); DrawRectangleRec(mr, hMerge ? GREEN : (Color){0, 228, 48, 180}); DrawText("MERGE", 355, (int)mr.y+22, 20, BLACK); if(IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && hMerge) { inventory[t].count -= 3; inventory[t].tier++; } }
                    if(inventory[t].count > 0 && IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && hovered) inventory[t].equipped = !inventory[t].equipped;
                }
            } else {
                int count = 0; for(auto const& [type, templateData] : heroRegistry) {
                    bool unlocked = heroInventory.count(type) && heroInventory[type].unlocked; Rectangle r = {20.0f, 130.0f + (float)count*55.0f, 300.0f, 50.0f}; bool hovered = CheckCollisionPointRec(GetMousePosition(), r); DrawRectangleRec(r, (currentHeroType == type) ? (Color){255, 161, 0, 200} : (unlocked ? (hovered ? (Color){80, 80, 90, 180} : (Color){40, 40, 50, 150}) : (Color){20, 20, 25, 100}));
                    if (unlocked) { if (hovered) DrawRectangleLinesEx(r, 1, WHITE); DrawText(templateData.name.c_str(), 30, (int)r.y+10, 20, WHITE); if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && hovered) currentHeroType = type; }
                    else { int sNeeded = templateData.shardsRequired; int sOwned = heroInventory.count(type) ? heroInventory[type].shards : 0; DrawRectangle(30, (int)r.y+35, 200, 5, DARKGRAY); DrawRectangle(30, (int)r.y+35, (int)(200 * ((float)sOwned/sNeeded)), 5, SKYBLUE); DrawText(TextFormat("%s (%d/%d)", templateData.name.c_str(), sOwned, sNeeded), 30, (int)r.y+10, 20, Fade(WHITE, 0.4f)); }
                    count++;
                }
            }
            Rectangle sr = {SCREEN_SIZE - 220.0f, 130.0f, 200.0f, 65.0f}; bool hSummon = CheckCollisionPointRec(GetMousePosition(), sr); DrawRectangleRec(sr, (nanoCredits >= 100) ? (hSummon ? PURPLE : (Color){200, 122, 255, 180}) : DARKGRAY); if (hSummon && nanoCredits >= 100) DrawRectangleLinesEx(sr, 2, WHITE); DrawText("SUMMON (100)", (int)sr.x + 20, (int)sr.y + 22, 20, WHITE);
            if(nanoCredits >= 100 && IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && hSummon) { nanoCredits -= 100; if (GetRandomValue(0, 100) < 30) { isHeroSummon = true; lastHeroSummon = RollHero(); } else { isHeroSummon = false; lastSummon = RollGacha(); } state = SUMMONING; summonTimer = 2.0f; }
            bool anyEquipped = false; for(int i=0; i<3; i++) if(inventory[(WeaponType)i].equipped && inventory[(WeaponType)i].tier > 0) anyEquipped = true;
            Rectangle dr = {20.0f, (float)SCREEN_SIZE-80, 200.0f, 60.0f}; bool hDeploy = CheckCollisionPointRec(GetMousePosition(), dr); DrawRectangleRec(dr, anyEquipped ? (hDeploy ? SKYBLUE : (Color){0, 121, 241, 200}) : (Color){40, 40, 50, 150}); if (hDeploy && anyEquipped) DrawRectangleLinesEx(dr, 2, WHITE); DrawText(anyEquipped ? "DEPLOY" : "SELECT WEAPON", 30, SCREEN_SIZE-60, anyEquipped ? 30 : 20, WHITE);
            if(anyEquipped && IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && hDeploy) { state = PLAYING; sim.Reset(); hero.Reset(); shockwaves.clear(); fTexts.clear(); }
            EndDrawing();
        } else if(state == SUMMONING) {
            summonTimer -= dt; BeginDrawing(); ClearBackground(BLACK);
            if (summonTimer > 0.5f) { float rot = GetTime() * 10.0f; DrawPoly({SCREEN_SIZE/2.0f, SCREEN_SIZE/2.0f}, 6, 100 + sinf(GetTime()*20)*20, rot * RAD2DEG, PURPLE); DrawText("SCANNING...", SCREEN_SIZE/2 - 80, SCREEN_SIZE/2 + 140, 30, WHITE); }
            else {
                if (isHeroSummon) { auto h = heroRegistry[lastHeroSummon]; Color rCols[] = {LIGHTGRAY, LIME, BLUE, GOLD}; DrawText("FRAGMENT ACQUIRED", SCREEN_SIZE/2 - 150, 100, 30, rCols[h.rarity]); DrawText(h.name.c_str(), SCREEN_SIZE/2 - 100, SCREEN_SIZE/2 - 20, 40, WHITE); heroInventory[lastHeroSummon].shards++; if (heroInventory[lastHeroSummon].shards >= h.shardsRequired) heroInventory[lastHeroSummon].unlocked = true; if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) state = LOBBY; }
                else { const char* names[] = {"REPEATER", "RAILGUN", "MORTAR"}; const char* rNames[] = {"COMMON", "RARE", "EPIC", "LEGENDARY"}; Color rCols[] = {LIGHTGRAY, LIME, BLUE, GOLD}; DrawText("NEW TECH ACQUIRED", SCREEN_SIZE/2 - 150, 100, 30, rCols[lastSummon.rarity]); DrawText(names[lastSummon.type], SCREEN_SIZE/2 - 100, SCREEN_SIZE/2 - 20, 40, WHITE); if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) { if (lastSummon.rarity > inventory[lastSummon.type].rarity) inventory[lastSummon.type].rarity = lastSummon.rarity; inventory[lastSummon.type].count++; state = LOBBY; } }
                DrawText("CLICK TO CONTINUE", SCREEN_SIZE/2 - 100, SCREEN_SIZE - 100, 20, GRAY);
            }
            EndDrawing();
        } else if(state == PLAYING) {
            sim.Update(dt, hero.pos); hero.Update(sim, dt); float xpNeeded = hero.level * 1500.0f;
            if(hero.xp >= xpNeeded) { hero.xp -= xpNeeded; hero.level++; state = LEVEL_UP; hand.clear(); std::vector<Card> pool; for(const auto& c : deck) { if (c.target == TARGET_FRAME) pool.push_back(c); else if (c.target == TARGET_REPEATER && inventory[REPEATER].equipped) pool.push_back(c); else if (c.target == TARGET_RAILGUN && inventory[RAILGUN].equipped) pool.push_back(c); else if (c.target == TARGET_MORTAR && inventory[MORTAR].equipped) pool.push_back(c); } std::shuffle(pool.begin(), pool.end(), std::default_random_engine(GetRandomValue(0, 10000))); for(int i=0; i<pool.size() && hand.size() < 3; i++) { bool duplicate = false; for(const auto& h : hand) if(h.type == pool[i].type && h.target == pool[i].target) duplicate = true; if(!duplicate) hand.push_back(pool[i]); } PlaySFX(sndLevelUp); }
            if(hero.health <= 0) state = GAME_OVER;
            if(sim.timer >= 120.0f) { for(auto& pair : inventory) if(pair.second.equipped) pair.second.count++; nanoCredits += 250; state = VICTORY; }
            for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) { float h = sim.grid[i].terrain / 15.0f; pixels[i].r = (unsigned char)(h * 255.0f); pixels[i].g = 0; pixels[i].b = 0; pixels[i].a = 255; }
            UpdateTexture(terrainTexture, pixels.data());
            for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) { float w = std::max(0.0f, sim.grid[i].water); if(w > 0.05f) { float logW = log1pf(w); float alpha = std::clamp(40.0f + logW * 100.0f, 0.0f, 255.0f); float depthF = std::clamp(logW * 0.4f, 0.0f, 1.0f); pixels[i].r = (unsigned char)std::clamp(50.0f * (1.0f - depthF), 0.0f, 255.0f); pixels[i].g = (unsigned char)std::clamp(180.0f + depthF * 75.0f, 0.0f, 255.0f); pixels[i].b = (unsigned char)std::clamp(20.0f * (1.0f - depthF), 0.0f, 255.0f); pixels[i].a = (unsigned char)alpha; if(sim.grid[i].flash > 0.05f) { float f = std::clamp(sim.grid[i].flash, 0.0f, 1.0f); pixels[i].r = (unsigned char)std::min(255, (int)(pixels[i].r + f * 200)); pixels[i].g = (unsigned char)std::min(255, (int)(pixels[i].g + f * 200)); pixels[i].b = (unsigned char)std::max(0, (int)(pixels[i].b - f * 100)); } } else pixels[i] = (Color){0,0,0,0}; }
            UpdateTexture(fluidTexture, pixels.data());
            float sx = (float)GetRandomValue(-100, 100)/100.0f * screenShake; float sy = (float)GetRandomValue(-100, 100)/100.0f * screenShake;
            BeginDrawing(); ClearBackground({5, 5, 15, 255}); rlPushMatrix(); rlTranslatef(sx, sy, 0);
            BeginShaderMode(terrainShader); DrawTextureEx(terrainTexture, {0,0}, 0, (float)CELL_SIZE, WHITE); EndShaderMode();
            for(int i=0; i<=SCREEN_SIZE; i += 40) { rlBegin(RL_LINES); for(int j=0; j<SCREEN_SIZE; j += 4) { float gx = (float)i/CELL_SIZE; float gy = (float)j/CELL_SIZE; float gx_n = (float)i/CELL_SIZE; float gy_n = (float)(j+4)/CELL_SIZE; float nx=0, ny=0, nx_n=0, ny_n=0; if(gx > 2 && gx < GRID_SIZE-3 && gy > 2 && gy < GRID_SIZE-3) { nx = (sim.GetWaterInterpolated(gx+2, gy) - sim.GetWaterInterpolated(gx-2, gy)) * 2.5f; ny = (sim.GetWaterInterpolated(gx, gy+2) - sim.GetWaterInterpolated(gx, gy-2)) * 2.5f; nx_n = (sim.GetWaterInterpolated(gx_n+2, gy_n) - sim.GetWaterInterpolated(gx_n-2, gy_n)) * 2.5f; ny_n = (sim.GetWaterInterpolated(gx_n, gy_n+2) - sim.GetWaterInterpolated(gx_n, gy_n-2)) * 2.5f; } rlColor4ub(0, 200, 100, 40); rlVertex2f(i + nx, j + ny); rlVertex2f(i + nx_n, j + 4 + ny_n); } rlEnd(); }
            for(int j=0; j<=SCREEN_SIZE; j += 40) { rlBegin(RL_LINES); for(int i=0; i<SCREEN_SIZE; i += 4) { float gx = (float)i/CELL_SIZE; float gy = (float)j/CELL_SIZE; float gx_n = (float)(i+4)/CELL_SIZE; float gy_n = (float)j/CELL_SIZE; float nx=0, ny=0, nx_n=0, ny_n=0; if(gx > 2 && gx < GRID_SIZE-3 && gy > 2 && gy < GRID_SIZE-3) { nx = (sim.GetWaterInterpolated(gx+2, gy) - sim.GetWaterInterpolated(gx-2, gy)) * 2.5f; ny = (sim.GetWaterInterpolated(gx, gy+2) - sim.GetWaterInterpolated(gx, gy-2)) * 2.5f; nx_n = (sim.GetWaterInterpolated(gx_n+2, gy_n) - sim.GetWaterInterpolated(gx_n-2, gy_n)) * 2.5f; ny_n = (sim.GetWaterInterpolated(gx_n, gy_n+2) - sim.GetWaterInterpolated(gx_n, gy_n-2)) * 2.5f; } rlColor4ub(0, 200, 100, 40); rlVertex2f(i + nx, j + ny); rlVertex2f(i + 4 + nx_n, j + ny_n); } rlEnd(); }
            rlSetBlendMode(RL_BLEND_ADDITIVE); BeginShaderMode(fluidShader); DrawTextureEx(fluidTexture, {0,0}, 0, (float)CELL_SIZE, WHITE); EndShaderMode(); rlSetBlendMode(RL_BLEND_ALPHA); sim.Draw(); hero.Draw(sim);
            for(auto& s : shockwaves) { if(!s.active) continue; DrawCircleLinesV(s.pos, s.radius, Fade(WHITE, s.alpha)); s.radius += 200.0f * GetFrameTime(); s.alpha -= 2.0f * GetFrameTime(); if(s.alpha <= 0) s.active = false; }
            for(auto& t : fTexts) { if(!t.active) continue; DrawText(t.text.c_str(), t.pos.x - MeasureText(t.text.c_str(), 20)/2, t.pos.y - (1.0f - t.timer)*50.0f, 20, Fade(t.col, t.timer)); t.timer -= GetFrameTime(); if(t.timer <= 0) t.active = false; }
            rlPopMatrix(); DrawRectangle(0,0,SCREEN_SIZE,40,{0,0,0,180}); DrawRectangle(0,40,(int)(SCREEN_SIZE * (hero.xp / xpNeeded)), 5, GOLD); DrawRectangle(SCREEN_SIZE-210, 10, 200, 20, RED); DrawRectangle(SCREEN_SIZE-210, 10, (int)(std::clamp(hero.health, 0.0f, hero.maxHealth) * (200.0f/hero.maxHealth)), 20, LIME); DrawText(TextFormat("LVL %d | TIME: %.0f", hero.level, 120-sim.timer), 10, 10, 20, GOLD);
            EndDrawing();
        } else if(state == LEVEL_UP) {
            levelUpUI.timer += dt; BeginDrawing(); DrawRectangle(0,0,SCREEN_SIZE,SCREEN_SIZE,{5, 5, 20, 230}); DrawCircleGradient(SCREEN_SIZE/2, SCREEN_SIZE/2, 400, {20, 40, 100, 50}, {0,0,0,0}); DrawText("SYSTEM EVOLUTION", 50, 40, 40, GREEN); const char* wNames[] = {"REPEATER", "RAILGUN", "MORTAR"};
            for(int i=0; i<3; i++) {
                levelUpUI.entry[i] = UI_Lerp(levelUpUI.entry[i], 1.0f, 5.0f * (dt/timeScale)); float offset = (1.0f - levelUpUI.entry[i]) * 400.0f + (i * 50.0f); Rectangle baseR = {50.0f, 120.0f + (float)i*140.0f + offset, (float)SCREEN_SIZE-100, 120.0f}; bool hovered = CheckCollisionPointRec(GetMousePosition(), baseR); levelUpUI.hover[i] = UI_Lerp(levelUpUI.hover[i], hovered ? 1.0f : 0.0f, 12.0f * (dt/timeScale)); float h = levelUpUI.hover[i]; Rectangle r = {baseR.x - h*10.0f, baseR.y - h*5.0f, baseR.width + h*20.0f, baseR.height + h*10.0f}; DrawRectangleRec({r.x+5, r.y+5, r.width, r.height}, {0,0,0,100}); Color cardBase = hovered ? (Color){40, 50, 80, 255} : (Color){25, 30, 50, 255}; DrawRectangleRec(r, cardBase); Color borderCol = (hand[i].target == TARGET_FRAME) ? SKYBLUE : (Color){200, 100, 255, 255}; if (hovered) { DrawRectangleLinesEx({r.x-2, r.y-2, r.width+4, r.height+4}, 3, borderCol); DrawRectangleLinesEx({r.x-4, r.y-4, r.width+8, r.height+8}, 1, Fade(borderCol, 0.3f)); } else DrawRectangleLinesEx(r, 2, Fade(borderCol, 0.6f)); std::string targetTag = (hand[i].target == TARGET_FRAME) ? "[ FRAME ]" : "[ " + std::string(wNames[hand[i].target-1]) + " ]"; DrawText(targetTag.c_str(), (int)r.x + 20, (int)r.y + 15, 18, borderCol); DrawText(hand[i].name.c_str(), (int)r.x + 20, (int)r.y + 40, 32, WHITE); DrawText(hand[i].desc.c_str(), (int)r.x + 20, (int)r.y + 85, 20, LIGHTGRAY);
                if(hovered && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) { int w = (int)hand[i].target - 1; if(hand[i].type == MULTISHOT && w >= 0) hero.weaponMods[w].extraMultishot++; if(hand[i].type == HIGH_PRESSURE && w >= 0) hero.weaponMods[w].damageMult += 0.3f; if(hand[i].type == OVERCLOCKED && w >= 0) hero.weaponMods[w].fireRateMult += 0.2f; if(hand[i].type == THERMAL_SHOCK && w >= 0) hero.weaponMods[w].radiusMult += 0.3f; if(hand[i].type == BOILING_WAKE) hero.boilingWake = true; if(hand[i].type == MAGNETISM) hero.magnetRadius += 60.0f; if(hand[i].type == REINFORCED_HULL) { hero.maxHealth += 25.0f; hero.health += 25.0f; } if(hand[i].type == SPEED_BOOST) hero.moveSpeed += 40.0f; if(hand[i].type == SENSORY_RANGE && w >= 0) hero.sensoryRange += 40.0f; if(hand[i].type == AUTO_REPAIR) hero.autoRepair += 2.0f; if(hand[i].type == PLATING) hero.dmgReduction *= 0.8f; if(hand[i].type == NANO_MAGNETS) hero.magnetRadius += 150.0f; state = PLAYING; for(int k=0; k<3; k++) { levelUpUI.entry[k] = 0; levelUpUI.hover[k] = 0; } }
            }
            EndDrawing();
        } else { BeginDrawing(); ClearBackground(BLACK); DrawText((state==VICTORY)?"MISSION COMPLETE":"CRITICAL FAILURE", 50, SCREEN_SIZE/2 - 50, 40, (state==VICTORY)?GOLD:RED); DrawText("CLICK TO RETURN TO HANGAR", 80, SCREEN_SIZE/2 + 60, 20, GRAY); if(IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) state = LOBBY; EndDrawing(); }
    }
    if (audioReady) CloseAudioDevice(); CloseWindow(); return 0;
}
