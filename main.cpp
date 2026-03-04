#include "raylib.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <iostream>

const int GRID_SIZE = 180; 
const int CELL_SIZE = 4;
const int SCREEN_SIZE = GRID_SIZE * CELL_SIZE;

struct FluidType {
    Color color;
    float viscosity;
    float mass;
    bool glows;
    float ior;
    float surface_tension;
};

const int MAX_FLUID_TYPES = 5;
FluidType FLUID_REGISTRY[MAX_FLUID_TYPES] = {
    {{40, 140, 255, 100}, 0.02f, 1.0f, false, 0.5f, 0.8f}, 
    {{255, 70, 0, 255}, 0.6f, 2.5f, true, 0.2f, 0.5f},     
    {{150, 255, 150, 60}, 0.01f, 0.2f, false, 0.15f, 0.05f},
    {{180, 255, 50, 180}, 0.1f, 1.5f, true, 0.35f, 0.3f},  
    {{255, 220, 100, 255}, 0.01f, 0.1f, true, 0.1f, 0.0f}  
};

struct Cell {
    float densities[MAX_FLUID_TYPES];
    float terrain_height;
    float foam;
    
    Cell() : terrain_height(0.0f), foam(0.0f) {
        for(int i = 0; i < MAX_FLUID_TYPES; i++) densities[i] = 0.0f;
    }

    float TotalFluid() const {
        float d = 0;
        for(int i=0; i<MAX_FLUID_TYPES; i++) d += densities[i];
        return d;
    }

    float TotalHeight() const {
        return terrain_height + TotalFluid();
    }
};

class FluidSim {
public:
    std::vector<Cell> grid;
    int width, height;
    float time;

    FluidSim(int w, int h) : width(w), height(h), time(0) {
        grid.resize(w * h);
    }

    inline int get_idx(int x, int y) {
        x = std::clamp(x, 0, width - 1);
        y = std::clamp(y, 0, height - 1);
        return y * width + x;
    }

    void AddDensity(int x, int y, int type, float amount) {
        for (int dy = -2; dy <= 2; dy++) {
            for (int dx = -2; dx <= 2; dx++) {
                int idx = get_idx(x + dx, y + dy);
                grid[idx].densities[type] += amount / (1.5f + std::sqrt(dx*dx + dy*dy));
            }
        }
    }

    void SetTerrain(int x, int y, float h) {
        for (int dy = -2; dy <= 2; dy++) {
            for (int dx = -2; dx <= 2; dx++) {
                grid[get_idx(x + dx, y + dy)].terrain_height = h;
            }
        }
    }

