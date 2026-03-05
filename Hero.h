#ifndef HERO_H
#define HERO_H

#include "Globals.h"
#include "FluidSim.h"

class Hero {
public:
    Vector2 pos;
    float health, maxHealth;
    float xp;
    int level;
    Bullet bullets[MAX_BULLETS];
    float fireTimers[3];
    WeaponMod weaponMods[3];
    float gunRotation;
    float magnetRadius;
    float moveSpeed;
    float sensoryRange;
    float autoRepair;
    float dmgReduction;
    float fireRateMult;
    float xpMult;
    float splashEvasion;
    float displacementPower;
    bool boilingWake;
    bool thermalShock;
    
    // Locomotion
    Vector2 footPos[2];
    Vector2 footTarget[2];
    float footTimer[2];
    int activeFoot;
    Vector2 velocity;
    float stepPhase;

    Hero();
    void Reset();
    void Update(FluidSim& sim, float dt);
    void Draw(const FluidSim& sim) const;
};

#endif
