// Count actual Metal presentation times. Submissions, game presentations,
// generated presentations and draws with a zero timestamp are distinct.
#import <os/lock.h>
#import <QuartzCore/QuartzCore.h>

enum { VFGOff, VFGDisplay, VFGFormat, VFGPriming, VFGActive, VFGUnavailable, VFGTimeout };
static _Atomic unsigned vfgStatus, vfgRate, vfgErrors;
enum { VFGHistory=512, VFGBins=257 };
typedef struct {
    double first, last, latencyMS[2], lastShown[VFGHistory];
    uint64_t shown[2], dropped[2], unordered, ticks[VFGBins], late;
    bool generated[VFGHistory];
} VFGCounters;
static os_unfair_lock vfgStatsLock=OS_UNFAIR_LOCK_INIT;
static VFGCounters vfgCounters;

static void vfgRecord(double shown,double issued,bool generated) {
    os_unfair_lock_lock(&vfgStatsLock);
    VFGCounters *s=&vfgCounters;
    if (!(shown>0) || !isfinite(shown)) {
        s->dropped[generated]++;
    } else if (shown<=s->last) {
        s->unordered++;
    } else {
        uint64_t slot=(s->shown[0]+s->shown[1])%VFGHistory;
        s->lastShown[slot]=shown;
        s->generated[slot]=generated;
        s->latencyMS[generated]+=MAX(0,(shown-issued)*1000);
        if (s->last>0) {
            double ms=(shown-s->last)*1000;
            s->ticks[(unsigned)MIN(VFGBins-1,round(ms*4))]++;
            if (ms>33.3333) s->late++;
        } else s->first=shown;
        s->shown[generated]++;
        s->last=shown;
    }
    os_unfair_lock_unlock(&vfgStatsLock);
}

static void vfgWatch(id<MTLDrawable> drawable,bool generated) {
    double start=CACurrentMediaTime();
    [drawable addPresentedHandler:^(id<MTLDrawable> shown) {
        vfgRecord(shown.presentedTime,start,generated);
    }];
}

static NSDictionary *vfgReport(void) {
    os_unfair_lock_lock(&vfgStatsLock);
    VFGCounters s=vfgCounters;
    os_unfair_lock_unlock(&vfgStatsLock);
    uint64_t count=s.shown[0]+s.shown[1];
    unsigned displayed=0,game=0;
    double elapsed=0;
    // Count intervals with their right endpoints. A 2 second window also
    // covers the break in cadence when a previously hidden window returns.
    for (uint64_t n=1;n<MIN(count,VFGHistory);n++) {
        unsigned index=(count-n)%VFGHistory;
        elapsed=s.last-s.lastShown[(count-n-1)%VFGHistory];
        ++displayed;
        if (!s.generated[index]) ++game;
        if (elapsed>=2.0) break;
    }
    NSMutableArray *bins=[NSMutableArray arrayWithCapacity:VFGBins];
    for (unsigned i=0;i<VFGBins;i++) [bins addObject:@(s.ticks[i])];
    NSArray *states=@[@"off",@"display",@"format",@"priming",@"active",@"unavailable",@"timeout"];
    return @{@"state":states[GET(vfgStatus)],@"refresh":@(GET(vfgRate)),@"errors":@(GET(vfgErrors)),
             @"game":@(s.shown[0]),@"generated":@(s.shown[1]),
             @"gameDrops":@(s.dropped[0]),@"generatedDrops":@(s.dropped[1]),
             @"outOfOrder":@(s.unordered),@"late":@(s.late),
             @"gameFPS":@(elapsed>0?round(game/elapsed):0),
             @"displayFPS":@(elapsed>0?round(displayed/elapsed):0),
             @"elapsed":@(s.last-s.first),@"intervalsQuarterMS":bins,
             @"gameWaitMS":@(s.latencyMS[0]),@"generatedWaitMS":@(s.latencyMS[1])};
}