    // Single simulation sub-step
    void Step(float dt) {
        std::vector<Cell> next_grid = grid;

        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                int me = get_idx(x, y);
                float h_me = grid[me].TotalHeight();
                
                int neighbors[4][2] = {{x+1, y}, {x-1, y}, {x, y+1}, {x, y-1}};
                for (auto& n_pos : neighbors) {
                    int n = get_idx(n_pos[0], n_pos[1]);
                    float h_n = grid[n].TotalHeight();
                    float h_diff = h_me - h_n;
                    
                    if (h_diff > 0.001f) {
                        for (int t = 0; t < MAX_FLUID_TYPES; t++) {
                            if (grid[me].densities[t] <= 0.0001f) continue;
                            
                            float visc = FLUID_REGISTRY[t].viscosity;
                            float st = FLUID_REGISTRY[t].surface_tension;
                            
                            // Highly stable flow multiplier
                            float flow = h_diff * (1.0f - visc) * dt * 4.0f;
                            
                            if (st > 0.01f) {
                                if (grid[n].densities[t] < 0.1f) flow *= (1.0f - st);
                            }

                            // Gather/Scatter balance: Clamp to prevent negative density
                            flow = std::min(flow, grid[me].densities[t] * 0.2f);
                            
                            next_grid[me].densities[t] -= flow;
                            next_grid[n].densities[t] += flow;
                            if (flow > 0.05f) next_grid[n].foam += flow * 0.5f;
                        }
                    }
                }
            }
        }

        // Chemical Reactions (Sub-stepped for stability)
        for (int i = 0; i < width * height; i++) {
            // Water + Lava = Rock
            if (next_grid[i].densities[0] > 0.05f && next_grid[i].densities[1] > 0.05f) {
                float reaction = std::min(next_grid[i].densities[0], next_grid[i].densities[1]) * 0.5f;
                next_grid[i].densities[0] -= reaction;
                next_grid[i].densities[1] -= reaction;
                next_grid[i].terrain_height += reaction * 1.5f;
            }
            // Fire burn Gas
            if (next_grid[i].densities[2] > 0.05f && (next_grid[i].densities[4] > 0.1f || next_grid[i].densities[1] > 0.1f)) {
                float burn = next_grid[i].densities[2] * 0.5f;
                next_grid[i].densities[2] -= burn;
                next_grid[i].densities[4] += burn * 1.2f;
            }
            // Fire decay
            next_grid[i].densities[4] -= dt * 2.0f;
            if (next_grid[i].densities[4] < 0) next_grid[i].densities[4] = 0;
            next_grid[i].foam *= 0.98f;
        }

        // Laplacian Smoothing (Anti-checkerboard)
        for (int y = 1; y < height - 1; y++) {
            for (int x = 1; x < width - 1; x++) {
                int idx = get_idx(x, y);
                for (int t = 0; t < MAX_FLUID_TYPES; t++) {
                    float avg = (next_grid[get_idx(x+1, y)].densities[t] + 
                                 next_grid[get_idx(x-1, y)].densities[t] + 
                                 next_grid[get_idx(x, y+1)].densities[t] + 
                                 next_grid[get_idx(x, y-1)].densities[t]) * 0.25f;
                    next_grid[idx].densities[t] = next_grid[idx].densities[t] * 0.9f + avg * 0.1f;
                }
            }
        }
        grid = next_grid;
    }

    void Update(float dt) {
        time += dt;
        // Sub-stepping: 4 steps per frame for rock-solid stability
        int substeps = 4;
        float sub_dt = dt / (float)substeps;
        for (int i = 0; i < substeps; i++) {
            Step(sub_dt);
        }
    }
};

