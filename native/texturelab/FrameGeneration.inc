// Vela Lab, only on the optional side-by-side mtld3d. A generated frame
// has no guest present, game-side completion signal or frame-latency mark.
#import "Interpolator.inc"

static char vfgKey;
static _Thread_local bool vfgValid;
static bool vfgEnabled(void) {
    static dispatch_once_t once;
    static bool on;
    dispatch_once(&once,^{
        const char *mode=getenv("VELA_TEXTURE_INTERPOLATE");
        on=mode && (!strcmp(mode,"1") || !strcmp(mode,"2")) && vltActive();
    });
    return on;
}

// A display refresh is one unit. Count demand at the game submitter, before
// waiting for Metal drawables. Budget at most one extra position per pair.
// Excess capacity is never banked over a stall or a queue full of real frames.
typedef struct { double ready,credit,blocked,baseline; } VFGClock;
static bool vfgFill(VFGClock *clock,double now,double queued,double hz,bool continuous,unsigned pending) {
    double ready=now-queued;
    double delta=ready-clock->ready;
    clock->ready=ready;
    if (!continuous || !(delta>0 && delta<.050) || !(queued>=0) || !(hz>0)) {
        clock->credit=clock->baseline=0;
        return false;
    }
    // Don't interpret our own drawable wait as demand. An independent
    // producer can overlap the whole wait with rendering, so subtract
    // only the observed increase over recent unblocked submissions.
    if (clock->blocked<=.0001) {
        clock->baseline=clock->baseline>0 ? clock->baseline*.875+delta*.125 : delta;
    } else {
        delta-=fmin(clock->blocked,fmax(0,delta-clock->baseline));
    }
    double slots=delta*hz;
    clock->credit=fmax(-1.0,fmin(1.999,clock->credit+slots-1));
    if (queued*hz>.45) {
        clock->credit=fmin(0,clock->credit);
        return false;
    }
    // Two earlier presentations have not returned yet. We hold one
    // drawable now. Do not spend it on an intermediate and force the
    // current game frame to wait for the next free slot.
    if (pending>=2) {
        clock->credit=fmin(clock->credit,1.0);
        return false;
    }
    if (clock->credit<1.-1e-7) return false;
    clock->credit-=1;
    return true;
}

@interface VFGSession : NSObject {
@public
    VFGInterpolator *engine;
    __weak id<MTLCommandQueue> queue;
    _Atomic bool failed;
    unsigned next, hz;
    VFGClock clock;
    VFGDepth *depth;
    uint64_t last,generation;
}
@end
@implementation VFGSession
@end

// A lease keeps the exact engine alive if a different device takes over
// the layer between nextDrawable and commit. Each queue has one presenter.
@interface VFGLease : NSObject {
@public
    VFGSession *session;
    unsigned index;
    bool pair,adaptive,continuous;
}
@end
@implementation VFGLease
@end

static unsigned vfgFrequency(uint32_t microHz,double minimum) {
    double rate=microHz/1e6;
    if (rate<119.0 || rate>240.5 || !isfinite(minimum) || minimum<0 ||
        minimum>1.005/rate) return 0;
    return (unsigned)round(rate);
}
static bool vfgRecent(uint64_t last,uint64_t now) {
    return last && now>last && now-last<50000000;
}

// Only fixed ×2 needs the two-refresh guest latency mark. In adaptive
// mode the game retains its own vsync policy and can run above half rate.
uint32_t vela_frame_paced_hz(void) {
    return (GET(vfgGeneration)&VFGModeMask)==VFGDoubleMode && GET(vfgStatus)==VFGActive ? GET(vfgRate) : 0;
}

