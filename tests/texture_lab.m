// Opt-in offline fixtures for the native graphics experiment. No game data.
#import "../native/texturelab/TextureLab.m"
#include <assert.h>

@interface VLTTestEncoder : NSObject
@property (strong) id<MTLTexture> texture;
- (void)setFragmentTexture:(id<MTLTexture>)texture atIndex:(NSUInteger)index;
@end
@implementation VLTTestEncoder
- (void)setFragmentTexture:(id<MTLTexture>)texture atIndex:(NSUInteger)index {
    assert(index==0);_texture=texture;
}
@end

static NSData *blocks(int bc) {
    int step=bc==1?8:16;
    NSMutableData *tiles=[NSMutableData dataWithLength:32*32*step];
    uint8_t *ptr=tiles.mutableBytes;
    for (int j=0;j<32;j++) for(int i=0;i<32;i++,ptr+=step) {
        memset(ptr,255,step-8);
        uint32_t colors[]={0x0400f631,(i+j)%2?0xaaff5000:0x55fa0f00};
        memcpy(ptr+step-8,colors,8);
    }
    return tiles;
}
static void colorChecks(void) {
    VLTKind kind;
    NSData *source=blocks(1),*color=vltDecode(source,128,128,1,&kind);
    assert(kind==VLTColor && color.length==128*128*4);
    assert(!vltDecode(source,1024,1024,1,&kind) && kind==VLTInvalid);
    assert(!vltDecode(source,128,125,1,&kind) && kind==VLTInvalid);
    assert(!vltDecode(source,128,128,4,&kind) && kind==VLTInvalid);
    for (int f=2;f<=3;f++) {
        NSMutableData *b=[blocks(f) mutableCopy];
        assert([vltDecode(b,128,128,f,&kind) isEqual:color]);
        memset(b.mutableBytes,0,8);
        assert(!vltDecode(b,128,128,f,&kind) && kind==VLTCutout);
    }
    uint32_t cut[2]={0xffff0000,0xffffffff};
    assert(!vltDecode([NSData dataWithBytes:cut length:8],4,4,1,&kind) && kind==VLTCutout);
    uint32_t normal[2]={0x001f841f,0xaaaaaaaa};
    assert(!vltDecode([NSData dataWithBytes:normal length:8],4,4,1,&kind) && kind==VLTNormal);
    uint32_t flat[2]={0x7bef7bef,0};
    assert(!vltDecode([NSData dataWithBytes:flat length:8],4,4,1,&kind) && kind==VLTFlat);
    assert(!vltValidate(color,[NSMutableData dataWithLength:128*128*16],128,128));
    assert(vltMirror(-1,64)==0 && vltMirror(64,64)==63);
    assert(![vltDigest(source,128,128,1) isEqual:vltDigest(source,64,256,1)]);
    assert(vltAge(10,11)==0 && vltAge(10,3)==7);
    puts("BC1/2/3 color, geometry, alpha, flat and normal-map rejection passed");
}
static void tick(id<MTLTexture> t,VLTTestEncoder *enc,int n) {
    for(int i=0;i<n;i++) @autoreleasepool {
        vela_texture_bind((__bridge void *)enc,(__bridge void *)t,0);
        vela_present_begin();
        vela_present_end(t.width,t.height,t.width,t.height,true,true);
        usleep(12500);
    }
}
// Exercise the real per-present reporting bridge without creating a window.
static void frameChecks(void) {
    assert(vltPictureInfo(32768,1,1,1,VLTMetalFX)==0);
    assert(vltPictureInfo(1,1,0,1,VLTMetalFX)==0);
    vela_metalfx_encoded(); // A readback outside Present must never count.
    vela_present_begin();
    vela_present_end(2560,1440,2560,1440,true,true);
    assert(GET(vltPicture)==vltPictureInfo(2560,1440,2560,1440,VLTSameSize));
    vela_present_begin();
    vela_present_end(1920,1080,2560,1440,false,true);
    assert(GET(vltPicture)>>60==VLTTransition && GET(vltTransitionFrames)==1);
    vela_present_begin();
    dispatch_semaphore_t done=dispatch_semaphore_create(0);
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        vela_metalfx_encoded();
        dispatch_semaphore_signal(done);
    });
    assert(!dispatch_semaphore_wait(done,dispatch_time(DISPATCH_TIME_NOW,3*NSEC_PER_SEC)));
    vela_present_end(1920,1080,2560,1440,true,true);
    assert(GET(vltPicture)>>60==VLTFiltered && GET(vltFilteredFrames)==1);
    vela_present_begin();
    vela_metalfx_encoded();
    vela_present_end(1920,1080,2560,1440,true,false);
    assert(GET(vltPicture)>>60==VLTNoPass && GET(vltFailedFrames)==1);
    assert(!GET(vltMetalFXFrames));
    vela_present_begin();
    vela_metalfx_encoded();
    vela_present_end(1920,1080,2560,1440,true,true);
    assert(GET(vltMetalFXFrames)==1);
    dispatch_sync(vltWorker,^{vltReport();});
    NSData *r=[NSData dataWithContentsOfFile:vltPath(@"stats.json")];
    NSDictionary *v=[NSJSONSerialization JSONObjectWithData:r options:0 error:nil];
    assert([v[@"route"] isEqual:@"metalfx"] && [v[@"width"] intValue]==1920 && [v[@"height"] intValue]==1080);
    assert([v[@"outputWidth"] intValue]==2560 && [v[@"outputHeight"] intValue]==1440);
    assert([v[@"metalFXFrames"] intValue]==1 && [v[@"frames"] intValue]==5);
    vela_present_begin();
    vela_present_end(1920,1080,2560,1440,true,true);
    assert(GET(vltPicture)>>60==VLTFiltered && GET(vltMetalFXFrames)==1);
}
static void liveChecks(NSString *directory,BOOL cached) {
    assert(directory.isAbsolutePath && [directory.lastPathComponent isEqual:@"Fixture"]);
    assert(setenv("VELA_TEXTURE_DIR",directory.fileSystemRepresentation,1)==0);
    NSString *mode=[directory stringByAppendingPathComponent:@"mode"];
    assert([@"1" writeToFile:mode atomically:YES encoding:NSUTF8StringEncoding error:NULL]);
    assert(vltActive());
    frameChecks();
    if (!vltFramesOnly) assert(vltConfiguration().configurationModelStatus==VTSuperResolutionScalerConfigurationModelStatusReady);
    id<MTLDevice> gpu=MTLCreateSystemDefaultDevice();
    assert(gpu);
    id<MTLBuffer> buffer=[gpu newBufferWithLength:512*32+128 options:MTLResourceStorageModeShared];
    NSData *input=blocks(1);
    const uint8_t *src=input.bytes;
    for(int j=0;j<32;j++)memcpy((uint8_t *)buffer.contents+128+j*512,src+j*256,256);
    MTLTextureDescriptor *d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBC1_RGBA
                                                    width:128 height:128 mipmapped:YES];
    d.usage=MTLTextureUsageShaderRead|MTLTextureUsagePixelFormatView;
    d.storageMode=MTLStorageModePrivate;
    id<MTLTexture> t=[gpu newTextureWithDescriptor:d],other=[gpu newTextureWithDescriptor:d];
    assert(t&&other);
    VLTTestEncoder *enc=VLTTestEncoder.new;
    void *render=(__bridge void *)enc,*raw=(__bridge void *)t,*buf=(__bridge void *)buffer;
    vela_texture_upload(raw,buf,buffer.length,512,128,128);
    assert(!vltGet(t));
    vela_texture_upload(raw,buf,128,512,128,128);
    if (vltFramesOnly) {
        vela_texture_copy((__bridge void *)other,raw,true);
        assert(!GET(vltEnabled) && !vltGet(t) && !vltGet(other));
        assert(!GET(vltRaw) && !GET(vltGPU) && !GET(vltCandidates));
        assert(GET(vltBaseCount[1])==2 && !vela_texture_bind(render,raw,0));
        puts("Frames-only path kept texture storage and cache work disabled");
        return;
    }
    assert(vltGet(t) && [((VLTMap *)vltGet(t))->data isEqual:input]);
    assert(!vela_texture_bind(render,raw,0));
    for(int i=0;!enc.texture && i<1600;i++)tick(t,enc,1);
    assert(enc.texture && enc.texture.width==256 && enc.texture.height==256);
    assert(enc.texture.mipmapLevelCount==9 && enc.texture.pixelFormat==MTLPixelFormatRGBA8Unorm);
    id<MTLTexture> srgb=[t newTextureViewWithPixelFormat:MTLPixelFormatBC1_RGBA_sRGB];
    assert(srgb && vela_texture_bind(render,(__bridge void *)srgb,0));
    assert(enc.texture.pixelFormat==MTLPixelFormatRGBA8Unorm_sRGB);
    assert(!vela_texture_bind(render,raw,16));
    vela_texture_upload((__bridge void *)other,buf,128,512,128,128);
    tick(other,enc,15);
    assert(vela_texture_bind(render,(__bridge void *)other,0));
    dispatch_sync(vltWorker,^{
        assert(vltShared==1 && vltErrors==0);
        assert(cached ? (vltHits==1 && vltInference==0) : (vltHits==0 && vltInference==1));
        // A large map waiting for space must yield to the next candidate.
        uint64_t maximum=vltGPUCap;
        vltGPUCap=0;
        VLTMap *blocked=VLTMap.new,*next=VLTMap.new;
        blocked->width=64;blocked->height=256;blocked->bc=1;
        blocked->data=input;atomic_fetch_add(&vltRaw,input.length);
        SET(blocked->count,300);SET(next->count,4);
        unsigned at=GET(vltFrames);
        SET(blocked->last,at);SET(next->last,at);
        [vltPending addObject:blocked];[vltPending addObject:next];
        vltProcess(blocked);
        assert(blocked->deferred && vltPriority(at)==next);
        [vltPending removeObject:next];[vltPending removeObject:blocked];
        vltGPUCap=maximum;
        NSString *key=vltDigest(input,128,128,1);
        assert(vltCached(key,128*128*16));
        assert(!vltCached(key,100));
        if(cached) {
            NSString *path=[vltCacheDirectory stringByAppendingPathComponent:key];
            NSMutableData *bad=[NSMutableData dataWithContentsOfFile:path];
            ((uint8_t *)bad.mutableBytes)[1000]^=1;
            assert([bad writeToFile:path atomically:YES]);
            assert(!vltCached(key,128*128*16));
        }
    });
    assert([@"0" writeToFile:mode atomically:YES encoding:NSUTF8StringEncoding error:NULL]);
    tick(t,enc,26);
    assert(!vela_texture_bind(render,raw,0));
    assert([@"1" writeToFile:mode atomically:YES encoding:NSUTF8StringEncoding error:NULL]);
    tick(t,enc,26);
    assert(vela_texture_bind(render,raw,0));
    vela_texture_copy((__bridge void *)other,raw,true);
    assert(vela_texture_bind(render,(__bridge void *)other,0));
    vela_texture_copy((__bridge void *)other,raw,false);
    assert(!vela_texture_bind(render,(__bridge void *)other,0));
    vela_texture_upload(raw,buf,128,512,64,128);
    assert(!vela_texture_bind(render,raw,0));
    printf("Metal and VideoToolbox passed (%s), including sRGB, mipmaps, memory pressure, switching and invalidation\n",
           cached?"warm cache":"cold inference");
}
static int adaptiveRun(double hz,int fps) {
    VFGClock clock={0};
    int count=0;
    for (int i=0;i<=fps;i++) {
        // Uneven time obtaining a drawable does not mean a slower producer.
        double queued=(i%3)*.0006;
        count+=vfgFill(&clock,1000.+i/(double)fps+queued,queued,hz,i!=0,0);
    }
    return count;
}
static void adaptiveChecks(void) {
    assert(adaptiveRun(144,108)==36);
    assert(adaptiveRun(144,120)==24);
    assert(adaptiveRun(144,144)==0 && adaptiveRun(144,160)==0);
    assert(adaptiveRun(144,72)==72 && adaptiveRun(144,48)==48);
    assert(adaptiveRun(120,80)==40 && adaptiveRun(240,180)==60);
    assert(adaptiveRun(143.91,108)==35);
    VFGClock clock={0};
    assert(!vfgFill(&clock,1,0,144,false,0));
    assert(!vfgFill(&clock,1.01,0,144,true,0));
    assert(!vfgFill(&clock,1.03,.007,144,true,0)); // real frame already waiting
    assert(!vfgFill(&clock,1.04,0,144,false,0));  // mode change
    assert(!vfgFill(&clock,1.10,0,144,true,0));   // discontinuity
    assert(!vfgFill(&clock,1.09,0,144,true,0));
    assert(!vfgFill(&clock,1.11,NAN,144,true,0));
    assert(!vfgFill(&clock,1.12,0,144,true,0));
    // Each extra presentation now makes the next packet arrive 6 ms
    // later. Crediting that as demand would lock a fast game to half rate.
    clock=(VFGClock){0};
    double t=1;
    int n=0;
    for (int i=0;i<=108;i++) {
        bool insert=vfgFill(&clock,t,0,144,i!=0,0);
        n+=insert;
        clock.blocked=insert?.006:0;
        t+=1./108+clock.blocked;
    }
    assert(n==36);
    assert(!vfgFill(&clock,t+.015,0,144,true,2));
    assert(!vfgFill(&clock,t+.030,0,144,true,3));
    assert(vfgFill(&clock,t+.041,0,144,true,1));
    // A presenter that waits while the game runs at an independent 108
    // FPS has the *same* deficit, even if acquiring a drawable took 6 ms.
    clock=(VFGClock){0};n=0;
    for (int i=0;i<=108;i++) {
        bool insert=vfgFill(&clock,1+i/108.,0,144,i!=0,0);
        n+=insert;
        clock.blocked=insert?.006:0;
    }
    assert(n==36);
    VFGDepth *depth=[VFGDepth new],*other=[VFGDepth new];
    SET(depth->outstanding,3);
    vfgDelivered(depth,true,0);
    vfgDelivered(depth,false,2);
    assert(!GET(depth->discardedAt) && GET(depth->outstanding)==1);
    vfgDelivered(depth,false,0);
    uint64_t last=GET(depth->discardedAt);
    assert(!GET(depth->outstanding) && last && vfgRecovering(depth,last));
    assert(vfgRecovering(depth,last+124999999) && !vfgRecovering(depth,last+125000000));
    assert(!vfgRecovering(other,last));
    vfgDelivered(nil,false,0);
    puts("Adaptive budget, overlapping waits and real-frame recovery checks passed");
}
static void pacingChecks(void) {
    adaptiveChecks();
    assert(vfgFrequency(143908000,0)==144 && vfgFrequency(144000000,1./144)==144);
    assert(vfgFrequency(120000000,0)==120 && vfgFrequency(240000000,0)==240);
    assert(!vfgFrequency(0,0) && !vfgFrequency(60000000,0));
    assert(!vfgFrequency(144000000,1./90) && !vfgFrequency(144000000,NAN));
    assert(!vfgRecent(0,1) && !vfgRecent(1,50000001) && vfgRecent(2,15000000));
    SET(vfgRate,144);
    for (int n=0;n<=864;n++) {
        double at=100.0+n/144.;
        vfgRecord(at,at-0.01,(n&1)!=0,.002);
    }
    vfgRecord(0,0,true,.002);
    vfgRecord(103,102,false,.002);
    vfgRecord(106,105,true,.002);
    vfgWait(.015,.012,.006);
    vfgGPU(0,1,2);
    vfgGPU(100,99,101);
    vfgGPU(100,101,NAN);
    vfgGPU(100,100.25,100.375);
    NSDictionary *stats=vfgReport();
    assert([stats[@"gpuSamples"] intValue]==1 && [stats[@"gpuWaitMS"] intValue]==250 && [stats[@"gpuRunMS"] intValue]==125);
    assert([stats[@"game"] intValue]==433 && [stats[@"generated"] intValue]==432);
    assert(fabs([stats[@"gameAgeMS"] doubleValue]-433*12.)<.01);
    assert([stats[@"displayFPS"] intValue]==144 && [stats[@"gameFPS"] intValue]==72);
    assert([stats[@"generatedDrops"] intValue]==1 && [stats[@"outOfOrder"] intValue]==1);
    assert([stats[@"intervalsQuarterMS"][28] intValue]==864);
    assert([stats[@"duplicates"] intValue]==1 && ![stats[@"missedRefreshes"] intValue]);
    assert([stats[@"queueMS"] intValue]==15 && [stats[@"drawableMS"] intValue]==12 &&
           [stats[@"secondMS"] intValue]==6);
    vfgRecord(106+2./144.,106,false,.002);
    assert([vfgReport()[@"missedRefreshes"] intValue]==1 && ![vfgReport()[@"late"] intValue]);
    vfgRecord(109,108.99,false,.002);
    assert([vfgReport()[@"late"] intValue]==1);
    vfgSelect(VFGOriginalMode);
    vfgSelect(VFGOriginalMode);
    assert(GET(vfgGeneration)==1 && ![vfgReport()[@"displayFPS"] intValue]);
    double now=CACurrentMediaTime()+120;
    for (int n=0;n<=180;n++) vfgRecord(now+n/90.,now+n/90.-.01,false,.002);
    stats=vfgReport();
    assert([stats[@"gameFPS"] intValue]==90 && [stats[@"displayFPS"] intValue]==90);
    assert([stats[@"generated"] intValue]==432);
    // Repeated snapshots during a compositor outage must not report the
    // last good rate or add new frames. A return starts a fresh window.
    stats=vfgReportAt(CACurrentMediaTime()+1);
    assert([stats[@"stale"] boolValue] && [stats[@"displayFPS"] intValue]==0);
    vfgVisibility(false);vfgVisibility(false);
    vfgRecord(now+3,now+2.99,false,.002);
    stats=vfgReport();
    assert([stats[@"visibilityChanges"] intValue]==1 && [stats[@"occluded"] boolValue]);
    assert([stats[@"gameFPS"] intValue]==0 && [stats[@"stale"] boolValue]);
    vfgVisibility(true);
    for (int n=0;n<=60;n++) vfgRecord(now+4+n/60.,now+4+n/60.-.01,false,.002);
    stats=vfgReport();
    assert([stats[@"visibilityChanges"] intValue]==2 && ![stats[@"occluded"] boolValue]);
    assert(![stats[@"stale"] boolValue] && [stats[@"displayFPS"] intValue]==60);
    vfgSelect(VFGDoubleMode);
    assert(GET(vfgGeneration)==4 && ![vfgReport()[@"gameFPS"] intValue]);
    SET(vfgStatus,VFGActive);
    assert(vela_frame_paced_hz()==144);
    vfgSelect(VFGAdaptiveMode);
    assert(vela_frame_paced_hz()==0 && [vfgReport()[@"adaptive"] boolValue]);
    vfgSelect(VFGOriginalMode);
    assert(vela_frame_paced_hz()==0);
    vfgSelect(VFGAdaptiveMode);
    assert(GET(vfgGeneration)==10 && vela_frame_paced_hz()==0);
    vfgSelect(VFGDoubleMode);
    assert(vela_frame_paced_hz()==144);
    SET(vfgStatus,VFGOff);
    puts("Refresh limits, gaps, independent counters and live A/B switching passed");
}
int main(int argc,char **argv) {@autoreleasepool{
    pacingChecks();
    colorChecks();
    if(argc==3 && !strcmp(argv[2],"frames")) assert(setenv("VELA_TEXTURE_FRAMES_ONLY","1",1)==0);
    if(argc==3)liveChecks([NSString stringWithUTF8String:argv[1]],strcmp(argv[2],"warm")==0);
    return 0;
}}
