// These actions run only in the private library created by tools/lab.sh.
// Exercise the visible buttons and actual WebKit event bridge.
static void libraryCheck(int n){
    NSArray *steps=@[
        (@"ok(find('aside').offsetWidth===261 && find('.play').textContent==='Играть');"
        "ok(find('.play').dataset.act==='play' && find('.play').dataset.v===find('.tile.chosen').dataset.v);"
        "ok(find('.hero').offsetHeight===innerHeight);clean();click('.controls [data-act=settings]')"),
        (@"ok(find('.modal h2').textContent==='Расширенные настройки');"
        "ok(find('#advanced').hidden&&find('[name=automatic]').checked);click('[name=automatic]');"
        "ok(!find('#advanced').hidden);find('[name=fps]').value='120';find('[name=cpuLimit]').value='5';find('[name=engine]').value='Mach9 • Metal';"
        "find('[name=engine]').dispatchEvent(new Event('change'));ok(find('[name=renderer]').disabled);"
        "click('[data-page=details]');ok(!find('#options-details').hidden && find('#options-details').innerText.includes('DirectX 11'));"
        "click('[data-page=launch]');ok(find('[name=fps]').value==='120');click('[data-act=save]')"),
        @"clean();click('.controls [data-act=settings]')",
        (@"ok(!find('#advanced').hidden && find('[name=fps]').value==='120'&&find('[name=cpuLimit]').value==='5'&&find('[name=engine]').value==='Mach9 • Metal');"
        "click('[data-page=details]');ok(find('#options-details').innerText.includes('120'));click('[data-page=launch]');"
        "click('[name=measure]');click('[name=automatic]');click('[data-act=save]')"),
        @"clean();click('.controls [data-act=settings]')",
        (@"ok(!find('[name=measure]').checked&&find('[name=automatic]').checked);"
        "click('[data-page=details]');ok(find('#options-details').innerText.includes('Без лимита'));"
        "click('[data-page=launch]');click('[name=automatic]');ok(find('[name=fps]').value==='120');click('[data-act=save]')"),
        @"clean();click('[data-act=more]');menuClick('Расширенные настройки…')",
        (@"click('[data-page=wine]');ok(!find('#options-wine').hidden && find('#options-wine').innerText.includes('DXVK, WineD3D'));"
        "ok(!find('[data-act=save]').getClientRects().length);click('[data-act=autoAll]')"),
        @"click('[data-act=applyAuto]')",
        @"ok(!find('.modal'));clean();click('[data-act=favourite]')",
        (@"ok(find('.tile').dataset.fav==='1');click('#starred');ok($('total').textContent==='1');"
        "click('[data-filter=Steam]');ok($('total').textContent==='0');click('#filterMenu');"
        "menuClick('Сбросить фильтры');ok($('total').textContent==='1');click('[data-act=favourite]')"),
        @"ok(find('.tile').dataset.fav==='0');clean();click('.controls [data-act=performance]')",
        (@"ok(find('.performance') && find('.modal'));"
        "draw('chart',JSON.stringify({live:true,fps:'59.9',samples:[55,61,64],peaks:[33,25,50],p99:49,measured:180,long:2}));"
        "ok(find('.plotHead').innerText.includes('59,9')&&find('.trend svg'));click('[data-ui=units]');"
        "ok(find('.plotHead').innerText.includes('49,0')&&find('.legend').innerText.includes('2 из 180'));"
        "click('[data-ui=units]');ok(find('.plotHead').innerText.includes('59,9'));click('.modal .close')"),
        @"clean();click('.controls [data-act=settings]')",
        @"ok(find('[name=automatic]').checked);click('[data-act=reset]')",
        (@"clean();ok(find('main').scrollHeight<=find('main').clientHeight+1);"
        "ok(find('.actions').scrollWidth<=find('.actions').clientWidth && find('.actions').getBoundingClientRect().bottom<=innerHeight);"
        "ok(find('.filters').scrollWidth<=find('.filters').clientWidth);click('.controls [data-act=settings]')"),
        @"ok(find('[name=automatic]').checked&&find('[name=measure]').checked);click('.modal .close')",
        @"clean();click('.tile')",
        @"clean();ok(find('.tile.chosen').dataset.v===find('.play').dataset.v)",
        @"click('[data-act=more]');menuClick('Дополнительные программы…')",
        @"ok(!find('#options-companions').hidden&&find('.companionEmpty'));click('[data-page=details]');find('[name=name]').value='Vela before cancel';click('[data-page=companions]')",
        @"ok(find('.companion')&&!find('[data-act=companionRun]')&&find('[data-param=when]').value==='manual');find('[data-param=when]').value='auto';find('[data-param=when]').onchange()",
        @"ok(find('[data-param=when]').value==='auto'&&find('[name=name]').value==='Vela before cancel');click('.modal .close')",
        @"clean();ok(!find('.controls [data-act=companions]')&&!find('[data-act=modes]'));click('.controls [data-act=settings]')",
        @"ok(find('[name=name]').value==='Vela Frames');click('[data-page=companions]')",
        (@"ok(document.querySelectorAll('.companion').length===1);const kind=find('[data-param=when]');kind.value='mode';kind.onchange();"
         "ok(!find('[data-group]').hidden);find('[data-param=mode]').value='Практика & тест';"
         "find('[data-param=arguments]').value='--small';find('[data-param=delay]').value='7';click('[data-act=save]')"),
        @"clean();ok(find('.actions').scrollWidth<=find('.actions').clientWidth);click('[data-act=modes]')",
        @"ok(find('.launchChoice').dataset.v==='Практика & тест'&&find('.launchChoice').innerText.includes('VelaRun.exe'));click('.modal .close')",
        @"clean();click('.controls [data-act=companions]')",
        (@"ok(find('[data-param=when]').value==='mode'&&!find('[data-act=reset]').getClientRects().length);"
         "ok(find('[data-param=delay]').value==='7'&&find('[data-param=arguments]').value==='--small');"
         "ok(find('.companion').scrollWidth<=find('.companion').clientWidth);click('[data-act=companionRemove]')"),
        @"ok(find('.companionEmpty'));click('[data-act=save]')",
        @"clean();ok(!find('.controls [data-act=companions]')&&!find('[data-act=modes]'))"
    ];
    if(n>=steps.count){puts("Passed simplified library, advanced settings, FPS and frame time, minimum window");exit(0);}
    Str js=[NSString stringWithFormat:@"(()=>{const ok=v=>{if(!v)throw Error('step %d')},click=s=>find(s).click(),"
            "menuClick=text=>Array.from(document.querySelectorAll('#menu button')).find(x=>x.textContent===text).click(),"
            "clean=()=>{ok(!find('.modal,.engine,.mode,.params,.info,.kicker,.goal,.bottleLink,.target,.performance'));"
            "ok(!/Гц|DirectX|Мультиплеер|Кампания|Mach9|Wine|Профиль запуска|Лимит FPS|Разрешение|Цель 144|2К · 144/.test($('main').innerText))};%@;return true})()",n,steps[n]];
    [page evaluateJavaScript:js completionHandler:^(id value,NSError *err){
        if(err||![value boolValue]){fprintf(stderr,"Library check %d failed: %s\n",n,err.description.UTF8String);exit(38);}
        if(n==14)[page setFrameSize:NSMakeSize(995,705)];
        if(n==20||n==24){
            Str path=join(res(),@"VelaRun.exe");
            emit(@{@"kind":@"chosen",@"v":@"companionPicker",@"owner":@"frames",@"paths":@[path,path,join(home(),@"Vela Frames.exe")]});
        }
        if(n==28)[page takeSnapshotWithConfiguration:nil completionHandler:^(NSImage *snap,NSError *error){
            if(snap)[[[NSBitmapImageRep imageRepWithData:snap.TIFFRepresentation] representationUsingType:NSBitmapImageFileTypePNG properties:@{}]writeToFile:join(home(),@"companions.png") atomically:YES];
        }];
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,180*NSEC_PER_MSEC),dispatch_get_main_queue(),^{libraryCheck(n+1);});
    }];
}
