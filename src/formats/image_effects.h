#pragma once
#include <cstdint>
#include <vector>
namespace ws::imgfx {
struct Params {
    float brightness   = 0.0f;   
    float contrast     = 1.0f;   
    float gamma        = 1.0f;   
    float saturation   = 1.0f;   
    float alphaScale   = 1.0f;   
    float tintR        = 1.0f;   
    float tintG        = 1.0f;
    float tintB        = 1.0f;
    bool  flipH        = false;
    bool  flipV        = false;
    int   rotate90     = 0;      
    bool  invertColors = false;
    float hue = 0.0f;       
    float sharpen = 0.0f;   
    bool isDefault() const {
        return brightness == 0.0f && contrast == 1.0f && gamma == 1.0f &&
               saturation == 1.0f && alphaScale == 1.0f &&
               tintR == 1.0f && tintG == 1.0f && tintB == 1.0f &&
               !flipH && !flipV && rotate90 == 0 && !invertColors &&
               hue == 0.0f && sharpen == 0.0f;
    }
    void reset() { *this = Params{}; }
};
void apply(std::vector<uint8_t>& rgba, int& w, int& h, const Params& p);
} 
