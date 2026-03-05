#ifndef GLOBALS_H
#define GLOBALS_H

#include "raylib.h"
#include <vector>
#include <string>
#include <map>
#include <algorithm>
#include <cmath>

// Constants
const int GRID_SIZE = 140;
const int CELL_SIZE = 5;
const int SCREEN_SIZE = GRID_SIZE * CELL_SIZE;
const int MAX_BULLETS = 250;

// Enums
enum GameState { LOBBY, PLAYING, LEVEL_UP, SUMMONING, VICTORY, GAME_OVER };
enum WeaponType { REPEATER = 0, RAILGUN = 1, MORTAR = 2 };
enum HeroType { SIPHON, SEEKER, TITAN, BLAST, GHOST, WHIRL, MIDAS, ION, SUSTAIN, TIDEBREAKER_FRAME };
enum Rarity { COMMON, RARE, EPIC, LEGENDARY };
enum CardType { MULTISHOT, HIGH_PRESSURE, THERMAL_SHOCK, BOILING_WAKE, MAGNETISM, REINFORCED_HULL, SPEED_BOOST, SENSORY_RANGE, AUTO_REPAIR, PLATING, OVERCLOCKED, NANO_MAGNETS };
enum CardTarget { TARGET_FRAME, TARGET_REPEATER, TARGET_RAILGUN, TARGET_MORTAR };
enum ShardType { SHARD_XP, SHARD_WEAPON, SHARD_HERO_FRAGMENT };

// Structs
struct WeaponMod { int extraMultishot = 0; float damageMult = 1.0f; float fireRateMult = 1.0f; float radiusMult = 1.0f; };
struct WeaponData { WeaponType type; int tier; int count; bool equipped; Rarity rarity; };
struct HeroData { HeroType type; bool unlocked; int shards; };
struct Card { CardType type; std::string name; std::string desc; CardTarget target; };
struct Cell { float height, density, terrain, flash; Vector2 velocity; };
struct Bullet { Vector2 pos, prevPos, vel; float power, radius; bool active, isMortar; float timer; WeaponType wType; };
struct XPShard { Vector2 pos; float timer; bool active; float value; ShardType type; int itemId; };
struct Droplet { Vector2 pos; float z; bool active; };
struct Shockwave { Vector2 pos; float radius, maxRadius, alpha; bool active; };
struct FloatingText { Vector2 pos; std::string text; Color col; float timer; bool active; };
struct HeroTemplate { std::string name; Rarity rarity; float health, speed, magnet, sensory; std::string traitDesc; int shardsRequired; int weight; };

// Global State Declarations
extern std::map<HeroType, HeroTemplate> heroRegistry;
extern std::map<HeroType, HeroData> heroInventory;
extern std::map<WeaponType, WeaponData> inventory;
extern int nanoCredits;
extern HeroType currentHeroType;

// Audio
extern Sound sndRepeater, sndRailgun, sndMortar, sndImpact, sndLevelUp;
extern bool audioReady;

// Shared Functions
float UI_Lerp(float a, float b, float t);
void InitGenerativeSFX();
void PlaySFX(Sound s);
HeroType RollHero();
WeaponData RollGacha();

// Juice
extern float screenShake;
extern float timeScale;
extern std::vector<Shockwave> shockwaves;
extern std::vector<FloatingText> fTexts;
void AddJuice(Vector2 pos, float shake, float slow, std::string text, Color col);

#endif // GLOBALS_H
