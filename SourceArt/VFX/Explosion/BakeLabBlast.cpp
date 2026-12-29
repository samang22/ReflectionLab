// Offline bake for T_LabBlast. From a VS developer shell: cl /O2 /openmp /std:c++17 BakeLabBlast.cpp
// Run in the desired output directory. RGB stores the visible heat, opacity and ash lighting.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>

namespace
{
constexpr int Tile = 256, Width = Tile * 8, Height = Tile * 4;
float Field[64 * 64 * 64];
float mix(float a, float b, float u) { return a + (b-a)*u; }
float sat(float x) { return std::clamp(x, 0.f, 1.f); }
float smooth(float a, float b, float v)
{
    const float u = sat((v-a)/(b-a));
    return u*u*(3.f-2.f*u);
}
float noise(float x, float y, float z)
{
    const int i = int(floorf(x)), j = int(floorf(y)), k = int(floorf(z));
    const float u = smooth(0,1,x-i), v = smooth(0,1,y-j), w = smooth(0,1,z-k);
    const int x0 = i & 63, x1 = (i+1) & 63;
    auto plane = [&](int h) {
        const float* p = Field + ((h&63)<<12);
        const int a = (j&63)<<6, b = ((j+1)&63)<<6;
        return mix(mix(p[a+x0],p[a+x1],u), mix(p[b+x0],p[b+x1],u),v);
    };
    return mix(plane(k),plane(k+1),w);
}
float curl(float x, float y, float z)
{
    float amplitude=.57f, value=0;
    for(int i=0;i<5;++i)
    {
        value += amplitude * noise(x,y,z);
        const float next = 1.68f*y-1.23f*z+17;
        z = 1.23f*y+1.68f*z-3;
        y = 2.08f*x+7;
        x = next;
        amplitude *= .54f;
    }
    return value;
}
uint8_t byte(float v) { return uint8_t(255 * sat(v) + .5f); }
void frame(uint8_t* dest, int ix)
{
    const float t = .56f * ix / 31.f;
    const float size = .10f + .74f * (1-expf(-16*t)) + .045f*t;
    const float clearing = smooth(.045f,.25f,t);
    const float lift = t * 2.4f;
    for(int y=0;y<Tile;++y) for(int x=0;x<Tile;++x)
    {
        const float u = ((x+.5f)*2/Tile-1)/size;
        const float v = ((y+.5f)*2/Tile-1)/size;
        const float d = sqrtf(u*u + v*v);
        if(d>=1.48f) continue;

        // Radial advection, angular shear and rising eddies on a hollowing pressure front.
        const float shear = lift*(1.25f-d)*.7f;
        const float a = 3.7f*(u+v*shear), b = 3.7f*(v-u*shear);
        const float flow = noise(a*.59f+17,b*.59f-2,lift*2);
        const float radius = .69f + .22f*flow;
        float transmission=1, light=0, heating=0;
        for(int z=0; z<42 && transmission>.005f; ++z)
        {
            const float h = 1.15f - z*.055f;
            const float dist = sqrtf(d*d + h*h);
            if(dist>radius+.47f) continue;
            const float c = h*4.7f - lift*3.6f;
            const float n = curl(a-.82f*lift*u+flow, b-.82f*lift*v, c+shear);
            const float outer = radius - dist + .48f*n;
            if(outer<=-.07f) continue;
            const float hollow = smooth(.52f,.12f,d-.14f*n)*clearing;
            const float density = smooth(-.07f,.16f,outer)*(.37f+.19f*n)*(1.f-.98f*hollow);
            if(density<=.0001f) continue;
            const float pockets = curl(a*1.57f+8.f, b*1.57f, c*1.22f+flow);
            const float heat = sat(1.14f - 4.45f*t - .50f*d + .63f*pockets + .45f*n + .39f*outer);
            const float weight = transmission*density;
            heating += weight*heat*heat;
            light += weight*sat(.32f+.58f*h+.33f*n+.43f*pockets);
            transmission *= 1-density;
        }
        const float coverage=(1-transmission)*(1-smooth(.92f,.995f,d*size));
        if(coverage<.002f) continue;
        const float env = (1-smooth(.10f,.56f,t));
        const float heat = sqrtf(heating / (1.0001f-transmission));
        const float opacity = coverage*env*mix(1.f,.35f,smooth(.10f,.29f,t));
        auto* p=dest + (y*Width+x)*3;
        p[0]=byte(light/(1.0001f-transmission));
        p[1]=byte(opacity);
        p[2]=byte(heat);
    }
}
}
int main()
{
    uint32_t state=95821;
    for(float& s:Field)
    {
        state=1664525u*state+1013904223u;
        s=(state>>8)/8388608.f-1;
    }
    std::vector<uint8_t> pixels(Width*Height*3);
    #pragma omp parallel for num_threads(6) schedule(dynamic)
    for(int i=0;i<32;++i) frame(pixels.data()+3*((i/8)*Tile*Width+(i%8)*Tile),i);
    FILE* out=nullptr;
    if(fopen_s(&out,"T_LabBlast.tga","wb")) return 1;
    const uint8_t header[18]={0,0,2,0,0,0,0,0,0,0,0,0,0,Width/256,0,Height/256,24,32};
    fwrite(header,1,sizeof(header),out);
    fwrite(pixels.data(),1,pixels.size(),out);
    return fclose(out);
}
