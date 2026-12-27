// Vela downstream extension for the mtld3d Unix library. Only a Lab
// launch with an explicit per-card directory enables it. No PE patches.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <objc/runtime.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <time.h>
#import "Scaler.inc"
#import "Color.inc"
#import "Cache.inc"

#define GET(n) atomic_load_explicit(&(n),memory_order_relaxed)
#define SET(n,v) atomic_store_explicit(&(n),(v),memory_order_relaxed)
#define INC(n) atomic_fetch_add_explicit(&(n),1,memory_order_relaxed)
#import "FrameMetrics.inc"
static _Atomic uint64_t vltRaw, vltGPU, vltBinds, vltDraws;
static _Atomic unsigned vltUploads, vltCandidates, vltChanges, vltFrames, vltSkipped,
    vltSlots[16], vltApplied[16], vltBaseCount[4];
// The worker takes one coherent snapshot of source and visible picture.
// Resolution is capped at 32767 pixels per axis. No Metal handle is saved.
enum { VLTNoPass=0, VLTSameSize, VLTMetalFX, VLTTransition, VLTFiltered };
static _Atomic uint64_t vltPicture;
static _Atomic unsigned vltMetalFXFrames, vltTransitionFrames, vltFilteredFrames, vltFailedFrames;
// mtld3d can issue unrelated MetalFX readbacks on another thread, or on
// this thread before Present. The latch covers only the synchronous
// begin/encode/end interval. A fallback after a declined scaler stays false.
static _Thread_local bool vltInPresent, vltFXEncoded;
static uint64_t vltPictureInfo(size_t w,size_t h,size_t outW,size_t outH,unsigned route) {
    if (!w || !h || !outW || !outH || (w | h | outW | outH)>32767) return 0;
    return w | (h<<15) | (outW<<30) | (outH<<45) | ((uint64_t)route<<60);
}
static bool vltFramesOnly, vltCompare;
static _Atomic bool vltWanted, vltEnabled;
static uint64_t vltGPUCap;
static const uint64_t vltRawCap=128*1024*1024;
static unsigned vltDeferred, vltShared, vltConsecutiveErrors;
static char vltAssociation;
static int vltKinds[VLTEnd], vltInference, vltErrors, vltHits, vltStatus, vltEvicted;
static double vltLastMS;
static VLTScaler *vltScaler;
static dispatch_queue_t vltWorker;
static dispatch_source_t vltTicker;

@interface VLTSurface : NSObject {
@public id<MTLTexture> linear, srgb;
    uint64_t storage;
}
@end
@implementation VLTSurface
- (void)dealloc {atomic_fetch_sub(&vltGPU,storage);}
@end

@interface VLTMap : NSObject {
@public
    int width, height, bc;
    _Atomic unsigned last, count, lastUsed;
    _Atomic bool enqueued;
    NSData *data;
    id<MTLDevice> device;
    NSString *key;
    // The worker alone owns these fields. A temporarily full cache must
    // neither block smaller maps nor keep waking the CPU while paused.
    unsigned deferredAt;
    BOOL deferred;
    _Atomic bool rejected;
}
@property (atomic,strong) VLTSurface *surface;
@end
@implementation VLTMap
- (void)dealloc { atomic_fetch_sub(&vltRaw,data.length); }
@end
static NSHashTable<VLTMap *> *vltPending;
static NSMapTable<NSString *,VLTSurface *> *vltSharedSurfaces;
static unsigned vltAge(unsigned frame,unsigned last) {
    // A simultaneous bind can see the next frame before a worker scan ends.
    return frame<last ? 0 : frame-last;
}

