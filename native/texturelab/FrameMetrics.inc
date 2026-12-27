// Count actual Metal presentation times. Submissions, game presentations,
// generated presentations and draws with a zero timestamp are distinct.
#import <os/lock.h>
#import <QuartzCore/QuartzCore.h>

enum { VFGOff, VFGDisplay, VFGFormat, VFGPriming, VFGActive, VFGUnavailable, VFGTimeout, VFGPaused };
static _Atomic unsigned vfgStatus, vfgRate, vfgErrors, vfgTimeouts;
// The two low bits select the schedule. The full monotonic value invalidates
// history, even when a quick succession of changes returns to the same mode.
enum { VFGDoubleMode=0, VFGOriginalMode=1, VFGAdaptiveMode=2, VFGModeMask=3 };
static _Atomic uint64_t vfgGeneration;
enum { VFGHistory=512, VFGBins=257 };
typedef struct {
    double settleUntil, lastArrival;
    uint64_t recent, visibilityChanges;
    bool occluded;
    double first, last, gameAgeMS, latencyMS[2], lastShown[VFGHistory];
    uint64_t submitted[2], shown[2], dropped[2], duplicate, unordered, ticks[VFGBins], late, missed;
    double queueMS, drawableMS, secondMS, gpuWaitMS, gpuRunMS;
    uint64_t gpuSamples;
    bool generated[VFGHistory];
} VFGCounters;
static os_unfair_lock vfgStatsLock=OS_UNFAIR_LOCK_INIT;
static VFGCounters vfgCounters;

static void vfgSelect(unsigned mode) {
    if (mode>VFGAdaptiveMode || (GET(vfgGeneration)&VFGModeMask)==mode) return;
    os_unfair_lock_lock(&vfgStatsLock);
    uint64_t current=GET(vfgGeneration);
    if ((current&VFGModeMask)==mode) {os_unfair_lock_unlock(&vfgStatsLock);return;}
    uint64_t next=(current&~(uint64_t)VFGModeMask)|mode;
    SET(vfgGeneration,next>current?next:next+4);
    vfgCounters.recent=0;
    // Exclude already queued images from the new rolling HUD. Keep the
    // cumulative presentation counters intact for before/after reports.
    vfgCounters.settleUntil=CACurrentMediaTime()+.12;
    os_unfair_lock_unlock(&vfgStatsLock);
}

// Only explicit previews report AppKit occlusion. A covered window can
// keep rendering while Metal discards every presentation. Do not keep
// showing the last good rate, or join the two sides of such a break.
static void vfgVisibility(bool visible) {
    os_unfair_lock_lock(&vfgStatsLock);
    if (vfgCounters.occluded==visible) {
        vfgCounters.occluded=!visible;
        ++vfgCounters.visibilityChanges;
        vfgCounters.recent=0;
        vfgCounters.settleUntil=CACurrentMediaTime()+.12;
    }
    os_unfair_lock_unlock(&vfgStatsLock);
}

static void vfgRecord(double shown,double issued,bool generated,double packetAge) {
    os_unfair_lock_lock(&vfgStatsLock);
    VFGCounters *s=&vfgCounters;
    if (!(shown>0) || !isfinite(shown)) {
        s->dropped[generated]++;
    } else if (shown==s->last) {
        s->duplicate++;
    } else if (shown<s->last) {
        s->unordered++;
    } else {
        uint64_t slot=(s->shown[0]+s->shown[1])%VFGHistory;
        s->lastShown[slot]=shown;
        s->generated[slot]=generated;
        s->latencyMS[generated]+=MAX(0,(shown-issued)*1000);
        // Registration follows drawable acquisition. Include the time since
        // mtld3d created the present packet to expose queues *before* Metal.
        if (!generated) s->gameAgeMS+=MAX(0,(shown-issued+packetAge)*1000);
        if (s->last>0) {
            double ms=(shown-s->last)*1000;
            s->ticks[(unsigned)MIN(VFGBins-1,round(ms*4))]++;
            // Count cadence gaps even if every submitted drawable completed.
            // This is an estimate against nominal refresh, including long pauses.
            unsigned hz=GET(vfgRate);
            if (hz && ms*hz>=1500.0) s->missed+=(uint64_t)round(ms*hz/1000.0)-1;
            if (ms>33.3333) s->late++;
        } else s->first=shown;
        s->shown[generated]++;
        s->last=shown;
        s->lastArrival=CACurrentMediaTime();
        if (!s->occluded && shown>=s->settleUntil) ++s->recent;
    }
    os_unfair_lock_unlock(&vfgStatsLock);
}

static void vfgWait(double queued,double drawables,double second) {
    os_unfair_lock_lock(&vfgStatsLock);
    vfgCounters.queueMS+=MAX(0,queued)*1000;
    vfgCounters.drawableMS+=MAX(0,drawables)*1000;
    vfgCounters.secondMS+=MAX(0,second)*1000;
    os_unfair_lock_unlock(&vfgStatsLock);
}

