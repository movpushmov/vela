// Offline fixtures, including a known ground truth halfway between frames.
#import <Foundation/Foundation.h>
#import "../native/texturelab/Interpolator.inc"
#include <assert.h>

static uint32_t pattern(int x,int y,int variant) {
    if (variant==1) return 0xff0c0c0c;
    if (variant==2) return 0xffededed;
    if (variant==3) return x>=140 && x<284 && y>=96 && y<272 ? 0xffd5d5d5 : 0xff252525;
    // Continuous pattern and fine, high-contrast structure at several scales.
    unsigned p=(unsigned)(114+44*sin(x*.081+y*.041)+47*cos(y*.065-x*.021)
                      +19*sin(x*.31-y*.52)+((x/23+y/37)&1)*25);
    return 0xff000000 | (p<<16) | (p<<8) | p;
}
static uint32_t pixel(int x,int y,int dx,int dy,int variant) {
    if (!variant && ((x==320 && abs(y-180)<12) || (y==180 && abs(x-320)<12))) return 0xff0022ff;
    return pattern(x-dx,y-dy,variant);
}
static id<MTLTexture> surface(id<MTLDevice> device,int w,int h) {
    MTLTextureDescriptor *t=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
        width:w height:h mipmapped:NO];
    t.storageMode=MTLStorageModeShared;
    t.usage=MTLTextureUsageRenderTarget;
    return [device newTextureWithDescriptor:t];
}
static void upload(id<MTLCommandBuffer> cb,VFGInterpolator *engine,unsigned index,int dx,int dy,int scene) {
    id<MTLTexture> dst=engine->frame[index];
    int w=(int)dst.width,h=(int)dst.height;
    id<MTLTexture> t=surface(cb.device,w,h);
    uint32_t *data=malloc(4*w*h);
    assert(data);
    for (int y=0;y<h;y++) for(int x=0;x<w;x++) data[y*w+x]=pixel(x,y,dx,dy,scene);
    [t replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:data bytesPerRow:4*w];
    free(data);
    id<MTLBlitCommandEncoder> b=cb.blitCommandEncoder;
    [b copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
            sourceSize:MTLSizeMake(w,h,1) toTexture:dst destinationSlice:0 destinationLevel:0
        destinationOrigin:MTLOriginMake(0,0,0)];
    [b endEncoding];
}
static void verify(id<MTLCommandQueue> q,VFGInterpolator *engine,int dx,int dy,int scene) {
    @autoreleasepool {
        int w=(int)engine->frame[0].width,h=(int)engine->frame[0].height;
        id<MTLTexture> output=surface(q.device,w,h);
        id<MTLCommandBuffer> cb=q.commandBuffer;
        // Adjacent original-only frames may overwrite both history slots
        // before the first requested midpoint. Ignore their stale motion.
        upload(cb,engine,0,8,6,1);
        assert([engine encode:cb index:0 previous:NO into:nil]);
        upload(cb,engine,1,4,-6,2);
        assert([engine encode:cb index:1 previous:NO into:nil]);
        upload(cb,engine,0,0,0,scene);
        assert([engine encode:cb index:0 previous:NO into:nil]);
        upload(cb,engine,1,dx,dy,scene==1?2:scene);
        assert([engine encode:cb index:1 previous:YES into:output]);
        [cb commit];[cb waitUntilCompleted];assert(!cb.error);
        uint32_t *data=malloc(4*w*h);
        assert(data);
        [output getBytes:data bytesPerRow:w*4 fromRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0];
        double wrong=0,blend=0,damaged=0;
        unsigned samples=0;
        int border=(dx || dy)?MAX(abs(dx),abs(dy))+4:0;
        for (int y=border;y<h-border;y++) for(int x=border;x<w-border;x++) {
            uint32_t want=pixel(x,y,dx/2,dy/2,scene);
            uint32_t actual=data[y*w+x];
            if (want==0xff0022ff && actual!=want) ++damaged;
            if (!dx && !dy) assert(actual==want);
            wrong+=fabs((double)(actual&255)-(want&255));
            double mean=((pixel(x,y,0,0,scene)&255)+(pixel(x,y,dx,dy,scene)&255))*.5;
            blend+=fabs(mean-(want&255));samples++;
        }
        free(data);
        printf("scene %d, motion (%d,%d), midpoint MAE %.3f vs blend %.3f, damaged HUD %.0f\n",
               scene,dx,dy,wrong/samples,blend/samples,damaged);
        fflush(stdout);
        if (dx || dy) assert(wrong < 0.45*blend);
        assert(!damaged);
    }
}
static int order(const void *a,const void *b) {
    double x=*(const double *)a,y=*(const double *)b;
    return (x>y)-(x<y);
}
static void bench(id<MTLCommandQueue> q) {
    VFGInterpolator *engine=[[VFGInterpolator alloc]initWithDevice:q.device width:2560 height:1440];
    assert(engine);
    id<MTLTexture> output=surface(q.device,2560,1440);
    id<MTLCommandBuffer> init=q.commandBuffer;
    upload(init,engine,0,0,0,0);
    assert([engine encode:init index:0 previous:NO into:nil]);
    upload(init,engine,1,28,12,0);
    assert([engine encode:init index:1 previous:NO into:nil]);
    [init commit];[init waitUntilCompleted];assert(!init.error);
    double times[160];
    for (int i=-20;i<160;i++) @autoreleasepool {
        id<MTLCommandBuffer> cb=q.commandBuffer;
        assert([engine encode:cb index:(unsigned)(i&1) previous:YES into:output]);
        [cb commit];[cb waitUntilCompleted];assert(!cb.error);
        if (i>=0) times[i]=(cb.GPUEndTime-cb.GPUStartTime)*1000;
    }
    qsort(times,160,sizeof(double),order);
    printf("2560 x 1440 motion + synthesis, GPU times median %.3f ms, p95 %.3f ms\n",times[80],times[151]);
}
int main(void) { @autoreleasepool {
    id<MTLDevice> d=MTLCreateSystemDefaultDevice();
    if (!d) {fputs("A Metal device is required\n",stderr);return 1;}
    id<MTLCommandQueue> q=d.newCommandQueue;
    assert(![[VFGInterpolator alloc] initWithDevice:d width:8192 height:1440]);
    VFGInterpolator *e=[[VFGInterpolator alloc]initWithDevice:d width:651 height:365];
    assert(e && q);
    verify(q,e,0,0,0);
    verify(q,e,0,0,1);
    verify(q,e,2,0,0);
    verify(q,e,-12,6,0);
    verify(q,e,32,-12,0);
    verify(q,e,64,26,0);
    verify(q,e,24,0,3);
    bench(q);
    return 0;
} }