// An uploaded map cannot own its Metal source. When the game drops the last
// source/view, the weak worklist stops retaining either set of pixels.
static void vltReject(VLTMap *m) {
    SET(m->rejected,true);
    atomic_fetch_sub(&vltRaw,m->data.length);
    m->data=nil;
    [vltPending removeObject:m];
}
static bool vltReserve(uint64_t need, unsigned frame) {
    if (GET(vltGPU)+need<=vltGPUCap) return true;
    NSMutableArray *cold=NSMutableArray.new;
    for (VLTMap *m in vltPending)
        if (m.surface && vltAge(frame,GET(m->last))>300) [cold addObject:m];
    [cold sortUsingComparator:^NSComparisonResult(VLTMap *a,VLTMap *b) {
        return [@(GET(a->last)) compare:@(GET(b->last))];
    }];
    for (VLTMap *m in cold) {
        m.surface=nil;
        ++vltEvicted;
        if (GET(vltGPU)+need<=vltGPUCap) return true;
    }
    return false;
}
static void vltProcess(VLTMap *m) {
    int w=m->width,h=m->height;
    if (!m->key) m->key=vltDigest(m->data,w,h,m->bc);
    VLTSurface *shared=[vltSharedSurfaces objectForKey:m->key];
    if (shared && shared->linear.device==m->device) {
        m.surface=shared;
        ++vltShared;
        return;
    }
    uint64_t need=(uint64_t)w*h*16*4/3+65536;
    if (!vltReserve(need,GET(vltFrames))) {
        m->deferredAt=GET(vltFrames);m->deferred=YES;
        ++vltDeferred;
        return;
    }
    m->deferred=NO;
    VLTKind kind;
    NSData *base=vltDecode(m->data,w,h,m->bc,&kind);
    ++vltKinds[kind];
    if (!base) {vltReject(m);return;}
    NSData *scaled=vltCached(m->key,w*h*16);
    if (scaled && vltValidate(base,scaled,w,h)) ++vltHits;
    else {
        if (!vltScaler) vltScaler=VLTScaler.new;
        NSError *error=nil;
        double t=NSProcessInfo.processInfo.systemUptime;
        scaled=[vltScaler scale:base width:w height:h error:&error];
        vltLastMS=1000*(NSProcessInfo.processInfo.systemUptime-t);
        if (!scaled || !vltValidate(base,scaled,w,h)) {
            ++vltErrors;++vltConsecutiveErrors;
            vltStatus=error?(int)error.code:(scaled?-2:-1);
            vltReject(m);return;
        }
        vltConsecutiveErrors=0;
        ++vltInference;
        vltStore(m->key,scaled);
    }
    MTLTextureDescriptor *d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                         width:w*2 height:h*2 mipmapped:YES];
    d.storageMode=MTLStorageModeShared;
    d.usage=MTLTextureUsageShaderRead|MTLTextureUsagePixelFormatView;
    VLTSurface *surface=VLTSurface.new;
    surface->linear=[m->device newTextureWithDescriptor:d];
    if (!surface->linear) {++vltErrors;vltReject(m);return;}
    vltMips(surface->linear,scaled,base);
    surface->srgb=[surface->linear newTextureViewWithPixelFormat:MTLPixelFormatRGBA8Unorm_sRGB];
    if (!surface->srgb || GET(vltGPU)+surface->linear.allocatedSize>vltGPUCap) {
        ++vltErrors;vltReject(m);return;
    }
    surface->storage=surface->linear.allocatedSize;
    atomic_fetch_add(&vltGPU,surface->storage);
    [vltSharedSurfaces setObject:surface forKey:m->key];
    m.surface=surface;
}

static VLTMap *vltPriority(unsigned frame) {
    uint64_t best=0;
    VLTMap *choice=nil;
    for (VLTMap *m in vltPending) {
        if (GET(m->rejected) || m.surface) continue;
        if (m->deferred && vltAge(frame,m->deferredAt)<360) continue;
        unsigned n=GET(m->count),age=vltAge(frame,GET(m->last));
        if (n<2 || age>90) continue;
        uint64_t priority=(1+MIN(n,600u))*(uint64_t)(age<3 ? 12 : 1);
        if (m->key && vltFiles[m->key]) priority*=32;
        if (priority>best) {best=priority;choice=m;}
    }
    return choice;
}