int main() {
    InitWindow(SCREEN_SIZE, SCREEN_SIZE, "Tidebreaker - SUPER STABLE ENGINE");
    SetTargetFPS(60);

    Image bgImage = GenImageChecked(SCREEN_SIZE, SCREEN_SIZE, 60, 60, {15, 15, 20, 255}, {25, 25, 30, 255});
    Texture2D bgTexture = LoadTextureFromImage(bgImage); UnloadImage(bgImage);
    
    Image fluidImage = GenImageColor(GRID_SIZE, GRID_SIZE, BLANK);
    Texture2D fluidTexture = LoadTextureFromImage(fluidImage);
    SetTextureFilter(fluidTexture, TEXTURE_FILTER_BILINEAR);

    FluidSim sim(GRID_SIZE, GRID_SIZE);
    int selected_type = 0;

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        if (dt > 0.1f) dt = 0.1f; // Cap dt for safety

        Vector2 m = GetMousePosition();
        int gx = m.x / CELL_SIZE; int gy = m.y / CELL_SIZE;

        if (IsMouseButtonDown(MOUSE_LEFT_BUTTON)) sim.AddDensity(gx, gy, selected_type, 2.5f);
        if (IsMouseButtonDown(MOUSE_RIGHT_BUTTON)) sim.SetTerrain(gx, gy, 1.0f);
        
        if (IsKeyPressed(KEY_ONE)) selected_type = 0;
        if (IsKeyPressed(KEY_TWO)) selected_type = 1;
        if (IsKeyPressed(KEY_THREE)) selected_type = 2;
        if (IsKeyPressed(KEY_FOUR)) selected_type = 3;
        if (IsKeyPressed(KEY_SPACE)) {
            for(auto& c : sim.grid) {
                for(int i=0; i<MAX_FLUID_TYPES; i++) c.densities[i] = 0;
                c.terrain_height = c.foam = 0;
            }
        }

        sim.Update(dt);

        // Render to texture
        Color* pixels = (Color*)malloc(GRID_SIZE * GRID_SIZE * sizeof(Color));
        for (int i = 0; i < GRID_SIZE * GRID_SIZE; i++) {
            float total_d = sim.grid[i].TotalFluid();
            if (sim.grid[i].terrain_height > 0.1f) {
                unsigned char v = (unsigned char)(sim.grid[i].terrain_height * 100.0f) + 40;
                pixels[i] = { v, (unsigned char)(v*0.9f), (unsigned char)(v*0.8f), 255 };
            } else if (total_d > 0.05f) {
                float r=0, g=0, b=0, a=0;
                for(int t=0; t<MAX_FLUID_TYPES; t++) {
                    float d = sim.grid[i].densities[t];
                    r += FLUID_REGISTRY[t].color.r * d; g += FLUID_REGISTRY[t].color.g * d;
                    b += FLUID_REGISTRY[t].color.b * d; a += FLUID_REGISTRY[t].color.a * d;
                }
                pixels[i] = { (unsigned char)std::clamp(r/total_d, 0.0f, 255.0f), 
                               (unsigned char)std::clamp(g/total_d, 0.0f, 255.0f), 
                               (unsigned char)std::clamp(b/total_d, 0.0f, 255.0f), 
                               (unsigned char)std::clamp(a, 0.0f, 200.0f) };
                if (sim.grid[i].foam > 0.1f) {
                    int f = (int)std::clamp(sim.grid[i].foam * 120.0f, 0.0f, 255.0f);
                    pixels[i].r = std::min(255, pixels[i].r + f);
                    pixels[i].g = std::min(255, pixels[i].g + f);
                    pixels[i].b = std::min(255, pixels[i].b + f);
                }
            } else pixels[i] = BLANK;
        }
        UpdateTexture(fluidTexture, pixels);
        free(pixels);

        BeginDrawing();
        ClearBackground(BLACK);
        
        // Refracted BG
        for (int y = 0; y < GRID_SIZE; y += 2) {
            for (int x = 0; x < GRID_SIZE; x += 2) {
                int idx = sim.get_idx(x, y);
                float total_d = sim.grid[idx].TotalFluid();
                float nx = (sim.grid[sim.get_idx(x+2, y)].TotalHeight() - sim.grid[sim.get_idx(x-2, y)].TotalHeight());
                float ny = (sim.grid[sim.get_idx(x, y+2)].TotalHeight() - sim.grid[sim.get_idx(x, y-2)].TotalHeight());
                float ior = 0;
                if (total_d > 0.05f) {
                    for(int t=0; t<MAX_FLUID_TYPES; t++) ior += (sim.grid[idx].densities[t] / total_d) * FLUID_REGISTRY[t].ior;
                }
                Rectangle src = { (float)x * CELL_SIZE + nx * ior * 45.0f, (float)y * CELL_SIZE + ny * ior * 45.0f, (float)CELL_SIZE * 2, (float)CELL_SIZE * 2 };
                DrawTexturePro(bgTexture, src, { (float)x * CELL_SIZE, (float)y * CELL_SIZE, (float)CELL_SIZE * 2, (float)CELL_SIZE * 2 }, {0,0}, 0, WHITE);
            }
        }

        DrawTextureEx(fluidTexture, {0, 0}, 0, (float)CELL_SIZE, WHITE);
        
        // Specular pass
        for (int y = 0; y < GRID_SIZE; y += 4) {
            for (int x = 0; x < GRID_SIZE; x += 4) {
                int idx = sim.get_idx(x, y);
                if (sim.grid[idx].TotalFluid() < 0.1f) continue;
                float nx = (sim.grid[sim.get_idx(x+1, y)].TotalHeight() - sim.grid[sim.get_idx(x-1, y)].TotalHeight());
                float ny = (sim.grid[sim.get_idx(x, y+1)].TotalHeight() - sim.grid[sim.get_idx(x, y-1)].TotalHeight());
                float s = std::sqrt(nx*nx + ny*ny);
                if (s > 0.15f) DrawCircle(x * CELL_SIZE, y * CELL_SIZE, 2, {255, 255, 255, (unsigned char)std::clamp(s*400.0f, 0.0f, 160.0f)});
            }
        }

        DrawRectangle(0, 0, SCREEN_SIZE, 60, {0, 0, 0, 220});
        DrawText("TIDEBREAKER: SUPER STABLE ENGINE (4X Sub-stepping)", 10, 10, 20, GOLD);
        DrawFPS(SCREEN_SIZE - 100, 10);
        EndDrawing();
    }
    UnloadTexture(bgTexture); UnloadTexture(fluidTexture);
    CloseWindow();
    return 0;
}
