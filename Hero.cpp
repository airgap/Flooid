#include "Hero.h"

Hero::Hero() { Reset(); }

void Hero::Reset() {
    HeroTemplate t = heroRegistry[currentHeroType];
    pos = {SCREEN_SIZE/2.0f, SCREEN_SIZE/2.0f};
    health = t.health; maxHealth = t.health;
    xp = 0; level = 1;
    gunRotation = 0.0f; magnetRadius = t.magnet;
    moveSpeed = t.speed * 0.75f; sensoryRange = t.sensory;
    autoRepair = 0.0f; dmgReduction = 1.0f;
    fireRateMult = 1.0f; xpMult = 1.0f;
    splashEvasion = 0.0f; displacementPower = -2.0f;
    velocity = {0,0}; stepPhase = 0; activeFoot = 0;
    
    for(int i=0; i<3; i++) { 
        weaponMods[i].extraMultishot = 0; weaponMods[i].damageMult = 1.0f; 
        weaponMods[i].fireRateMult = 1.0f; weaponMods[i].radiusMult = (currentHeroType == BLAST) ? 1.25f : 1.0f; 
    }
    for(int i=0; i<MAX_BULLETS; i++) bullets[i].active = false;
    for(int i=0; i<3; i++) fireTimers[i] = 0;
    
    footPos[0] = footTarget[0] = {pos.x - 12, pos.y + 10};
    footPos[1] = footTarget[1] = {pos.x + 12, pos.y - 10};
    footTimer[0] = footTimer[1] = 0;
}

