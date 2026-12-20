#import <Cocoa/Cocoa.h>
#import <IOKit/hid/IOHIDManager.h>
#import <ServiceManagement/ServiceManagement.h>

typedef unsigned char ByteValue;
typedef struct {
    IOHIDDeviceRef device;
    ByteValue feature, batteryFeature, batteryType;
    int attempts, ready, battery;
    NSMenuItem *line;
} Endpoint;
static Endpoint keyboard = {.battery=-1}, mouse = {.battery=-1};
static NSMenuItem *status,*syncItem,*loginItem,*moveItem,*slots[4],*choices[4][3];
static NSStatusItem *item;
static IOHIDManagerRef manager;
static NSUserDefaults *prefs;
static int channels[]={2,1,1,3}; // Windows keyboard, Windows mouse, Mac keyboard, Mac mouse
static NSString *keys[]={@"PCKeyboard",@"PCMouse",@"MacKeyboard",@"MacMouse"};
static NSString *labels[]={@"Windows keyboard",@"Windows mouse",@"Mac keyboard",@"Mac mouse"};
static int paused, denied;
static id login;

static NSImage *symbol(NSString *name) {
    return [NSImage imageWithSystemSymbolName:name accessibilityDescription:0];
}
static void refresh(void) {
    int ready=keyboard.ready && mouse.ready;
    NSString *title=denied ? @"Check Input Monitoring and reopen" : paused ? @"Automatic sync paused" : ready ?
       [NSString stringWithFormat:@"Ready  ·  Key %d for Windows",channels[0]] : @"Waiting for devices";
    [status setTitle:title];
    [[item button] setToolTip:[NSString stringWithFormat:@"Tandem  ·  %@",title]];
    [[item button] setImage:symbol(paused ? @"pause.circle" : @"link")];
    [syncItem setState:!paused];
    [moveItem setEnabled:mouse.ready];
    [moveItem setTitle:keyboard.ready ? @"Switch to Windows" : @"Send mouse to Windows"];
    for(int i=0;i<4;i++){
        [slots[i] setTitle:[NSString stringWithFormat:@"%@     %d",labels[i],channels[i]]];
        for(int n=0;n<3;n++) [choices[i][n] setState:channels[i]==n+1];
    }
}
static void label(Endpoint *e, NSString *info) {
    NSString *name=e==&keyboard?@"MX Keys S":@"MX Master 3";
    if(e->ready){
        int channel=channels[e==&keyboard?2:3];
        info=[NSString stringWithFormat:@"Ch %d",channel];
        if(e->battery>=0) info=[NSString stringWithFormat:@"%@     %d%%",info,e->battery];
    }
    [e->line setTitle:[NSString stringWithFormat:@"%@     %@",name,info]];
    refresh();
}
static int sendReport(Endpoint *e,ByteValue feature,ByteValue op,ByteValue a,ByteValue b) {
    ByteValue data[20]={0x11,0xff,feature,op,a,b};
    return e->device && IOHIDDeviceSetReport(e->device,1,0x11,data,20)==0;
}
static void probe(Endpoint *e) {
    if (!e->device || e->ready || e->attempts>=5) return;
    e->attempts++;
    if (!sendReport(e,0,0x0a,0x18,0x14)) label(e,@"Cannot query device");
    else if(e->attempts==5) label(e,@"No reply • retry");
}
static void moveDevices(int both) {
    if(!mouse.ready || !mouse.feature || !sendReport(&mouse,mouse.feature,0x1a,channels[1]-1,0)){
        [status setTitle:@"Mouse unavailable • retry"];
        return;
    }
    if(both && keyboard.ready && !sendReport(&keyboard,keyboard.feature,0x1a,channels[0]-1,0)){
        [status setTitle:@"Use the Windows keyboard channel"];
    }
}
static void report(void *ctx, IOReturn error, void *sender, IOHIDReportType type,
                   unsigned int reportID, ByteValue *r, long n) {
    if(error || type!=0 || reportID!=17 || n<5) return;
    Endpoint *e = sender==keyboard.device ? &keyboard : sender==mouse.device ? &mouse : 0;
    if(!e) return;
    if(r[0]==17){r++;n--;}
    if(n<5 || r[0]!=255) return;
    if(!e->ready && r[1]==0 && r[2]==10 && r[3]){
        e->feature=r[3];
        sendReport(e,e->feature,10,0,0);
    } else if(e->feature && r[1]==e->feature && r[2]==10){
        e->ready=r[3]==3 && r[4]==channels[e==&keyboard?2:3]-1;
        label(e,@"Check channel");
        if(e->ready){
            e->batteryType=(e==&keyboard?4:0);
            sendReport(e,0,11,16,e->batteryType);
        }
    } else if(e->ready && !r[1] && r[2]==11 && r[3]){
        e->batteryFeature=r[3];
        sendReport(e,r[3],e->batteryType?27:11,0,0);
    } else if(e->ready && e->batteryFeature && r[1]==e->batteryFeature &&
              (r[2]==0 || r[2]==(e->batteryType?27:11)) && r[3]<=100){
        e->battery=r[3];label(e,@"");
    } else if(e==&keyboard && e->ready && r[1]==e->feature && r[2]==0 &&
              r[3]==channels[2]-1 && r[4]==channels[0]-1){
        e->ready=0;
        if(!paused)moveDevices(0);
        label(e,@"Leaving Mac");
    }
}
static void arrived(void *ctx, IOReturn err, void *sender, IOHIDDeviceRef d) {
    if(err) return;
    int pid=[(NSNumber *)IOHIDDeviceGetProperty(d,(CFStringRef)@"ProductID") intValue];
    Endpoint *e=pid==0xb378 ? &keyboard : pid==0xb023 ? &mouse : 0;
    if(!e || e->device) return;
    e->device=d;
    label(e,@"Checking");
    probe(e);
}
static void removed(void *ctx, IOReturn err, void *sender, IOHIDDeviceRef d) {
    Endpoint *e=d==keyboard.device ? &keyboard : d==mouse.device ? &mouse : 0;
    if(!e) return;
    e->device=0;
    e->feature=e->ready=e->attempts=e->batteryFeature=0;
    e->battery=-1;
    label(e,@"Away");
}
static void start(void) {
    manager=IOHIDManagerCreate(0,0);
    NSArray *matches=@[
      @{@"VendorID":@0x046d,@"ProductID":@0xb378,@"DeviceUsagePage":@0xff43,@"DeviceUsage":@0x0202},
      @{@"VendorID":@0x046d,@"ProductID":@0xb023,@"DeviceUsagePage":@0xff43,@"DeviceUsage":@0x0202}];
    IOHIDManagerSetDeviceMatchingMultiple(manager,(CFArrayRef)matches);
    IOHIDManagerRegisterDeviceMatchingCallback(manager,arrived,0);
    IOHIDManagerRegisterDeviceRemovalCallback(manager,removed,0);
    IOHIDManagerRegisterInputReportCallback(manager,report,0);
    IOHIDManagerScheduleWithRunLoop(manager,CFRunLoopGetCurrent(),kCFRunLoopDefaultMode);
    denied=IOHIDManagerOpen(manager,0)!=0;
    refresh();
}
@interface Controller : NSObject
@end
@implementation Controller
- (void)tick:(id)sender { probe(&keyboard);probe(&mouse); }
- (void)retry:(id)sender {
    keyboard.attempts=mouse.attempts=keyboard.ready=mouse.ready=0;
    label(&keyboard,keyboard.device?@"Checking":@"Away");
    label(&mouse,mouse.device?@"Checking":@"Away");
    [self tick:sender];
}
- (void)manual:(id)sender { moveDevices(1); }
- (void)toggle:(id)sender {paused=!paused;[prefs setBool:paused forKey:@"Paused"];refresh();}
- (void)selectSlot:(NSMenuItem *)sender {
    int tag=(int)[sender tag], i=tag/4, n=tag%4;
    if(i<0||i>3||n<1||n>3)return;
    // Selecting an occupied channel exchanges that device's two assignments.
    if(channels[i^2]==n)channels[i^2]=channels[i];
    channels[i]=n;
    for(int j=0;j<4;j++) [prefs setInteger:channels[j] forKey:keys[j]];
    [self retry:sender];
}
- (void)startup:(id)sender {
    if(@available(macOS 13.0,*)){
        SMAppService *service=login;
        if([service status]==1 || [service status]==2)[service unregisterAndReturnError:0];
        else [service registerAndReturnError:0];
        [loginItem setState:[service status]==1];
        if([service status]==2) [SMAppService openSystemSettingsLoginItems];
    }
}
- (void)about:(id)sender {
    [[NSApplication sharedApplication] activateIgnoringOtherApps:1];
    [[NSApplication sharedApplication] orderFrontStandardAboutPanel:sender];
}
@end
static Controller *controller;
static NSMenuItem *row(NSMenu *menu, NSString *title, NSString *icon, SEL action){
    NSMenuItem *line=[menu addItemWithTitle:title action:action keyEquivalent:@""];
    [line setTarget:controller];
    [line setEnabled:action!=0];
    if(icon)[line setImage:symbol(icon)];
    return line;
}
int main(void) {
    @autoreleasepool {
        NSApplication *app=[NSApplication sharedApplication];
        controller=[Controller new];
        prefs=[NSUserDefaults standardUserDefaults];
        paused=[prefs boolForKey:@"Paused"];
        int v[4],ok=1;
        for(int i=0;i<4;i++){v[i]=(int)[prefs integerForKey:keys[i]];if(v[i]<1||v[i]>3)ok=0;}
        if(ok && v[0]!=v[2] && v[1]!=v[3])for(int i=0;i<4;i++)channels[i]=v[i];
        item=[[[NSStatusBar systemStatusBar] statusItemWithLength:-1.0] retain];
        NSMenu *menu=[[NSMenu alloc] initWithTitle:@"Tandem"];
        [menu setAutoenablesItems:0];
        status=row(menu,@"Tandem",0,0);
        keyboard.line=row(menu,@"MX Keys S     Away",@"keyboard",0);
        mouse.line=row(menu,@"MX Master 3     Away",@"computermouse",0);
        [menu addItem:[NSMenuItem separatorItem]];
        moveItem=row(menu,@"Switch to Windows",@"arrow.right",@selector(manual:));
        syncItem=row(menu,@"Automatic Sync",0,@selector(toggle:));
        NSMenuItem *mapping=row(menu,@"Device Channels",@"slider.horizontal.3",0);
        [mapping setEnabled:1];
        NSMenu *sub=[[NSMenu alloc] initWithTitle:@"Device Channels"];
        [sub setAutoenablesItems:0];[mapping setSubmenu:sub];
        for(int i=0;i<4;i++){
            if(i==2)[sub addItem:[NSMenuItem separatorItem]];
            slots[i]=row(sub,labels[i],0,0);
            [slots[i] setEnabled:1];
            NSMenu *choicesMenu=[[NSMenu alloc] initWithTitle:labels[i]];
            [slots[i] setSubmenu:choicesMenu];
            for(int n=1;n<=3;n++){
                choices[i][n-1]=row(choicesMenu,[NSString stringWithFormat:@"Channel %d",n],0,@selector(selectSlot:));
                [choices[i][n-1] setTag:i*4+n];
            }
            [choicesMenu release];
        }
        [sub release];
        if(@available(macOS 13.0,*)){
            login=[[SMAppService mainAppService] retain];
            loginItem=row(menu,@"Open at Login",0,@selector(startup:));
            [loginItem setState:[(SMAppService*)login status]==1];
        }
        row(menu,@"Retry Device Checks",0,@selector(retry:));
        [menu addItem:[NSMenuItem separatorItem]];
        row(menu,@"About Tandem",0,@selector(about:));
        [[menu addItemWithTitle:@"Quit Tandem" action:@selector(terminate:) keyEquivalent:@"q"] setTarget:app];
        [item setMenu:menu];
        start();
        [NSTimer scheduledTimerWithTimeInterval:2 target:controller selector:@selector(tick:) userInfo:0 repeats:1];
        [app run];
    }
    return 0;
}
