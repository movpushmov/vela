// Vela Lab • color-only SDR interpolation. One engine per active Metal
// layer. The same serial Metal queue writes history and consumes it.
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
static const uint8_t vfgShader[] = {
#embed "Motion.metal"
};
#pragma clang diagnostic pop

static id<MTLTexture> vfgTexture(id<MTLDevice> d, NSUInteger w, NSUInteger h, BOOL field) {
    MTLTextureDescriptor *t=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:
        field?MTLPixelFormatRGBA16Float:MTLPixelFormatBGRA8Unorm width:w height:h mipmapped:!field];
    t.storageMode=MTLStorageModePrivate;
    t.usage=MTLTextureUsageShaderRead | (field?MTLTextureUsageShaderWrite:MTLTextureUsageRenderTarget);
    // Level four of the motion grid also reads level three of the image.
    if (!field) t.mipmapLevelCount=4;
    return [d newTextureWithDescriptor:t];
}

@interface VFGInterpolator : NSObject {
@public
    id<MTLTexture> frame[2];
@private
    id<MTLTexture> flow[5],seeds;
    id<MTLComputePipelineState> motion,continuity,camera;
    id<MTLRenderPipelineState> midpoint;
    id<MTLBuffer> cut;
    BOOL needsPyramid[2];
}
- (instancetype)initWithDevice:(id<MTLDevice>)device width:(NSUInteger)w height:(NSUInteger)h;
- (BOOL)encode:(id<MTLCommandBuffer>)cb index:(unsigned)i
     previous:(BOOL)hasPrevious into:(id<MTLTexture>)outTexture;
@end
@implementation VFGInterpolator
- (instancetype)initWithDevice:(id<MTLDevice>)device width:(NSUInteger)w height:(NSUInteger)h {
    if (!(self=[super init])) return nil;
    if (!device || w<64 || h<64 || w>4096 || h>4096 || w*h>4096*2160) return nil;
    NSString *source=[[NSString alloc] initWithBytes:vfgShader length:sizeof(vfgShader)
                                           encoding:NSUTF8StringEncoding];
    NSError *error=nil;
    id<MTLLibrary> lib=[device newLibraryWithSource:source options:nil error:&error];
    if (!lib) {
        NSLog(@"Vela: motion shader unavailable (%@)",error.localizedDescription);
        return nil;
    }
    camera=[device newComputePipelineStateWithFunction:[lib newFunctionWithName:@"vfgCamera"] error:&error];
    motion=[device newComputePipelineStateWithFunction:[lib newFunctionWithName:@"vfgMotion"] error:&error];
    continuity=[device newComputePipelineStateWithFunction:[lib newFunctionWithName:@"vfgContinuity"] error:&error];
    MTLRenderPipelineDescriptor *render=[MTLRenderPipelineDescriptor new];
    render.vertexFunction=[lib newFunctionWithName:@"vfgTriangle"];
    render.fragmentFunction=[lib newFunctionWithName:@"vfgMidpoint"];
    render.colorAttachments[0].pixelFormat=MTLPixelFormatBGRA8Unorm;
    midpoint=[device newRenderPipelineStateWithDescriptor:render error:&error];
    if (!midpoint || camera.maxTotalThreadsPerThreadgroup<256 || motion.maxTotalThreadsPerThreadgroup<64 ||
        continuity.maxTotalThreadsPerThreadgroup<256) return nil;
    cut=[device newBufferWithLength:sizeof(uint32_t) options:MTLResourceStorageModePrivate];
    for (int i=0;i<2;i++) frame[i]=vfgTexture(device,w,h,NO);
    seeds=vfgTexture(device,(w+255)/256,(h+255)/256,YES);
    if (!seeds || !cut || !frame[0] || !frame[1]) return nil;
    for (int level=0;level<=4;level++) {
        NSUInteger step=MAX(8,4<<level);
        flow[level]=vfgTexture(device,(w+step-1)/step,(h+step-1)/step,YES);
        if (!flow[level]) return nil;
    }
    return self;
}

- (BOOL)encode:(id<MTLCommandBuffer>)cb index:(unsigned)i
     previous:(BOOL)hasPrevious into:(id<MTLTexture>)outTexture {
    if (!cb || i>1 || cb.device!=frame[i].device) return NO;
    // Keep level zero current on every frame. At native cadence there may
    // be no gaps to fill. Build the motion pyramid only for images used
    // in an actual interpolation, once per image on this serial queue.
    needsPyramid[i]=YES;
    if (!hasPrevious) return YES;
    if (outTexture.width!=frame[i].width || outTexture.height!=frame[i].height ||
        outTexture.pixelFormat!=MTLPixelFormatBGRA8Unorm || outTexture.sampleCount!=1 ||
        outTexture.device!=cb.device) return NO;

    id<MTLBlitCommandEncoder> blit=cb.blitCommandEncoder;
    if (!blit) return NO;
    for (unsigned j=0;j<2;j++) if (needsPyramid[j]) {
        [blit generateMipmapsForTexture:frame[j]];
        needsPyramid[j]=NO;
    }
    [blit endEncoding];
    // Serial dispatch and tracked resources order each pyramid level.
    id<MTLComputeCommandEncoder> compute=cb.computeCommandEncoder;
    if (!compute) return NO;
    [compute setComputePipelineState:camera];
    [compute setTexture:frame[1-i] atIndex:0];
    [compute setTexture:frame[i] atIndex:1];
    [compute setTexture:seeds atIndex:2];
    [compute dispatchThreadgroups:MTLSizeMake(seeds.width,seeds.height,1) threadsPerThreadgroup:MTLSizeMake(256,1,1)];
    [compute setComputePipelineState:motion];
    [compute setTexture:seeds atIndex:4];
    for (int level=4;level>=0;level--) {
        uint32_t mip=(uint32_t)level;
        [compute setBytes:&mip length:sizeof(mip) atIndex:0];
        [compute setTexture:level==4?frame[i]:flow[level+1] atIndex:2];
        [compute setTexture:flow[level] atIndex:3];
        [compute dispatchThreads:MTLSizeMake(flow[level].width,flow[level].height,1)
               threadsPerThreadgroup:MTLSizeMake(8,8,1)];
    }
    [compute setComputePipelineState:continuity];
    [compute setTexture:flow[0] atIndex:0];
    [compute setBuffer:cut offset:0 atIndex:0];
    [compute dispatchThreadgroups:MTLSizeMake(1,1,1) threadsPerThreadgroup:MTLSizeMake(256,1,1)];
    [compute endEncoding];

    MTLRenderPassDescriptor *pass=MTLRenderPassDescriptor.renderPassDescriptor;
    pass.colorAttachments[0].texture=outTexture;
    pass.colorAttachments[0].loadAction=MTLLoadActionDontCare;
    pass.colorAttachments[0].storeAction=MTLStoreActionStore;
    id<MTLRenderCommandEncoder> render=[cb renderCommandEncoderWithDescriptor:pass];
    if (!render) return NO;
    [render setRenderPipelineState:midpoint];
    [render setFragmentTexture:frame[1-i] atIndex:0];
    [render setFragmentTexture:frame[i] atIndex:1];
    [render setFragmentTexture:flow[0] atIndex:2];
    [render setFragmentBuffer:cut offset:0 atIndex:0];
    [render drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [render endEncoding];
    return YES;
}
@end
