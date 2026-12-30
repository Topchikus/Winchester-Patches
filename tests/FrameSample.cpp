#include <windows.h>
#include "../modules/detroit/engine/src/winchester.h"
#include <cstdio>
int main(int argc,char** argv){
    dbh_panel::Started(true);
    dbh_panel::Extent(3440,1440);
    bool wide=true,hud=true;
    const int count=argc==2?atoi(argv[1]):300;
    LARGE_INTEGER freq{},start{},now{};
    QueryPerformanceFrequency(&freq);QueryPerformanceCounter(&start);
    for(int i=0;i<count;i++){
        dbh_panel::Presented();
        dbh_panel::Poll(wide,hud,[&](bool a,bool b){wide=a;hud=b;});
        const auto due=start.QuadPart+freq.QuadPart*(i+1)/60;
        do{Sleep(1);QueryPerformanceCounter(&now);}while(now.QuadPart<due);
    }
    printf("Presented %d, aspect %d, hud %d\n",count,int(wide),int(hud));
    return 0;
}
