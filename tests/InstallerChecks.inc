// Render real Teyra views and drive the event reducer on the private lab library.
static int installStep=0,fixture=1;
static BOOL checkedExisting,lateFile;
static Str testRunID;
static void nextInstallStep(void);
static void laterInstall(void){dispatch_after(dispatch_time(DISPATCH_TIME_NOW,225*NSEC_PER_MSEC),dispatch_get_main_queue(),^{nextInstallStep();});}
static void nextInstallStep(void){
    if(!ready){laterInstall();return;}
    [page evaluateJavaScript:@"document.body.innerText" completionHandler:^(id value,NSError *err){
        Str body=string(value);
        if(installStep==0&&![body containsString:@"Назначить Vela"]){laterInstall();return;}
        if(installStep==4&&([body containsString:@"Работает мастер Windows"]||[body containsString:@"Подготовка установки"])){laterInstall();return;}
        Str file=join(home(),[NSString stringWithFormat:@"Fixture %d.exe",fixture]);
        Str leaf=[NSString stringWithFormat:@"Тест игры %d %@",fixture,testRunID];
        fprintf(stderr,"Fixture %d step %d\n",fixture,installStep);
        [page takeSnapshotWithConfiguration:nil completionHandler:^(NSImage *image,NSError *error){
            if(image){NSData *d=[[NSBitmapImageRep imageRepWithData:image.TIFFRepresentation] representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
            [d writeToFile:join(home(),[NSString stringWithFormat:@"setup-%d-%d.png",fixture,installStep]) atomically:YES];}
            switch(installStep){
            case 0:emit(@{@"kind":@"close"});emit(@{@"kind":@"installer"});break;
            case 1:
                if(![body containsString:@"Выбрать EXE или MSI"])goto fail;
                emit(@{@"kind":@"chosen",@"v":@"installer",@"paths":@[file]});break;
            case 2:
                if(![body containsString:@"Диалоги macOS"]||![body containsString:@"Куда установить?"]||(fixture==1&&![body containsString:@"Inno Setup"])||(fixture==2&&![body containsString:@"NSIS"]))goto fail;
                if(fixture==2){
                    Str external=join(home(),@"External Test");mkdirp(external);
                    emit(@{@"kind":@"chosen",@"v":@"installFolder",@"paths":@[external]});
                }
                break;
            case 3:
                if(fixture==2&&![body containsString:@"External Test"])goto fail;
                if(fixture==1){
                    Str existing=join(join(home(),@"Games/Vela"),leaf);mkdirp(existing);
                    if(![bytes(@"preserve")writeToFile:join(existing,@"world.sav") options:NSDataWritingWithoutOverwriting error:nil])goto fail;
                }
                emit(@{@"kind":@"setupStart",@"data":@{@"setupName":leaf,@"useWizard":@NO,@"nativePanels":@(fixture!=4)}});break;
            case 4:
                if(fixture==1&&!checkedExisting){
                    if(![body containsString:@"Папка уже содержит файлы"])goto fail;
                    checkedExisting=YES;emit(@{@"kind":@"setupOverwrite"});installStep=3;break;
                }
                if(fixture==1){
                    Str existing=join(join(home(),@"Games/Vela"),leaf);
                    if(![utf(limited(join(existing,@"world.sav"),100))isEqual:@"preserve"])goto fail;
                    fprintf(stderr,"Existing folder warning and save preserved\n");
                }
                if(fixture<3&&(![body containsString:@"Фактическое расположение"]||![body containsString:@"В библиотеке"]||![body containsString:leaf]))goto fail;
                if(fixture==3&&(![body containsString:@"Мастер выбрал другую папку"]||![body containsString:@"Vela Actual"]||![body containsString:(lateFile?@"Найдено EXE · 3":@"Найдено EXE · 2")]||[body containsString:@"unins000.exe"]))goto fail;
                if(fixture==3&&!lateFile){
                    Str extra=join(join(appdir(),@"Bottles/Metal/drive_c/Program Files (x86)/Vela Actual"),[testRunID stringByAppendingString:@".exe"]);
                    if(![FM()copyItemAtPath:file toPath:extra error:nil])goto fail;
                    lateFile=YES;emit(@{@"kind":@"setupAgain"});installStep=3;break;
                }
                if(fixture==3&&lateFile)fprintf(stderr,"Rescan found delayed file\n");
                if(fixture==4){if(![body containsString:@"Мастер вернул ошибку"])goto fail;fprintf(stderr,"Passed installer integration\n");exit(0);}
                emit(@{@"kind":@"close"});emit(@{@"kind":@"installer"});fixture++;installStep=0;break;
            }
            installStep++;laterInstall();return;
            fail:fprintf(stderr,"Unexpected installer screen: %s\n",body.UTF8String);exit(64);
        }];
    }];
}
static void checkInstallUI(void){
    testRunID=[uuid()substringToIndex:5];page=web(NO);laterInstall();
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,90*NSEC_PER_SEC),dispatch_get_main_queue(),^{exit(70);});
}
