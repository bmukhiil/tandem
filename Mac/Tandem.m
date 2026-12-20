#import <Cocoa/Cocoa.h>
#import <IOKit/hid/IOHIDManager.h>

// Each slot belongs to the matched Logitech vendor collection, never a general key logger.
typedef unsigned char ByteValue;
typedef struct {
    IOHIDDeviceRef device;
    ByteValue feature, channel;
    int attempts, ready;
    NSMenuItem *line;
} Endpoint;
static Endpoint keyboard = {.channel=1}, mouse = {.channel=3};
static NSMenuItem *status;
static NSStatusItem *item;
static IOHIDManagerRef manager;

static void refresh(void) {
    [item setTitle:(keyboard.ready && mouse.ready) ? @"Tandem ✓" : @"Tandem"];
}
static void label(Endpoint *e, NSString *text) {
    NSString *name = e == &keyboard ? @"MX Keys S" : @"MX Master 3";
    [e->line setTitle:[NSString stringWithFormat:@"%@   ·   %@",name,text]];
    refresh();
}
static int sendReport(Endpoint *e, ByteValue feature, ByteValue op, ByteValue a, ByteValue b) {
    ByteValue data[20]={0x11,0xff,feature,op,a,b};
    return IOHIDDeviceSetReport(e->device,1,0x11,data,20)==0;
}
static void probe(Endpoint *e) {
    if (!e->device || e->ready || e->attempts>=5) return;
    e->attempts++;
    if (!sendReport(e,0,0x0a,0x18,0x14)) label(e,@"Cannot query device");
    else if(e->attempts==5) label(e,@"No reply • retry");
}
static void sendMouse(void) {
    if(!mouse.ready || !mouse.device || !mouse.feature) {
        [status setTitle:@"Mouse unavailable on channel 3"];
        return;
    }
    // CHANGE_HOST function 1. Its host index is zero-based.
    [status setTitle:sendReport(&mouse,mouse.feature,0x1a,0,0)
      ? @"Requested Windows • mouse 1" : @"Mouse request failed"];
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
        e->ready=r[3]==3 && r[4]==e->channel-1;
        label(e,e->ready ? (e==&keyboard ? @"Channel 1" : @"Channel 3") : @"Check channel");
        if(keyboard.ready && mouse.ready) [status setTitle:@"Press Easy-Switch 2 for Windows"];
    } else if(e==&keyboard && e->ready && r[1]==e->feature && r[2]==0 && r[3]==0 && r[4]==1){
        e->ready=0;
        label(e,@"Leaving Mac");
        sendMouse();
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
    e->feature=e->ready=e->attempts=0;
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
    if(IOHIDManagerOpen(manager,0)) [status setTitle:@"Check Input Monitoring and reopen"];
}
@interface Controller : NSObject
@end
@implementation Controller
- (void)tick:(id)sender { probe(&keyboard);probe(&mouse); }
- (void)retry:(id)sender {
    keyboard.attempts=mouse.attempts=0;
    [self tick:sender];
}
- (void)manual:(id)sender { sendMouse(); }
@end
int main(void) {
    @autoreleasepool {
        NSApplication *app=[NSApplication sharedApplication];
        Controller *controller=[Controller new];
        item=[[[NSStatusBar systemStatusBar] statusItemWithLength:-1.0] retain];
        NSMenu *menu=[[NSMenu alloc] initWithTitle:@"Tandem"];
        status=[menu addItemWithTitle:@"Waiting for Mac channels 1 and 3" action:0 keyEquivalent:@""];
        keyboard.line=[menu addItemWithTitle:@"MX Keys S   ·   Away" action:0 keyEquivalent:@""];
        mouse.line=[menu addItemWithTitle:@"MX Master 3   ·   Away" action:0 keyEquivalent:@""];
        [menu addItem:[NSMenuItem separatorItem]];
        [[menu addItemWithTitle:@"Retry device checks" action:@selector(retry:) keyEquivalent:@""] setTarget:controller];
        [[menu addItemWithTitle:@"Send mouse to Windows" action:@selector(manual:) keyEquivalent:@""] setTarget:controller];
        [[menu addItemWithTitle:@"Quit Tandem" action:@selector(terminate:) keyEquivalent:@"q"] setTarget:app];
        [item setMenu:menu];
        refresh();
        start();
        [NSTimer scheduledTimerWithTimeInterval:2 target:controller selector:@selector(tick:) userInfo:0 repeats:1];
        [app run];
    }
    return 0;
}
