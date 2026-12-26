static void testTracePipeline(void){
    Run *s=Run.new;s.spec=@{@"game":@"Test </script>",@"backend":@"DXMT"};s.key=@"test-trace";
    s.trace=NSTask.new;s.samples=NSMutableArray.array;s.packets=NSMutableArray.array;
    NSTimeInterval now=NSDate.date.timeIntervalSince1970;
    int fds[2]; if(pipe(fds))exit(60);
    for(int i=0;i<3;i++){
        Dict layer=@{@"Configuration":@{@"Width (pixels)":@2560,@"Height (pixels)":@1440},
          @"Performance Stats":@{@"Duration MCT Seconds":@1,@"End MCT Seconds":@(i?104:101),
          @"Frame-On-Glass Interval Stats":@{@"Average (ms)":@8.3,@"Max (ms)":@34},
          @"Presented Frame Stats":@{@"Frame Count":@120,@"On-GPU Walltime Stats":@{@"Average (ms)":@6.5}}}};
        Dict packet=@{@"PID":@23456,@"Layers":@[@{@"Name":@"layer } { \" test",@"Performance Stats":@{@"Presented Frame Stats":@{@"Frame Count":@1}}},layer],@"Timestamp":@(i?now:now-3)};
        NSData *data=bytes(encode(packet));
        if(write(fds[1],data.bytes,data.length)!=data.length)exit(61);
    }
    close(fds[1]);
    trace(s,23456,s.trace,fds[0]);
    dispatch_async(dispatch_get_main_queue(),^{
        Dict out=summary(s,60);
        if(s.samples.count!=2||[out[@"count"]intValue]!=240||[out[@"fps"]doubleValue]!=60||[out[@"gpuMS"]doubleValue]!=6.5||[out[@"peakMS"]intValue]!=34)exit(62);
        saveReport(s,NO);
        printf("Passed trace stream, duplicate and 2-second gap\n");
    });
}