// Called before the presenter's queue lock. All +1 returns are consumed
// by objc2 Retained, including early returns while acquiring a drawable.
void *vela_frame_prepare(const void *draw,const void *cmdQueue,uint32_t microHz,double minimum,
                         double queued,void **lease,bool *pair) {
    *lease=NULL;*pair=false;
    if (!vltActive()) return NULL;
    double hz=microHz/1e6;
    SET(vfgRate,hz>=24.0 && hz<=1000.0?(unsigned)round(hz):0);
    if (!vfgEnabled()) return NULL;
    uint64_t generation=GET(vfgGeneration);
    if ((generation&VFGModeMask)==VFGOriginalMode) {SET(vfgStatus,VFGPaused);return NULL;}
    unsigned rate=vfgFrequency(microHz,minimum);
    if (!rate) {SET(vfgStatus,VFGDisplay);return NULL;}
    id<CAMetalDrawable> drawable=(__bridge id<CAMetalDrawable>)draw;
    CAMetalLayer *layer=drawable.layer;
    id<MTLTexture> texture=drawable.texture;
    id<MTLCommandQueue> q=(__bridge id<MTLCommandQueue>)cmdQueue;
    NSUInteger w=texture.width,h=texture.height;
    if (!layer || layer.maximumDrawableCount<3 || layer.presentsWithTransaction ||
        texture.pixelFormat!=MTLPixelFormatBGRA8Unorm || texture.sampleCount!=1 ||
        texture.device!=q.device || w<64 || h<64 || w>4096 || h>4096 || w*h>4096*2160) {
        SET(vfgStatus,VFGFormat);return NULL;
    }
    VFGSession *s=objc_getAssociatedObject(layer,&vfgKey);
    if (!s || s->queue!=q || s->hz!=rate || (s->engine &&
        (s->engine->frame[0].width!=w || s->engine->frame[0].height!=h))) {
        s=[VFGSession new];s->queue=q;s->hz=rate;s->depth=[VFGDepth new];
        s->engine=[[VFGInterpolator alloc] initWithDevice:q.device width:w height:h];
        if (!s->engine) INC(vfgErrors);
        objc_setAssociatedObject(layer,&vfgKey,s,OBJC_ASSOCIATION_RETAIN);
    }
    if (!s->engine || atomic_load(&s->failed)) {SET(vfgStatus,VFGUnavailable);return NULL;}
    VFGLease *ticket=[VFGLease new];ticket->session=s;ticket->index=s->next;
    uint64_t now=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    ticket->adaptive=(generation&VFGModeMask)==VFGAdaptiveMode;
    if (ticket->adaptive && vfgRecovering(s->depth,now)) {
        // Preserve the lease to track further real-frame losses. Without
        // a history target the presenter draws straight to its drawable.
        s->last=0;s->generation=generation;s->clock=(VFGClock){0};
        *lease=(__bridge_retained void *)ticket;
        SET(vfgStatus,VFGActive);
        return NULL;
    }
    ticket->continuous=generation==s->generation && vfgRecent(s->last,now);
    ticket->pair=ticket->adaptive
        ? vfgFill(&s->clock,now*1e-9,queued,hz,ticket->continuous,GET(s->depth->outstanding))
        : ticket->continuous;
    s->generation=generation;
    *pair=ticket->pair;*lease=(__bridge_retained void *)ticket;
    return (__bridge_retained void *)s->engine->frame[ticket->index];
}

// The real frame reads private history. Keep it alive through the second
// command buffer, including if the game changes size or the layer disappears.
void vela_frame_real(const void *lease,const void *buffer,const void *real,
                     double queued,double drawables,double second,double age) {
    if (!vltActive()) return;
    vfgWait(queued,drawables,second);
    VFGLease *ticket=(__bridge VFGLease *)lease;
    if (real) vfgWatch((__bridge id<CAMetalDrawable>)real,false,age,ticket?ticket->session->depth:nil);
    if (!ticket) return;
    VFGSession *s=ticket->session;
    if (ticket->adaptive) s->clock.blocked=drawables;
    if (!real) {
        s->last=0;
        SET(vfgStatus,VFGTimeout);
        INC(vfgTimeouts);
        return;
    }
    if (ticket->pair) {
        id<MTLCommandBuffer> cb=(__bridge id<MTLCommandBuffer>)buffer;
        [cb addCompletedHandler:^(id<MTLCommandBuffer> done) {
            if (done.status==MTLCommandBufferStatusError) {
                atomic_store(&s->failed,true);INC(vfgErrors);SET(vfgStatus,VFGUnavailable);
            }
        }];
    }
}

// Only the intermediate is scheduled here. A positive interval means
// the presenter must acquire another drawable for the real frame.
double vela_frame_encode(const void *lease,const void *buffer,const void *extra) {
    if (!lease) return 0;
    VFGLease *ticket=(__bridge VFGLease *)lease;
    VFGSession *s=ticket->session;
    id<MTLCommandBuffer> cb=(__bridge id<MTLCommandBuffer>)buffer;
    id<CAMetalDrawable> mid=(__bridge id<CAMetalDrawable>)extra;
    uint64_t now=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    bool expected=ticket->pair;
    bool pair=expected && mid && vfgRecent(s->last,now);
    // mtld3d may use unretained command buffers. Keep all history, fields
    // and pipeline objects alive until GPU completion, including on resize.
    double issued=CACurrentMediaTime();
    [cb addCompletedHandler:^(id<MTLCommandBuffer> done){
        if (done.status==MTLCommandBufferStatusCompleted) vfgGPU(issued,done.GPUStartTime,done.GPUEndTime);
        if (done.status==MTLCommandBufferStatusError) {
            atomic_store(&s->failed,true);INC(vfgErrors);SET(vfgStatus,VFGUnavailable);
        }
    }];
    ticket->pair=pair;
    if (!vfgValid || atomic_load(&s->failed)) {
        s->last=0;SET(vfgStatus,VFGUnavailable);return 0;
    }
    if (![s->engine encode:cb index:ticket->index previous:pair into:mid.texture]) {
        s->last=0;INC(vfgErrors);SET(vfgStatus,VFGUnavailable);return 0;
    }
    s->last=now;s->next=1-ticket->index;
    if (!pair) {
        if (expected) INC(vfgTimeouts);
        SET(vfgStatus,expected?VFGTimeout:(ticket->adaptive && ticket->continuous?VFGActive:VFGPriming));
        return 0;
    }
    // Leave a small scheduling margin before the next display tick. Metal
    // rounds a missed minimum-duration deadline up to a later refresh.
    double interval=0.91/s->hz;
    vfgWatch(mid,true,0,s->depth);
    [cb presentDrawable:mid afterMinimumDuration:interval];
    SET(vfgStatus,VFGActive);
    return interval;
}
