#include "FluidSim.h"

FluidSim::FluidSim() { Reset(); }

void FluidSim::Reset() { 
    timer = 0; shards.clear(); droplets.clear(); ripples.clear();
    for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) grid[i] = {0,0,0,0,{0,0}}; 
    Image n = GenImagePerlinNoise(GRID_SIZE, GRID_SIZE, GetRandomValue(0, 1000), GetRandomValue(0, 1000), 4.0f);
    Color* c = LoadImageColors(n);
    for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) grid[i].terrain = (float)c[i].r / 255.0f * 15.0f;
    UnloadImageColors(c); UnloadImage(n);
}

float FluidSim::GetHeightInterpolated(float x, float y) const {
    int x0 = (int)x, y0 = (int)y; if (x0 < 0 || x0 >= GRID_SIZE - 1 || y0 < 0 || y0 >= GRID_SIZE - 1) return 0;
    float sx = x - x0, sy = y - y0;
    return grid[y0*GRID_SIZE+x0].height*(1-sx)*(1-sy) + grid[y0*GRID_SIZE+x0+1].height*sx*(1-sy) + grid[(y0+1)*GRID_SIZE+x0].height*(1-sx)*sy + grid[(y0+1)*GRID_SIZE+x0+1].height*sx*sy;
}

float FluidSim::GetTerrainInterpolated(float x, float y) const {
    int x0 = (int)x, y0 = (int)y; if (x0 < 0 || x0 >= GRID_SIZE - 1 || y0 < 0 || y0 >= GRID_SIZE - 1) return 0;
    float sx = x - x0, sy = y - y0;
    return grid[y0*GRID_SIZE+x0].terrain*(1-sx)*(1-sy) + grid[y0*GRID_SIZE+x0+1].terrain*sx*(1-sy) + grid[(y0+1)*GRID_SIZE+x0].terrain*(1-sx)*sy + grid[(y0+1)*GRID_SIZE+x0+1].terrain*sx*sy;
}

void FluidSim::SpawnShard(int x, int y, float value, int chance) {
    if(GetRandomValue(0, 100) < chance) {
        ShardType t = SHARD_XP; int id = -1, r = GetRandomValue(0, 1000000);
        if (r < 150) { t = SHARD_HERO_FRAGMENT; id = (int)RollHero(); }
        else if (r < 500) { t = SHARD_WEAPON; id = GetRandomValue(0, 2); }
        shards.push_back({{(float)x*CELL_SIZE, (float)y*CELL_SIZE}, 0, true, value, t, id});
    }
}

void FluidSim::AddDensity(int x, int y, float amt, int r) {
    bool hit = false; float cl = 0;
    for(int dy=-r; dy<=r; dy++) for(int dx=-r; dx<=r; dx++) {
        int tx = x+dx, ty = y+dy;
        if (tx>=0 && tx<GRID_SIZE && ty>=0 && ty<GRID_SIZE) {
            int i = ty*GRID_SIZE+tx; float d = std::sqrt((float)(dx*dx + dy*dy));
            if (d <= (float)r) {
                if (grid[i].height > 0.1f) { hit = true; cl += std::min(grid[i].height, -amt / (1.0f + d)); }
                grid[i].height = std::max(0.0f, grid[i].height + amt / (1.0f + d));
                grid[i].density = std::max(0.0f, grid[i].density + amt / (1.0f + d));
                if (amt < 0) grid[i].flash = 0.4f;
            }
        }
    }
    if (amt < 0 && hit) { PlaySFX(sndImpact); SpawnShard(x, y, 10.0f * (1.0f + log1pf(cl * 0.5f)), std::clamp((int)(cl * 4.0f), 3, 100)); }
}

