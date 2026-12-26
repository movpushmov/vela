// Shape for the small library chart. Keep the existing gap-aware FPS
// denominator, and only compute percentiles from individual frames.
static Dict chartReading(Run *s){
    NSArray *points=windowSamples(s,60);
    if(!points.count)return @{};
    NSMutableDictionary *result=[summary(s,60)mutableCopy];
    NSMutableArray *values=NSMutableArray.new,*peaks=NSMutableArray.new,*frames=NSMutableArray.new;
    int slow=0;
    for(Dict point in points){
        double dt=[point[@"duration"]doubleValue];
        if(dt>0)[values addObject:@([point[@"count"]doubleValue]/dt)];
        if([point[@"peakMS"]doubleValue]>0)[peaks addObject:point[@"peakMS"]];
    }
    double begin=[points.firstObject[@"time"]doubleValue]-[points.firstObject[@"duration"]doubleValue];
    for(Dict packet in s.packets)if([packet[@"time"]doubleValue]>=begin){
        for(NSNumber *n in packet[@"frames"]){[frames addObject:n];if(n.doubleValue>33)slow++;}
    }
    if(frames.count){
        [frames sortUsingSelector:@selector(compare:)];
        result[@"p99"]=frames[(NSUInteger)ceil(.99*frames.count)-1];
        result[@"long"]=@(slow);result[@"measured"]=@(frames.count);
    }
    result[@"samples"]=values;result[@"peaks"]=peaks;
    return result;
}
static Str chartData(Str key){
    Run *s=jobs[key];
    if(s){
        NSMutableDictionary *reading=[chartReading(s)mutableCopy];
        reading[@"live"]=(s.received>0&&NSDate.date.timeIntervalSince1970-s.received<=3.2)?@YES:@NO;
        return encode(reading);
    }
    return @"";
}
