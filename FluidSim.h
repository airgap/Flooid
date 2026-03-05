#ifndef FLUIDSIM_H
#define FLUIDSIM_H

#include "Globals.h"

struct RainRipple { Vector2 pos; float radius; float alpha; bool active; };

class FluidSim {
public:
    Cell grid[GRID_SIZE * GRID_SIZE];
    Cell next_grid[GRID_SIZE * GRID_SIZE];
    std::vector<XPShard> shards;
    std::vector<Droplet> droplets;
    std::vector<RainRipple> ripples;
    float timer;

    FluidSim();
    void Reset();
    inline int idx(int x, int y) const {
        return std::clamp(y, 0, GRID_SIZE - 1) * GRID_SIZE + std::clamp(x, 0, GRID_SIZE - 1);
    }
    float GetHeightInterpolated(float x, float y) const;
    float GetTerrainInterpolated(float x, float y) const;
    void SpawnShard(int x, int y, float value, int chance);
    void AddDensity(int x, int y, float amt, int r);
    void Update(float dt, Vector2 heroPos);
    void Draw() const; // Marked const
};

#endif