void Hero::Update(FluidSim& sim, float dt) {
    if (autoRepair > 0) health = std::min(maxHealth, health + autoRepair * dt);
    
    float gx = pos.x / CELL_SIZE; float gy = pos.y / CELL_SIZE;
    float h_me = sim.GetHeightInterpolated(gx, gy);
    float h_nx = sim.GetHeightInterpolated(gx + 1, gy) - h_me;
    float h_ny = sim.GetHeightInterpolated(gx, gy + 1) - h_me;
    Vector2 gradient = { h_nx, h_ny };

    Vector2 in = {0,0};
    if (IsKeyDown(KEY_W)) in.y -= 1; if (IsKeyDown(KEY_S)) in.y += 1;
    if (IsKeyDown(KEY_A)) in.x -= 1; if (IsKeyDown(KEY_D)) in.x += 1;

    if (in.x != 0 || in.y != 0) {
        float slopeSlow = (in.x * gradient.x + in.y * gradient.y) * 0.8f;
        float currentSpeed = moveSpeed * (1.0f - slopeSlow);
        currentSpeed = std::clamp(currentSpeed, 50.0f, 600.0f);

        footTarget[activeFoot].x += in.x * currentSpeed * 1.5f * dt;
        footTarget[activeFoot].y += in.y * currentSpeed * 1.5f * dt;

        Vector2 feetMid = { (footPos[0].x + footPos[1].x)/2.0f, (footPos[0].y + footPos[1].y)/2.0f };
        velocity.x += (feetMid.x - pos.x) * 15.0f * dt;
        velocity.y += (feetMid.y - pos.y) * 15.0f * dt;

        float distToActive = std::sqrt(powf(pos.x - footTarget[activeFoot].x, 2) + powf(pos.y - footTarget[activeFoot].y, 2));
        if (distToActive > 22.0f) {
            activeFoot = 1 - activeFoot;
            PlaySFX(sndImpact);
        }
        
        sim.AddDensity((int)gx, (int)gy, displacementPower, 3);
        if(gx>=0 && gx<GRID_SIZE && gy>=0 && gy<GRID_SIZE) {
            sim.grid[(int)gy*GRID_SIZE+(int)gx].terrain = std::max(0.0f, sim.grid[(int)gy*GRID_SIZE+(int)gx].terrain - 1.5f * dt);
        }
    } else {
        velocity.x *= 0.95f; velocity.y *= 0.95f;
        // Grippy Feet: Stay anchored unless the body slides too far
        for(int i=0; i<2; i++) {
            Vector2 sideOffset = { (i==0 ? -12.0f : 12.0f), 0.0f };
            float distToAnchor = std::sqrt(powf(pos.x + sideOffset.x - footTarget[i].x, 2) + powf(pos.y + sideOffset.y - footTarget[i].y, 2));
            if (distToAnchor > 28.0f) {
                footTarget[i] = { pos.x + sideOffset.x, pos.y + (i==0 ? 10.0f : -10.0f) };
            }
        }
    }

    pos.x += velocity.x * dt * 60.0f;
    pos.y += velocity.y * dt * 60.0f;

    for(int i=0; i<2; i++) {
        footPos[i].x = UI_Lerp(footPos[i].x, footTarget[i].x, 12.0f * dt);
        footPos[i].y = UI_Lerp(footPos[i].y, footTarget[i].y, 12.0f * dt);
        // Boundary Clamping for Feet
        footPos[i].x = std::clamp(footPos[i].x, 5.0f, (float)SCREEN_SIZE - 5.0f);
        footPos[i].y = std::clamp(footPos[i].y, 5.0f, (float)SCREEN_SIZE - 5.0f);
        footTarget[i].x = std::clamp(footTarget[i].x, 5.0f, (float)SCREEN_SIZE - 5.0f);
        footTarget[i].y = std::clamp(footTarget[i].y, 5.0f, (float)SCREEN_SIZE - 5.0f);
    }

    for (int wIdx = 0; wIdx < 3; wIdx++) {
        WeaponType wType = (WeaponType)wIdx; 
        if (inventory.find(wType) == inventory.end() || inventory[wType].tier == 0 || !inventory[wType].equipped) continue;
        fireTimers[wIdx] -= dt; 
        float maxW = 0.1f; int tx=-1, ty=-1; 
        int hix=(int)(pos.x/CELL_SIZE), hiy=(int)(pos.y/CELL_SIZE), sRange=(int)(sensoryRange/CELL_SIZE);
        for(int dy=-sRange; dy<=sRange; dy+=4) for(int dx=-sRange; dx<=sRange; dx+=4) { 
            int nx=hix+dx, ny=hiy+dy; 
            if(nx>=0 && nx<GRID_SIZE && ny>=0 && ny<GRID_SIZE) { 
                float w = sim.grid[ny*GRID_SIZE+nx].height; 
                if(w > maxW) { maxW=w; tx=nx; ty=ny; } 
            } 
        }
        if(tx != -1) {
            Vector2 tPos = {(float)tx*CELL_SIZE, (float)ty*CELL_SIZE}; 
            Vector2 dir = {tPos.x-pos.x, tPos.y-pos.y}; float d = std::sqrt(dir.x*dir.x+dir.y*dir.y);
            if (d > 0.1f) {
                float targetRot = atan2f(dir.y, dir.x);
                float angDf = targetRot - gunRotation; 
                while (angDf > PI) angDf -= 2 * PI; while (angDf < -PI) angDf += 2 * PI; 
                gunRotation += angDf * 15.0f * dt;
                if (fireTimers[wIdx] <= 0) {
                    float rM=1+(int)inventory[wType].rarity*0.25f, bS=(wType==RAILGUN)?2200:1200, rate=((wType==REPEATER)?0.12f:(wType==RAILGUN?1.4f:2.2f))/(weaponMods[wIdx].fireRateMult*rM*fireRateMult), dmg=((wType==REPEATER)?10.0f:35.0f)*(1+(inventory[wType].tier-1)*0.6f)*rM*weaponMods[wIdx].damageMult, rad=(float)(wType==MORTAR?35:10)*(1+(inventory[wType].tier-1)*0.2f)*weaponMods[wIdx].radiusMult; if(thermalShock) rad*=1.3f; if(wType==REPEATER) PlaySFX(sndRepeater); else if(wType==RAILGUN) PlaySFX(sndRailgun); else PlaySFX(sndMortar); int shots=1+weaponMods[wIdx].extraMultishot; for(int s=0; s<shots; s++) { for(int i=0; i<MAX_BULLETS; i++) if(!bullets[i].active) { float spread=(s-(shots-1)/2.0f)*0.15f; Vector2 fd={cosf(gunRotation+spread), sinf(gunRotation+spread)}; bullets[i]={pos,pos,{fd.x*bS,fd.y*bS},dmg,rad,true,(wType==MORTAR),0,wType}; break; } } fireTimers[wIdx]=rate;
                }
            }
        }
    }
    
    for(int i=0; i<MAX_BULLETS; i++) if(bullets[i].active) {
        bullets[i].prevPos=bullets[i].pos; bullets[i].pos.x+=bullets[i].vel.x*dt; bullets[i].pos.y+=bullets[i].vel.y*dt; if(bullets[i].isMortar) bullets[i].timer+=dt; int bx=(int)(bullets[i].pos.x/CELL_SIZE), by=(int)(bullets[i].pos.y/CELL_SIZE);
        if(bx<0||bx>=GRID_SIZE||by<0||by>=GRID_SIZE) bullets[i].active=false; else if(sim.grid[by*GRID_SIZE+bx].height>0.1f) { sim.AddDensity(bx,by,-bullets[i].power,(int)bullets[i].radius); bullets[i].active=false; }
    }
    
    for(auto& s : sim.shards) if(s.active) {
        float dx=pos.x-s.pos.x, dy=pos.y-s.pos.y, d=sqrtf(dx*dx+dy*dy); if(d<magnetRadius) { float p=(1-d/magnetRadius)*400.0f; s.pos.x+=(dx/d)*p*dt; s.pos.y+=(dy/d)*p*dt; }
        if(d<30) { if(s.type==SHARD_XP) xp+=s.value*xpMult; else if(s.type==SHARD_WEAPON){inventory[(WeaponType)s.itemId].count++; AddJuice(s.pos,12,0.15,"TECH",PURPLE);} else {heroInventory[(HeroType)s.itemId].shards++; if(heroInventory[(HeroType)s.itemId].shards>=heroRegistry[(HeroType)s.itemId].shardsRequired) heroInventory[(HeroType)s.itemId].unlocked=true; AddJuice(s.pos,20,0.05,"FRAGMENT",SKYBLUE);} s.active=false; PlaySFX(sndLevelUp); }
    }
    
    int midx = std::clamp((int)(pos.x/CELL_SIZE), 0, GRID_SIZE-1) + std::clamp((int)(pos.y/CELL_SIZE), 0, GRID_SIZE-1)*GRID_SIZE;
    if(sim.grid[midx].height > 1.2f) health -= 85.0f * dt * dmgReduction;
    if(sim.grid[midx].flash >= 1.9f) { if ((float)GetRandomValue(0, 100)/100.0f > splashEvasion) health -= 8.0f; }
    pos.x = std::clamp(pos.x, 10.0f, (float)SCREEN_SIZE-10.0f); pos.y = std::clamp(pos.y, 10.0f, (float)SCREEN_SIZE-10.0f);
}

