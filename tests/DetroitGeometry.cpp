#include <cmath>
#include <cstdio>
#include "../modules/detroit/engine/src/ultrawide.cpp"
int main(){
    using namespace de::ultrawide;
    auto check=[](int width,int height,bool wide,bool edges,float aspect,float half){
        auto v=CalculateActiveValues(width,height,wide,edges);
        printf("%dx%d wide=%d edges=%d aspect=%.6f HUD=%.6f\n",width,height,wide,edges,v.aspect_ratio,v.ui_half_extent);
        return std::abs(v.aspect_ratio-aspect)<0.00001f&&std::abs(v.ui_half_extent-half)<0.00001f;
    };
    return !(check(1920,1080,true,true,16.f/9,.5f)&&check(3440,1440,true,true,3440.f/1440,.671875f)
        &&check(3440,1440,true,false,3440.f/1440,.5f)&&check(3440,1440,false,true,16.f/9,.5f)
        &&check(5120,1440,true,true,32.f/9,1.f)&&check(0,0,true,true,16.f/9,.5f));
}
