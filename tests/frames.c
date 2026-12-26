#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <mmsystem.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#define CHECK(e) do{ HRESULT hr=(e);if (FAILED(hr)) {fprintf(stderr,"%s: %08lx\n",#e,(unsigned long)hr);exit(3);} }while(0)
static double sec(void){ LARGE_INTEGER now,f;QueryPerformanceCounter(&now);QueryPerformanceFrequency(&f);return now.QuadPart/(double)f.QuadPart;}
int main(int argc,char**argv){
 int frames=argc>1?atoi(argv[1]):30,delay=argc>2?atoi(argv[2]):5,batch=argc>3?atoi(argv[3]):16;
 ID3D11Device *d=NULL;ID3D11DeviceContext*c=NULL; D3D_FEATURE_LEVEL lvl;
 HWND wnd=CreateWindowExW(0,L"Static",L"Vela Frames / DX11 test",WS_OVERLAPPEDWINDOW,100,120,880,540,NULL,NULL,GetModuleHandleW(NULL),0);
 if(!wnd)return 9;
 int hidden=argc>4 && !strcmp(argv[4],"--hidden");
 if(!hidden){ShowWindow(wnd,SW_SHOW);UpdateWindow(wnd);}
 DXGI_SWAP_CHAIN_DESC desc={0};
 desc.BufferCount=2;desc.BufferDesc.Width=192;desc.BufferDesc.Height=108;
 desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.Windowed=TRUE;desc.OutputWindow=wnd;
 desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
 IDXGISwapChain* swap=NULL;
 CHECK(D3D11CreateDeviceAndSwapChain(NULL,D3D_DRIVER_TYPE_HARDWARE,NULL,0,NULL,0,D3D11_SDK_VERSION,&desc,&swap,&d,&lvl,&c));
 ID3D11Texture2D*tex=NULL; ID3D11RenderTargetView*rt=NULL;
 CHECK(IDXGISwapChain_GetBuffer(swap,0,&IID_ID3D11Texture2D,(void**)&tex));
 CHECK(ID3D11Device_CreateRenderTargetView(d,(ID3D11Resource*)tex,0,&rt));
 ID3D11DeviceContext_OMSetRenderTargets(c,1,&rt,0);
 D3D11_VIEWPORT vp={.Width=16,.Height=16,.MaxDepth=1};
 ID3D11DeviceContext_RSSetViewports(c,1,&vp);
 D3D11_QUERY_DESC qd={.Query=D3D11_QUERY_EVENT};
 ID3D11Query*q=NULL;CHECK(ID3D11Device_CreateQuery(d,&qd,&q));
 ID3D11VertexShader*vs=NULL;ID3D11PixelShader*ps=NULL;
 ID3D11Buffer*buf=NULL;
 if(batch>0){
  const char code[]="cbuffer C: register(b0){float4 col;} float4 vs(uint id: SV_VertexID):SV_Position{return float4(id==1 ? 1.0:-1.0,id==2 ? -1.0:1.0,0.5,1.0);} float4 ps():SV_Target{return col;}";
  ID3DBlob*b=NULL;
  CHECK(D3DCompile(code,strlen(code),0,0,0,"vs","vs_5_0",0,0,&b,0));
  CHECK(ID3D11Device_CreateVertexShader(d,ID3D10Blob_GetBufferPointer(b),ID3D10Blob_GetBufferSize(b),0,&vs));
  ID3D10Blob_Release(b);
  CHECK(D3DCompile(code,strlen(code),0,0,0,"ps","ps_5_0",0,0,&b,0));
  CHECK(ID3D11Device_CreatePixelShader(d,ID3D10Blob_GetBufferPointer(b),ID3D10Blob_GetBufferSize(b),0,&ps));
  ID3D10Blob_Release(b);
  ID3D11DeviceContext_VSSetShader(c,vs,0,0);ID3D11DeviceContext_PSSetShader(c,ps,0,0);
  ID3D11DeviceContext_IASetPrimitiveTopology(c,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  D3D11_BUFFER_DESC bd={.ByteWidth=16,.Usage=D3D11_USAGE_DYNAMIC,.BindFlags=D3D11_BIND_CONSTANT_BUFFER,.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE};
  CHECK(ID3D11Device_CreateBuffer(d,&bd,0,&buf));
  ID3D11DeviceContext_PSSetConstantBuffers(c,0,1,&buf);
 }
 fprintf(stderr,"Ready feature %x\n",lvl);
 puts("cycles,elapsed_sec,work_us,wait_us,polls");fflush(stdout);
 timeBeginPeriod(1);
 double start=sec(),work=0,waiting=0;int polls=0,block=0;
 for(int i=1;i<=frames;i++){
  if(i%100==0 && GetFileAttributesA("halt.flag")!=INVALID_FILE_ATTRIBUTES)break;
  double t=sec();
  for(int j=0;j<6;j++){
   float color[4]={(float)(i%2400)/6600,0.12f,0.16f,1.f};
   ID3D11DeviceContext_ClearRenderTargetView(c,rt,color);
   for(int k=0;k<batch;k++){
    color[0]=.05f;
    D3D11_MAPPED_SUBRESOURCE ptr;
    CHECK(ID3D11DeviceContext_Map(c,(ID3D11Resource*)buf,0,D3D11_MAP_WRITE_DISCARD,0,&ptr));
    memcpy(ptr.pData,color,16);
    ID3D11DeviceContext_Unmap(c,(ID3D11Resource*)buf,0);
    ID3D11DeviceContext_Draw(c,3,0);
   }
   if(j==5)break;
   ID3D11DeviceContext_Flush(c);
  }
  // The background smoke test verifies the actual render target, even
  // when a window system reports the hidden swap chain as occluded.
  if(hidden && (i==1 || i==frames)){
   D3D11_TEXTURE2D_DESC td;
   ID3D11Texture2D_GetDesc(tex,&td);
   td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;
   td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;td.MiscFlags=0;
   ID3D11Texture2D *readback=NULL;
   CHECK(ID3D11Device_CreateTexture2D(d,&td,NULL,&readback));
   ID3D11DeviceContext_CopyResource(c,(ID3D11Resource*)readback,(ID3D11Resource*)tex);
   D3D11_MAPPED_SUBRESOURCE row;
   CHECK(ID3D11DeviceContext_Map(c,(ID3D11Resource*)readback,0,D3D11_MAP_READ,0,&row));
   const uint8_t *rgba=(const uint8_t*)row.pData;
   int ok=abs((int)rgba[1]-31)<=1 && abs((int)rgba[2]-41)<=1 && rgba[3]==255;
   ID3D11DeviceContext_Unmap(c,(ID3D11Resource*)readback,0);
   ID3D11Texture2D_Release(readback);
   if(!ok){fprintf(stderr,"Invalid pixel on frame %d\n",i);return 11;}
   fprintf(stderr,"Verified pixel on frame %d\n",i);
  }
  double w=sec();
  HRESULT pr=IDXGISwapChain_Present(swap,0,0);
  if(hidden && i==frames)fprintf(stderr,"Present status %08lx\n",pr);
  if(FAILED(pr)||!IsWindow(wnd)){fprintf(stderr,"Present %lx, hidden %d\n",pr,!IsWindowVisible(wnd));return 10;}
  MSG msg;
  while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){if(msg.message==WM_QUIT){i=frames;break;}TranslateMessage(&msg);DispatchMessageW(&msg);}
  double e=sec();work+=w-t;waiting+=e-w;block++;
  if(block>=200||i==frames){printf("%d,%.4f,%.2f,%.2f,%.2f\n",i,e-start,work*1e6/block,waiting*1e6/block,polls/(double)block);fflush(stdout);work=waiting=0;polls=block=0;}
  if(delay>0 && e-start>=delay)break;
 }
 timeEndPeriod(1);
 ID3D11DeviceContext_ClearState(c);
 if(batch>0){ID3D11Buffer_Release(buf);ID3D11VertexShader_Release(vs);ID3D11PixelShader_Release(ps);}
 IDXGISwapChain_Release(swap);ID3D11Query_Release(q);ID3D11RenderTargetView_Release(rt);ID3D11Texture2D_Release(tex);ID3D11DeviceContext_Release(c);ID3D11Device_Release(d);DestroyWindow(wnd);
 return 0;
}
