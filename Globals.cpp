#include "Globals.h"
#include <random>

// Global State Definitions
std::map<HeroType, HeroTemplate> heroRegistry = {
    {SIPHON, {"Siphon", COMMON, 100, 250, 160, 60, "Balanced", 5, 100}},
    {SEEKER, {"Seeker", COMMON, 80, 320, 140, 70, "Agile", 5, 100}},
    {TITAN, {"Titan", COMMON, 160, 200, 180, 50, "Heavy", 5, 100}},
    {BLAST, {"Blast", COMMON, 110, 230, 160, 60, "Radius", 5, 100}},
    {GHOST, {"Ghost", RARE, 90, 270, 160, 80, "Evasive", 15, 30}},
    {WHIRL, {"Whirl", RARE, 100, 250, 160, 60, "Wake", 15, 30}},
    {MIDAS, {"Midas", RARE, 100, 240, 220, 60, "XP Boost", 15, 30}},
    {ION, {"Ion", EPIC, 120, 260, 180, 90, "Rapid", 30, 10}},
    {SUSTAIN, {"Sustain", EPIC, 140, 230, 160, 60, "Repair", 30, 10}},
    {TIDEBREAKER_FRAME, {"Tidebreaker", LEGENDARY, 200, 300, 400, 120, "Apex", 50, 2}}
};

std::map<HeroType, HeroData> heroInventory = { {SIPHON, {SIPHON, true, 5}} };
std::map<WeaponType, WeaponData> inventory = {
    {REPEATER, {REPEATER, 1, 1, true, COMMON}}, 
    {RAILGUN, {RAILGUN, 1, 0, false, COMMON}}, 
    {MORTAR, {MORTAR, 1, 0, false, COMMON}}
};

int nanoCredits = 500;
HeroType currentHeroType = SIPHON;

// Audio
Sound sndRepeater, sndRailgun, sndMortar, sndImpact, sndLevelUp;
bool audioReady = false;

// Juice
float screenShake = 0.0f;
float timeScale = 1.0f;
std::vector<Shockwave> shockwaves;
std::vector<FloatingText> fTexts;

// Helper Functions
Wave GenerateBeep(float freq, float dur, float vol) {
    int sr = 44100, fc = (int)(sr * dur); Wave w = { static_cast<unsigned int>(fc), static_cast<unsigned int>(sr), 16, 1, RL_MALLOC(fc * 2) };
    short *d = (short *)w.data; for (int i = 0; i < fc; i++) { float t = (float)i / sr; d[i] = (short)(sinf(2 * PI * freq * t) * 28000 * vol * (1.0f - (float)i/fc)); }
    return w;
}

Wave GenerateNoise(float dur, float vol) {
    int sr = 44100, fc = (int)(sr * dur); Wave w = { static_cast<unsigned int>(fc), static_cast<unsigned int>(sr), 16, 1, RL_MALLOC(fc * 2) };
    short *d = (short *)w.data; for (int i = 0; i < fc; i++) { float env = 1.0f - (float)i / fc; d[i] = (short)((float)GetRandomValue(-28000, 28000) * vol * env); }
    return w;
}

void InitGenerativeSFX() {
    if (!IsAudioDeviceReady()) return;
    Wave w;
    w = GenerateBeep(880, 0.05f, 0.3f); sndRepeater = LoadSoundFromWave(w); UnloadWave(w);
    w = GenerateBeep(220, 0.12f, 0.5f); sndRailgun = LoadSoundFromWave(w); UnloadWave(w);
    w = GenerateNoise(0.15f, 0.4f); sndMortar = LoadSoundFromWave(w); UnloadWave(w);
    w = GenerateNoise(0.02f, 0.15f); sndImpact = LoadSoundFromWave(w); UnloadWave(w);
    w = GenerateBeep(660, 0.3f, 0.3f); sndLevelUp = LoadSoundFromWave(w); UnloadWave(w);
    audioReady = true;
}

void PlaySFX(Sound s) { if (audioReady) { SetSoundPitch(s, 0.95f + (float)GetRandomValue(0, 10)/100.0f); PlaySound(s); } }

float UI_Lerp(float a, float b, float t) { return a + (b - a) * t; }

HeroType RollHero() { int w=0; for(auto const& [t,h]:heroRegistry)w+=h.weight; int r=GetRandomValue(0,w), c=0; for(auto const& [t,h]:heroRegistry){c+=h.weight; if(r<=c)return t;} return SIPHON; }

WeaponData RollGacha() { int r=GetRandomValue(0,100); Rarity ry=COMMON; if(r<5)ry=LEGENDARY; else if(r<15)ry=EPIC; else if(r<40)ry=RARE; return {(WeaponType)GetRandomValue(0,2),1,1,false,ry}; }

void AddJuice(Vector2 pos, float shake, float slow, std::string text, Color col) {
    screenShake = std::max(screenShake, shake);
    timeScale = std::min(timeScale, slow);
    shockwaves.push_back({pos, 0, shake * 20.0f, 1.0f, true});
    fTexts.push_back({pos, text, col, 1.0f, true});
}
