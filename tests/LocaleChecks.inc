// Exercise actual WebKit controls with a private language preference and library.
static void localeStep(int index){
    NSArray *steps=@[
        @"ok(document.documentElement.lang===start);ok(find('[data-act=claim]').textContent===(start==='ru'?'Назначить Vela':'Set Vela as default'));click('.modal .close')",
        @"ok(find('.tile b').textContent===name);ok(find('[data-act=preferences]').offsetWidth>0);click('[data-act=preferences]')",
        (@"const box=find('select[name=language]');ok(box.value===initial);"
         "ok(box.options[1].text==='English'&&box.options[2].text==='Русский');"
         "ok(box.options[0].text.includes(system==='ru'?'Русский':'English'));"
         "ok(find('article.updates b').textContent.startsWith('Vela '));ok(find('[name=autoUpdates]').checked);"
         "ok(find('[data-act=checkUpdates]').textContent===(start==='ru'?'Проверить обновления…':'Check for Updates…'));"
         "find('[name=autoUpdates]').click();click('[data-act=checkUpdates]');box.value=mode;click('[data-act=applyLanguage]')"),
        (@"ok(!find('.modal')&&document.documentElement.lang===target);"
         "ok(find('.play').textContent===(ru?'Играть':'Play'));ok(find('.tile b').textContent===name);"
         "ok(find('#find').placeholder===(ru?'Поиск игр':'Search games'));"
         "ok(find('.source').textContent===(ru?'Другой источник':'Other source'));"
         "ok(find('.actions').scrollWidth<=find('.actions').clientWidth);click('#filterMenu');"
         "ok(find('#menu').innerText.includes(ru?'По названию':'By name'));closeMenu();click('.controls [data-act=settings]')"),
        (@"ok(find('[name=name]').value===name);ok(find('[name=engine]').value==='По профилю');"
         "ok(find('[name=engine] option').textContent===(ru?'По профилю':'Use profile'));"
         "ok(find('[name=fps] option').textContent===(ru?'Без лимита':'Unlimited'));"
         "ok(find('[name=sourceLabel]').value==='Другой источник');"
         "ok(find('.preferenceTabs').scrollWidth<=find('.preferenceTabs').clientWidth);click('.modal .close')"),
        @"click('[data-act=art]')",
        @"ok(find('[name=slot]').value==='Обложка');ok(find('[name=slot] option').textContent===(ru?'Обложка':'Cover'));click('.modal .close')",
        @"click('[data-act=installer]')",
        @"ok(find('.modal h2').textContent===(ru?'Установка программ':'Install programs'));click('.modal .close')",
        @"click('[data-act=performance]')",
        @"chart(JSON.stringify({fps:'59.9',samples:[55,60]}));ok(find('.plotHead').innerText.includes(ru?'59,9':'59.9'));click('.modal .close')",
        @"click('[data-act=overlay]')",
        @"ok(find('[name=corner] option').textContent===(ru?'Слева сверху':'Top left'));click('.modal .close')",
        @"click('[data-act=stores]')",
        @"ok(find('.modal h2').textContent===(ru?'Магазины Windows':'Windows stores'));click('.modal .close')",
        @"ok(find('[data-act=hudRecord]').textContent===(ru?'Записать отчёт':'Record report'))"
    ];
    if(!ready||(index==15&&!overlayReady)){
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,100*NSEC_PER_MSEC),dispatch_get_main_queue(),^{localeStep(index);});
        return;
    }
    Dict env=NSProcessInfo.processInfo.environment;
    if(index>=steps.count){
        if(![languageMode() isEqual:env[@"TEST_MODE"]]||![languageData()[@"lang"] isEqual:env[@"TEST_TARGET"]])exit(67);
        if(automaticChecks()||manualChecks!=1)exit(71);
        NSMenu *appMenu=NSApp.mainMenu.itemArray.firstObject.submenu;
        if(![[appMenu itemWithTitle:L(@"updates.check")].representedObject isEqual:@"checkUpdates"])exit(72);
        NSMenuItem *item=[appMenu itemWithTitle:L(@"app.menu")];
        if(![item.keyEquivalent isEqual:@","]||![item.representedObject isEqual:@"preferences"])exit(68);
        testTracePipeline();
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,500*NSEC_PER_MSEC),dispatch_get_main_queue(),^{exit(0);});
        return;
    }
    WKWebView *view=index==15?overlayPage:page;
    Str js=[NSString stringWithFormat:@"const ok=v=>{if(!v)throw Error('UI check %d')},click=s=>find(s).click(),ru=target==='ru';%@;return true",index,steps[index]];
    [view callAsyncJavaScript:js arguments:@{@"name":@"Играть & Save", @"system":env[@"TEST_SYSTEM"],
          @"start":env[@"TEST_START"],@"initial":env[@"TEST_INITIAL"],@"mode":env[@"TEST_MODE"],@"target":env[@"TEST_TARGET"]}
          inFrame:nil inContentWorld:WKContentWorld.pageWorld completionHandler:^(id result,NSError *error){
        if(error||![result boolValue]){
            fprintf(stderr,"Language check %d: %s\n",index,error.description.UTF8String);exit(66);
        }
        if(index==14){
            overlayPage=web(YES);overlayVisible=YES;
            emit(@{@"kind":@"hudOpen",@"v":@"frames",@"shortcut":@"⌃⇧V"});
        }
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,140*NSEC_PER_MSEC),dispatch_get_main_queue(),^{localeStep(index+1);});
    }];
}