void Hero::Draw(const FluidSim& sim) const {
    for(int i=0; i<MAX_BULLETS; i++) if(bullets[i].active) {
        if (bullets[i].wType == RAILGUN) { DrawLineEx(bullets[i].prevPos, bullets[i].pos, 4.0f, SKYBLUE); DrawCircleV(bullets[i].pos, 2.0f, WHITE); }
        else if (bullets[i].wType == MORTAR) DrawCircleV(bullets[i].pos, bullets[i].radius * 0.4f, ORANGE);
        else DrawLineEx(bullets[i].prevPos, bullets[i].pos, 2.0f, ORANGE);
    }

    float time = (float)GetTime();
    float gx = pos.x / CELL_SIZE; float gy = pos.y / CELL_SIZE;
    float h = sim.GetTerrainInterpolated(gx, gy);
    float hx = (sim.GetTerrainInterpolated(gx+1, gy) - h) * 5.0f;
    float hy = (sim.GetTerrainInterpolated(gx, gy+1) - h) * 5.0f;
    Vector2 tilt = { hx, hy };

    DrawCircleV({pos.x + 4, pos.y + 4}, 15, {0,0,0,100}); // Shadow
    
    for(int i=0; i<2; i++) {
        Vector2 shoulder = {pos.x + (i==0?-8.0f:8.0f), pos.y};
        DrawLineEx(shoulder, footPos[i], 4.0f, BLACK);
        DrawCircleV(footPos[i], 5.0f, BLACK); DrawCircleV(footPos[i], 3.0f, WHITE);
    }

    DrawPoly(pos, 6, 12, time*20, {30, 30, 40, 255}); DrawPolyLinesEx(pos, 6, 12, time*20, 2, WHITE);
    Vector2 p1 = { pos.x + tilt.x * 0.5f, pos.y + tilt.y * 0.5f };
    DrawCircleLinesV(p1, 18 + sinf(time*4)*2, Fade(SKYBLUE, 0.4f));
    Vector2 p2 = { pos.x + tilt.x, pos.y + tilt.y };
    DrawCircleV(p2, 5 + sinf(time*10)*1.5f, SKYBLUE); DrawCircleLinesV(p2, 7, WHITE);
    Vector2 bD = { cosf(gunRotation), sinf(gunRotation) }; Vector2 pD = { -bD.y, bD.x };
    DrawLineEx({p2.x+pD.x*4+bD.x*10, p2.y+pD.y*4+bD.y*10}, {p2.x+pD.x*4+bD.x*25, p2.y+pD.y*4+bD.y*25}, 1, SKYBLUE);
    DrawLineEx({p2.x-pD.x*4+bD.x*10, p2.y-pD.y*4+bD.y*10}, {p2.x-pD.x*4+bD.x*25, p2.y-pD.y*4+bD.y*25}, 1, SKYBLUE);
}