static NSString *vltPath(NSString *leaf) {return [vltDirectory stringByAppendingPathComponent:leaf];}
static int vltRead(NSString *file) {
    int fd=open(vltPath(file).fileSystemRepresentation,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if (fd<0) return -1;
    char value=0;
    ssize_t n=read(fd,&value,1);
    close(fd);
    return n>0 ? value : -1;
}

static bool vltActive(void);
#import "Preview.inc"

static void vltReport(void) {
    unsigned active=0,ready=0,queued=0,frame=GET(vltFrames);
    NSMutableArray *slots=NSMutableArray.new,*replaced=NSMutableArray.new;
    for (VLTMap *m in vltPending) {
        if (m.surface) {
            ready++;
            if (GET(vltEnabled) && vltAge(frame,GET(m->lastUsed))<5 && GET(m->lastUsed)>0) active++;
        } else if (!GET(m->rejected) && vltAge(frame,GET(m->last))<90 && GET(m->count)>1) queued++;
    }
    for (int i=0;i<16;i++) { [slots addObject:@(GET(vltSlots[i]))];[replaced addObject:@(GET(vltApplied[i]))]; }
    uint64_t picture=GET(vltPicture);
    NSArray *routes=@[@"failed",@"native",@"metalfx",@"settling",@"filter"];
    NSDictionary *stats=@{@"version":@2,@"pid":@(getpid()),@"presentation":vfgReport(),@"preview":@(GET(vltPreviewVisible)),
        @"width":@(picture&32767),@"height":@((picture>>15)&32767),
        @"outputWidth":@((picture>>30)&32767),@"outputHeight":@((picture>>45)&32767),
        @"route":routes[picture>>60],@"metalFXFrames":@(GET(vltMetalFXFrames)),
        @"transitionFrames":@(GET(vltTransitionFrames)),@"filteredFrames":@(GET(vltFilteredFrames)),
        @"failedFrames":@(GET(vltFailedFrames)),
        @"frames":@(frame),@"enabled":@(GET(vltEnabled)),@"ready":@(ready),@"active":@(active),@"queued":@(queued),
        @"gpuLimitMiB":@(vltGPUCap/vltMiB),@"deferred":@(vltDeferred),@"shared":@(vltShared),
        @"generated":@(vltInference),@"cached":@(vltHits),@"errors":@(vltErrors),@"error":@(vltStatus),
        @"inferenceMS":@((int)vltLastMS),@"gpuMiB":@(GET(vltGPU)/vltMiB),@"cpuMiB":@(GET(vltRaw)/vltMiB),
        @"diskMiB":@(vltBytes/vltMiB),@"uploads":@(GET(vltUploads)),@"candidates":@(GET(vltCandidates)),
        @"changed":@(GET(vltChanges)),@"limited":@(GET(vltSkipped)),@"evicted":@(vltEvicted),
        @"bc1":@(GET(vltBaseCount[1])),@"bc2":@(GET(vltBaseCount[2])),@"bc3":@(GET(vltBaseCount[3])),
        @"transparent":@(vltKinds[VLTCutout]),@"normals":@(vltKinds[VLTNormal]),@"flat":@(vltKinds[VLTFlat]),
        @"bindings":@(GET(vltBinds)),@"replaced":@(GET(vltDraws)),@"slots":slots,@"applied":replaced};
    [[NSJSONSerialization dataWithJSONObject:stats options:0 error:NULL] writeToFile:vltPath(@"stats.json") atomically:YES];
}
static void vltTick(void) {
    static uint64_t reportAt,pollAt;
    static unsigned reported,processed;
    static bool previous;
    uint64_t now=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    if (now>=pollAt) {
        if (vltCompare) {
            int frameMode=vltRead(@"interpolate");
            if (frameMode=='0') vfgSelect(VFGOriginalMode);
            else if (frameMode=='1') vfgSelect(VFGDoubleMode);
            else if (frameMode=='2') vfgSelect(VFGAdaptiveMode);
        }
        if (!vltFramesOnly) SET(vltWanted,vltRead(@"mode")=='1');
        pollAt=now+100000000;
    }
    unsigned frame=GET(vltFrames);
    bool current=GET(vltEnabled);
    if (current!=previous || (now>=reportAt && frame!=reported)) {
        vltReport();reportAt=now+750000000;reported=frame;previous=current;
    }
    if (frame==processed || !GET(vltWanted) || vltConsecutiveErrors>=4) return;
    processed=frame;
    // Warm disk hits and cheap rejections can share a tick, with a small
    // wall time budget. Run at most one uncached inference per iteration.
    int before=vltInference;
    for (int n=0;n<5 && vltInference==before;n++) @autoreleasepool {
        VLTMap *next=vltPriority(frame);
        if (!next) break;
        @try {vltProcess(next);}
        @catch (NSException *e) {
            ++vltErrors;++vltConsecutiveErrors;vltStatus=-3;vltReject(next);
            vltScaler=nil;break;
        }
        if (clock_gettime_nsec_np(CLOCK_UPTIME_RAW)-now>=4500000) break;
    }
}

static bool vltActive(void) {
    static dispatch_once_t once;
    static bool on;
    dispatch_once(&once,^{
        const char *path=getenv("VELA_TEXTURE_DIR");
        if (!path || path[0]!='/') return;
        @autoreleasepool {
            NSString *folder=[NSString stringWithUTF8String:path];
            if (![folder.stringByDeletingLastPathComponent.lastPathComponent isEqual:@"TextureLab"] ||
                ![folder isEqual:folder.stringByResolvingSymlinksInPath]) return;
            vltDirectory=folder;
            int mode=vltRead(@"mode");
            if (mode!='0' && mode!='1') return;
            on=true;
            vltFramesOnly=getenv("VELA_TEXTURE_FRAMES_ONLY")!=NULL;
            const char *pair=getenv("VELA_TEXTURE_INTERPOLATE");
            vltCompare=pair && (!strcmp(pair,"1") || !strcmp(pair,"2"));
            if (vltCompare && *pair=='2') vfgSelect(VFGAdaptiveMode);
            if (vltFramesOnly) mode='0';
            SET(vltWanted,mode=='1'); SET(vltEnabled,mode=='1');
            vltWorker=dispatch_queue_create("vela.texture.processing",
                dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL,QOS_CLASS_UTILITY,0));
            vltPending=NSHashTable.weakObjectsHashTable;
            vltSharedSurfaces=NSMapTable.strongToWeakObjectsMapTable;
            uint64_t ram=NSProcessInfo.processInfo.physicalMemory;
            vltGPUCap=MAX(128*vltMiB,MIN(768*vltMiB,ram/64));
            if (!vltFramesOnly) dispatch_async(vltWorker,^{@autoreleasepool{vltLoadIndex();}});
            vltTicker=dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,0,0,vltWorker);
            dispatch_source_set_timer(vltTicker,dispatch_time(DISPATCH_TIME_NOW,0),
                vltFramesOnly?150000000:25000000,5000000);
            dispatch_source_set_event_handler(vltTicker,^{@autoreleasepool{vltTick();}});
            dispatch_resume(vltTicker);
        }
    });
    return on;
}
static id<MTLTexture> vltRoot(id<MTLTexture> texture) {
    id<MTLTexture> parent;
    while ((parent=texture.parentTexture)) texture=parent;
    return texture;
}
static void vltSet(id<MTLTexture> t,id entry) {
    objc_setAssociatedObject(t,&vltAssociation,entry,OBJC_ASSOCIATION_RETAIN);
}
static id vltGet(id<MTLTexture> t) {
    return objc_getAssociatedObject(t,&vltAssociation);
}

