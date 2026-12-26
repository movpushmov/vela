// Run only inside Vela Lab. A synthetic prefix exercises cancellation,
// changed paths, failed upgrades and atomic swaps without an Intel host.
static NSData *fixtureMachine(uint16_t cpu){
    NSMutableData *data=[NSMutableData dataWithLength:128];
    uint8_t *p=data.mutableBytes;
    p[0]='M';p[1]='Z';p[0x3c]=64;
    memcpy(p+64,"PE\0\0",4);memcpy(p+68,&cpu,2);
    return data;
}
static Str verifyUpgrade(void){
    Str root=join(home(),[@"UpgradeTest-" stringByAppendingString:uuid()]);
    if(![FM() createDirectoryAtPath:root withIntermediateDirectories:NO attributes:nil error:nil])return @"Test folder";
    @try{
        Str path=join(root,@"Test Environment"),reg=join(path,@"system.reg"),user=join(path,@"user.reg");
        Str dll=join(path,@"drive_c/windows/system32/ntdll.dll");
        if(!mkdirp(dll.stringByDeletingLastPathComponent)||!mkdirp(join(path,@"dosdevices"))||
           ![FM() createSymbolicLinkAtPath:join(path,@"dosdevices/c:") withDestinationPath:@"../drive_c" error:nil]||
           ![bytes(@"original") writeToFile:reg atomically:YES]||![bytes(@"user") writeToFile:user atomically:YES]||
           ![fixtureMachine(0x8664) writeToFile:dll atomically:YES])return @"Test setup";
        Dict approval=nil,plan=upgradePlan(path);
        if(!plan||![confirmUpgrade(path,&approval) isEqual:L(@"upgrade.cancel")]||approval||has(plan[@"backup"]))
            return @"Cancel must preserve old environment";
        if(![bytes(@"changed")writeToFile:reg atomically:YES])return @"Change fixture";
        if(![performUpgrade(plan,^BOOL(Str copy){return YES;}) isEqual:L(@"upgrade.changed")])
            return @"Stale approval";
        plan=upgradePlan(path);
        Str reason=performUpgrade(plan,^BOOL(Str copy){
            [bytes(@"failed")writeToFile:join(copy,@"system.reg") atomically:YES];return NO;
        });
        if(![reason isEqual:L(@"upgrade.failed")]||has(plan[@"backup"])||![utf(limited(reg,100))isEqual:@"changed"])
            return @"Failed migration touched the old environment";
        plan=upgradePlan(path);
        if(![performUpgrade(plan,^BOOL(Str copy){return YES;})isEqual:L(@"upgrade.failed")])
            return @"An Intel copy must not pass verification";
        plan=upgradePlan(path);
        reason=performUpgrade(plan,^BOOL(Str copy){
            return [fixtureMachine(0xaa64)writeToFile:join(copy,@"drive_c/windows/system32/ntdll.dll") atomically:YES]
                &&[bytes(@"upgraded")writeToFile:join(copy,@"system.reg") atomically:YES];
        });
        if(reason.length)return reason;
        if(prefixKind(path)!=PrefixNative||prefixKind(plan[@"backup"])!=PrefixIntel||
           ![utf(limited(reg,100))isEqual:@"upgraded"]||![utf(limited(join(plan[@"backup"],@"system.reg"),100))isEqual:@"changed"]||
           ![utf(limited(user,100))isEqual:@"user"]||confirmUpgrade(path,&approval).length||approval)
            return @"Same-path update or backup";
        // A replacement directory at the proposed backup path must never
        // become the active environment or be removed on a failed swap.
        Str moved=join(root,@"Replaced");
        Dict changed=upgradePlan(plan[@"backup"]);
        Str replaced=changed[@"backup"];
        reason=performUpgrade(changed,^BOOL(Str copy){
            return [FM()moveItemAtPath:copy toPath:moved error:nil]&&
                !clonefile(path.fileSystemRepresentation,copy.fileSystemRepresentation,CLONE_NOFOLLOW|CLONE_ACL);
        });
        if(![reason isEqual:L(@"upgrade.changed")]||prefixKind(plan[@"backup"])!=PrefixIntel||
            prefixKind(replaced)!=PrefixNative||prefixKind(moved)!=PrefixIntel)return @"Changed clone";
        if(![performUpgrade(changed,^BOOL(Str copy){return YES;})isEqual:L(@"upgrade.clone")]||
           prefixKind(replaced)!=PrefixNative)return @"Existing backup must not be overwritten";
        // Optional additional fixture for testing Wine boot against a
        // pre-existing disposable Intel prefix. Never use a user's environment.
        Str sample=join(home(),@"IntelSample");
        if([NSProcessInfo.processInfo.arguments containsObject:@"--with-intel-fixture"]){
            Str trial=join(root,@"Trial");
            if(prefixKind(sample)!=PrefixIntel||!internalDrive(sample)||
               clonefile(sample.fileSystemRepresentation,trial.fileSystemRepresentation,CLONE_NOFOLLOW|CLONE_ACL))
                return @"Lab sample";
            Str game=@"drive_c/Fixture/save.bin";
            if(!mkdirp(join(trial,@"drive_c/Fixture"))||![bytes(@"saved")writeToFile:join(trial,game) atomically:YES])
                return @"Test save";
            Dict full=upgradePlan(trial);
            Str outcome=performUpgrade(full,^BOOL(Str copy){return updateClone(copy);});
            if(outcome.length)return outcome;
            if(prefixKind(trial)!=PrefixNative||prefixKind(full[@"backup"])!=PrefixIntel||
               ![utf(limited(join(trial,game),100))isEqual:@"saved"]||
               ![utf(limited(join(full[@"backup"],game),100))isEqual:@"saved"])
                return @"Wineboot or preservation of test save";
            puts("Passed full Intel prefix conversion and verified both copies of the save");
        }
        puts("Passed upgrade consent, stale environment, rollback, swap and backup");
    }@finally{[FM() removeItemAtPath:root error:nil];}
    return @"ok";
}