void FluidSim::Update(float dt, Vector2 heroPos) {
    timer += dt;
    if (timer < 115.0f && GetRandomValue(0, 100) < 18) {
        int c = 1 + (int)(timer / 40.0f);
        for(int i=0; i<c; i++) {
            int rx = GetRandomValue(10, GRID_SIZE-11), ry = GetRandomValue(10, GRID_SIZE-11);
            if (std::sqrt(powf(rx*CELL_SIZE - heroPos.x, 2) + powf(ry*CELL_SIZE - heroPos.y, 2)) < 80.0f) continue;
            droplets.push_back({{(float)rx*CELL_SIZE, (float)ry*CELL_SIZE}, 400.0f, true});
        }
    }
    for(auto& d : droplets) {
        if(!d.active) continue;
        d.z -= 280.0f * dt;
        if(d.z <= 0) {
            d.active = false;
            AddDensity((int)(d.pos.x/CELL_SIZE), (int)(d.pos.y/CELL_SIZE), 120.0f, 2);
            grid[idx((int)(d.pos.x/CELL_SIZE), (int)(d.pos.y/CELL_SIZE))].flash = 1.0f;
            // Create Ripple
            ripples.push_back({d.pos, 0.0f, 1.0f, true});
        }
    }

    // Update Ripples
    for(auto& r : ripples) {
        if(!r.active) continue;
        r.radius += 60.0f * dt;
        r.alpha -= 2.5f * dt;
        if(r.alpha <= 0) r.active = false;
    }

    for(int i=0; i<GRID_SIZE*GRID_SIZE; i++) next_grid[i] = grid[i];
    float flow_speed = 12.0f;
    for(int y=0; y<GRID_SIZE; y++) for(int x=0; x<GRID_SIZE; x++) {
        int me = y * GRID_SIZE + x; float h = grid[me].height;
        if(h < 0.001f) continue;
        float tot = h + grid[me].terrain;
        int nx[]={x+1, x-1, x, x}, ny[]={y, y, y+1, y-1};
        Vector2 g = {0,0};
        for(int k=0; k<4; k++) {
            int tx = nx[k], ty = ny[k];
            if(tx>=0 && tx<GRID_SIZE && ty>=0 && ty<GRID_SIZE) {
                int ni = ty*GRID_SIZE + tx; float df = tot - (grid[ni].height + grid[ni].terrain);
                if(df > 0.001f) {
                    float fl = std::min(df * dt * flow_speed, h * 0.45f);
                    if(grid[ni].height < 0.2f && h < 1.5f) fl *= 0.05f; 
                    next_grid[me].height -= fl; next_grid[ni].height += fl;
                    float dfl = fl * (grid[me].density / h);
                    next_grid[me].density -= dfl; next_grid[ni].density += dfl;
                    if (k == 0) g.x += df; if (k == 1) g.x -= df; if (k == 2) g.y += df; if (k == 3) g.y -= df;
                }
            }
        }
        next_grid[me].velocity.x = (grid[me].velocity.x + g.x * dt * 50.0f) * 0.95f;
        next_grid[me].velocity.y = (grid[me].velocity.y + g.y * dt * 50.0f) * 0.95f;
    }
    for (int i = 0; i < GRID_SIZE * GRID_SIZE; i++) {
        next_grid[i].flash *= 0.7f; next_grid[i].height = std::clamp(next_grid[i].height, 0.0f, 50.0f);
        next_grid[i].density = std::clamp(next_grid[i].density, 0.0f, 50.0f); grid[i] = next_grid[i];
    }
    for(auto& s : shards) if(s.active && s.type != SHARD_XP) { s.timer += dt; if(s.timer > 30.0f) s.active = false; }
}

void FluidSim::Draw() const {
    for(const auto& r : ripples) {
        if(!r.active) continue;
        DrawCircleLinesV(r.pos, r.radius, Fade(LIME, r.alpha * 0.6f));
    }
    for(const auto& d : droplets) if(d.active) {
        Vector2 p = { d.pos.x, d.pos.y - d.z }; float a = std::clamp(1.0f - (d.z / 400.0f), 0.2f, 1.0f);
        DrawLineEx(p, {p.x, p.y + 12.0f}, 2.5f, Fade(LIME, a));
    }
}
