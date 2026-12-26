// No UI or user data. Inspect what actually reached a Windows executable.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv) {
    if(getenv("DXVK_FRAME_RATE")||getenv("DXMT_CONFIG")||getenv("MTLD3D_CONFIG"))return 11;
#ifdef LOCAL_D3D11
    const char *renderer=getenv("WINE_D3D_CONFIG"),*override=getenv("WINEDLLOVERRIDES");
    if(!renderer||strcmp(renderer,"renderer=gl")||!override||!strstr(override,"d3d11=b"))return 13;
    fprintf(stderr,"Local d3d11.dll kept with builtin renderer\n");
#endif
    fprintf(stderr,"AutoProbe argc=%d",argc);
    for(int i=1;i<argc;i++)fprintf(stderr," %s",argv[i]);
    fprintf(stderr,"\n");
    if(argc>1 && strcmp(argv[1],"-screen-width") && strcmp(argv[1],"-force-d3d11"))return 12;
    return 0;
}
