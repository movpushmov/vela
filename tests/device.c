#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <d3d11.h>
// Offline test. No visible windows, shared games or account data.
int main(void){
    ID3D11Device *d=0; ID3D11DeviceContext *ctx=0; D3D_FEATURE_LEVEL level=0;
    HRESULT hr=D3D11CreateDevice(NULL,D3D_DRIVER_TYPE_HARDWARE,NULL,0,NULL,0,D3D11_SDK_VERSION,&d,&level,&ctx);
    WCHAR path[4096]={0};GetModuleFileNameW(GetModuleHandleW(L"d3d11.dll"),path,4095);
    fprintf(stderr,"VelaDevice HRESULT=%08lx, level=%x, module=%ls\n",(unsigned long)hr,level,path);
    if(FAILED(hr))return 8;
    ID3D11DeviceContext_Flush(ctx);
    ID3D11DeviceContext_Release(ctx);ID3D11Device_Release(d);
    return 0;
}
