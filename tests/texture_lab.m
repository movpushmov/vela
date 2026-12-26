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
        vela_texture_present(NULL,(__bridge void *)t);
        usleep(12500);
    }
}
static void liveChecks(NSString *directory,BOOL cached) {
    assert(directory.isAbsolutePath && [directory.lastPathComponent isEqual:@"Fixture"]);
    assert(setenv("VELA_TEXTURE_DIR",directory.fileSystemRepresentation,1)==0);
    NSString *mode=[directory stringByAppendingPathComponent:@"mode"];
    assert([@"1" writeToFile:mode atomically:YES encoding:NSUTF8StringEncoding error:NULL]);
    assert(vltConfiguration().configurationModelStatus==VTSuperResolutionScalerConfigurationModelStatusReady);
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
int main(int argc,char **argv) {@autoreleasepool{
    colorChecks();
    if(argc==3)liveChecks([NSString stringWithUTF8String:argv[1]],strcmp(argv[2],"warm")==0);
    return 0;
}}