void vela_texture_upload(void *destination,void *source,size_t offset,size_t pitch,size_t w,size_t h) {
    if (!vltActive()) return;
    INC(vltUploads);
    id<MTLTexture> t=vltRoot((__bridge id<MTLTexture>)destination);
    int bc=vltBC(t.pixelFormat);
    if (!bc) return;
    INC(vltBaseCount[bc]);
    // No image model for the lifetime of this process. Do not cache maps
    // or retain texture data. The normal off mode can still switch live.
    if (vltFramesOnly) return;
    if (vltGet(t)) {vltSet(t,NSNull.null);INC(vltChanges);return;}
    if (t.textureType!=MTLTextureType2D || t.arrayLength!=1 || t.sampleCount!=1 ||
        (t.usage & (MTLTextureUsageRenderTarget|MTLTextureUsageShaderWrite)) || t.mipmapLevelCount<3 ||
        w!=t.width || h!=t.height || w<64 || h<64 || w>1024 || h>1024 ||
        w>h*4 || h>w*4 || (w&(w-1)) || (h&(h-1))) return;
    id<MTLBuffer> buffer=(__bridge id<MTLBuffer>)source;
    if (buffer.storageMode!=MTLStorageModeShared || !buffer.contents) return;
    size_t row=(w/4)*(bc==1?8:16), rows=h/4, size=row*rows;
    if (pitch<row || offset>buffer.length || row>buffer.length-offset ||
        (rows-1)>(buffer.length-offset-row)/pitch) return;
    if (atomic_fetch_add(&vltRaw,size)+size>vltRawCap) {
        atomic_fetch_sub(&vltRaw,size);
        INC(vltSkipped);return;
    }
    const uint8_t *src=((const uint8_t *)buffer.contents)+offset;
    VLTMap *m=VLTMap.new;
    m->width=(int)w; m->height=(int)h; m->bc=bc; m->device=t.device;
    NSMutableData *data=[NSMutableData dataWithLength:size];
    uint8_t *out=data.mutableBytes;
    if (pitch==row) memcpy(out,src,size);
    else for (size_t y=0;y<rows;y++) memcpy(out+row*y,src+pitch*y,row);
    m->data=data;
    vltSet(t,m); INC(vltCandidates);
}
void vela_texture_copy(void *destination,void *source,bool whole) {
    if (!vltActive() || vltFramesOnly) return;
    id<MTLTexture> t=vltRoot((__bridge id<MTLTexture>)destination);
    int bc=vltBC(t.pixelFormat);
    if (!bc) return;
    id<MTLTexture> src=vltRoot((__bridge id<MTLTexture>)source);
    if (!whole || t.textureType!=MTLTextureType2D || src.textureType!=MTLTextureType2D ||
        bc!=vltBC(src.pixelFormat) || t.mipmapLevelCount<3) {
        vltSet(t,NSNull.null); return;
    }
    vltSet(t,vltGet(src)?:NSNull.null);
}
bool vela_texture_bind(void *renderer,void *texture,size_t slot) {
    if (!vltActive() || slot>=16 || !GET(vltEnabled)) return false;
    __unsafe_unretained id<MTLTexture> tex=(__bridge id<MTLTexture>)texture;
    MTLPixelFormat format=tex.pixelFormat;
    if (!vltBC(format) || tex.textureType!=MTLTextureType2D) return false;
    INC(vltBinds);
    VLTMap *m=vltGet(vltRoot(tex));
    if (!m || (id)m==NSNull.null || m->width!=(int)tex.width || m->height!=(int)tex.height) return false;
    if (GET(m->rejected)) return false;
    INC(vltSlots[slot]);
    SET(m->last,GET(vltFrames)); INC(m->count);
    if (!GET(m->enqueued) && !atomic_exchange(&m->enqueued,true)) {
        dispatch_async(vltWorker,^{[vltPending addObject:m];});
    }
    VLTSurface *surface=m.surface;
    if (!surface) return false;
    id<MTLRenderCommandEncoder> enc=(__bridge id<MTLRenderCommandEncoder>)renderer;
    [enc setFragmentTexture:vltSRGB(format)?surface->srgb:surface->linear atIndex:slot];
    SET(m->lastUsed,GET(vltFrames));
    INC(vltDraws); INC(vltApplied[slot]);
    return true;
}
#import "FrameGeneration.inc"
void vela_present_begin(void) {
    vfgValid=false;
    vltInPresent=true;
    vltFXEncoded=false;
}
void vela_metalfx_encoded(void) {
    if (vltInPresent) vltFXEncoded=true;
}
void vela_present_end(size_t w,size_t h,size_t outW,size_t outH,bool settled,bool presented) {
    vfgValid=vltInPresent && presented && settled;
    bool used=vltInPresent && vltFXEncoded;
    vltInPresent=false;
    vltFXEncoded=false;
    if (!vltActive()) return;
    unsigned route;
    if (!presented) {route=VLTNoPass;INC(vltFailedFrames);}
    else if (used) {route=VLTMetalFX;INC(vltMetalFXFrames);}
    else if (w==outW && h==outH) route=VLTSameSize;
    else if (!settled && w<=outW && h<=outH) {route=VLTTransition;INC(vltTransitionFrames);}
    else {route=VLTFiltered;INC(vltFilteredFrames);}
    SET(vltPicture,vltPictureInfo(w,h,outW,outH,route));
    INC(vltFrames);
    SET(vltEnabled,GET(vltWanted));
}