// Buffer timing is the presentation pass only, including any spatial scaling.
// On some devices the driver cannot provide a GPU timestamp for every pass.
static void vfgGPU(double issued,double start,double end) {
    if (!(issued>0 && start>=issued && end>=start) || !isfinite(end)) return;
    os_unfair_lock_lock(&vfgStatsLock);
    vfgCounters.gpuWaitMS+=(start-issued)*1000;
    vfgCounters.gpuRunMS+=(end-start)*1000;
    vfgCounters.gpuSamples++;
    os_unfair_lock_unlock(&vfgStatsLock);
}

// Each layer has its own three-drawable pool. A presentation callback can
// arrive on any thread, including after the swapchain changed size. Keep
// just this counter alive, never the session, layer or game textures.
@interface VFGDepth : NSObject {
@public
    _Atomic unsigned outstanding;
    _Atomic uint64_t discardedAt;
}
@end
@implementation VFGDepth
@end
// A zero timestamp means a submitted image did not reach the screen.
// Protect original frames for another 125 ms after the last such loss.
// In particular, a fast immediate-mode producer can outrun a busy compositor.
static bool vfgRecovering(VFGDepth *depth,uint64_t now) {
    uint64_t drop=GET(depth->discardedAt);
    return drop && (now<=drop || now-drop<125000000);
}
static void vfgDelivered(VFGDepth *depth,bool generated,double stamp) {
    if (!depth) return;
    if (!generated && (!(stamp>0) || !isfinite(stamp)))
        SET(depth->discardedAt,clock_gettime_nsec_np(CLOCK_UPTIME_RAW));
    atomic_fetch_sub_explicit(&depth->outstanding,1,memory_order_relaxed);
}
static void vfgWatch(id<MTLDrawable> drawable,bool generated,double packetAge,VFGDepth *depth) {
    if (depth) INC(depth->outstanding);
    os_unfair_lock_lock(&vfgStatsLock);
    vfgCounters.submitted[generated]++;
    os_unfair_lock_unlock(&vfgStatsLock);
    double start=CACurrentMediaTime();
    [drawable addPresentedHandler:^(id<MTLDrawable> shown) {
        double stamp=shown.presentedTime;
        vfgDelivered(depth,generated,stamp);
        vfgRecord(stamp,start,generated,packetAge);
    }];
}

static NSDictionary *vfgReportAt(double now) {
    os_unfair_lock_lock(&vfgStatsLock);
    VFGCounters s=vfgCounters;
    uint64_t generation=GET(vfgGeneration);
    os_unfair_lock_unlock(&vfgStatsLock);
    uint64_t count=s.shown[0]+s.shown[1];
    bool stale=s.occluded || (count && now-s.lastArrival>.5);
    if (stale) s.recent=0;
    unsigned displayed=0,game=0;
    double elapsed=0;
    // Count intervals with their right endpoints. A 2 second window also
    // covers the break in cadence when a previously hidden window returns.
    for (uint64_t n=1;n<MIN(s.recent,VFGHistory);n++) {
        unsigned index=(count-n)%VFGHistory;
        elapsed=s.last-s.lastShown[(count-n-1)%VFGHistory];
        ++displayed;
        if (!s.generated[index]) ++game;
        if (elapsed>=2.0) break;
    }
    NSMutableArray *bins=[NSMutableArray arrayWithCapacity:VFGBins];
    for (unsigned i=0;i<VFGBins;i++) [bins addObject:@(s.ticks[i])];
    NSArray *states=@[@"off",@"display",@"format",@"priming",@"active",@"unavailable",@"timeout",@"paused"];
    return @{@"generation":@(generation),@"adaptive":@((BOOL)((generation&VFGModeMask)==VFGAdaptiveMode)),
             @"gameAgeMS":@(s.gameAgeMS),@"state":states[GET(vfgStatus)],@"refresh":@(GET(vfgRate)),@"errors":@(GET(vfgErrors)),
             @"occluded":@(s.occluded),@"stale":@(stale),@"visibilityChanges":@(s.visibilityChanges),
             @"game":@(s.shown[0]),@"generated":@(s.shown[1]),
             @"submitted":@(s.submitted[0]),@"interpolated":@(s.submitted[1]),
             @"timeouts":@(GET(vfgTimeouts)),@"duplicates":@(s.duplicate),@"missedRefreshes":@(s.missed),
             @"queueMS":@(s.queueMS),@"drawableMS":@(s.drawableMS),@"secondMS":@(s.secondMS),
             @"gpuSamples":@(s.gpuSamples),@"gpuWaitMS":@(s.gpuWaitMS),@"gpuRunMS":@(s.gpuRunMS),
             @"gameDrops":@(s.dropped[0]),@"generatedDrops":@(s.dropped[1]),
             @"outOfOrder":@(s.unordered),@"late":@(s.late),
             @"gameFPS":@(elapsed>0?round(game/elapsed):0),
             @"displayFPS":@(elapsed>0?round(displayed/elapsed):0),
             @"elapsed":@(s.last-s.first),@"intervalsQuarterMS":bins,
             @"gameWaitMS":@(s.latencyMS[0]),@"generatedWaitMS":@(s.latencyMS[1])};
}

static NSDictionary *vfgReport(void) {
    return vfgReportAt(CACurrentMediaTime());
}
