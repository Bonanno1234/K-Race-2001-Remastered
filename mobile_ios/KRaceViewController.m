#import "KRaceViewController.h"
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreGraphics/CoreGraphics.h>
#include "krace_hw.h"

#define BEZEL_W 1280
#define BEZEL_H 720
#define GAME_X 268
#define GAME_Y 88
#define GAME_SCALE 3
#define AUDIO_BUFS 3
#define AUDIO_SAMPLES KRACE_AUDIO_SAMPLES_PER_FRAME
#define AUDIO_BYTES (AUDIO_SAMPLES * 2 * sizeof(int16_t))

typedef struct { int x, y, w, h, id; } BetBox;
static const BetBox kBetBoxes[BET_COUNT] = {
    { 16,  87, 32, 16, BET_1_6 }, { 48,  87, 32, 16, BET_1_5 }, { 80,  87, 32, 16, BET_1_4 }, {112,  87, 32, 16, BET_1_3 }, {144,  87, 32, 16, BET_1_2 },
    { 16, 103, 32, 16, BET_2_6 }, { 48, 103, 32, 16, BET_2_5 }, { 80, 103, 32, 16, BET_2_4 }, {112, 103, 32, 16, BET_2_3 },
    { 16, 119, 32, 16, BET_3_6 }, { 48, 119, 32, 16, BET_3_5 }, { 80, 119, 32, 16, BET_3_4 },
    { 16, 135, 32, 16, BET_4_6 }, { 48, 135, 32, 16, BET_4_5 },
    { 16, 151, 32, 16, BET_5_6 }
};

typedef struct { int x, y, w, h; } UIBox;
static const UIBox kUIBoxes[6] = {
    { 32, 219, 202,  32 }, // START / ODDS
    { 32, 284, 202,  32 }, // COIN IN
    { 32, 349, 202,  32 }, // KEY OUT
    { 32, 414, 202,  32 }, // NEW ODDS
    { 32, 479, 202,  32 }, // SAVE
    { 14, 552, 238, 159 }  // COIN SLOT
};

static bool is_grid_visible(const KRaceHW *hw) {
    if (!hw) return false;
    uint32_t p1 = hw->fb_rgba[87 * KRACE_SCREEN_W + 16];
    uint32_t p2 = hw->fb_rgba[87 * KRACE_SCREEN_W + 48];
    uint32_t p3 = hw->fb_rgba[103 * KRACE_SCREEN_W + 16];
    bool b1 = ((p1 & 0xFF) < 32) && (((p1 >> 8) & 0xFF) < 32) && (((p1 >> 16) & 0xFF) > 200);
    bool b2 = ((p2 & 0xFF) < 32) && (((p2 >> 8) & 0xFF) < 32) && (((p2 >> 16) & 0xFF) > 200);
    bool b3 = ((p3 & 0xFF) < 32) && (((p3 >> 8) & 0xFF) < 32) && (((p3 >> 16) & 0xFF) > 200);
    return (b1 && b2 && b3);
}

#define RING_CAP (AUDIO_SAMPLES * 2 * 8)

@interface KRaceViewController () {
    KRaceHW *_hw;
    CADisplayLink *_displayLink;
    UIImageView *_bezelView;
    UIImageView *_gameView;
    UIView *_highlightView;

    int _betTimers[BET_COUNT];
    int _startTimer;
    int _keyoutTimer;
    int _coinQueue;
    int _coinCooldown;
    int _flashTimer;
    uint32_t _frameCount;
    uint32_t _nvramCrcPrev;
    CGRect _vpRect;

    AudioQueueRef _audioQueue;
    AudioQueueBufferRef _audioBufs[AUDIO_BUFS];
    AudioQueueRef _audioQueue;
    AudioQueueBufferRef _audioBufs[AUDIO_BUFS];
@public
    int16_t _ring[RING_CAP];
    volatile int _ringR;
    volatile int _ringW;
}
    int16_t _ring[RING_CAP];
    volatile int _ringR;
    volatile int _ringW;
}
@end

static void audio_cb(void *userData, AudioQueueRef aq, AudioQueueBufferRef buf) {
    KRaceViewController *vc = (__bridge KRaceViewController *)userData;
    int16_t *dst = (int16_t *)buf->mAudioData;
    int count = AUDIO_SAMPLES * 2;
    int r = vc->_ringR;
    int w = vc->_ringW;
    for (int i = 0; i < count; i++) {
        if (r != w) {
            dst[i] = vc->_ring[r];
            r = (r + 1) % RING_CAP;
        } else {
            dst[i] = 0;
        }
    }
    vc->_ringR = r;
    buf->mAudioDataByteSize = AUDIO_BYTES;
    AudioQueueEnqueueBuffer(aq, buf, 0, NULL);
}

@implementation KRaceViewController

- (BOOL)prefersStatusBarHidden { return YES; }
- (BOOL)prefersHomeIndicatorAutoHidden { return YES; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskLandscape; }

- (NSString *)nvramPath {
    NSArray *paths = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    return [paths.firstObject stringByAppendingPathComponent:@"KRACE.DAT"];
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor = [UIColor blackColor];
    self.view.multipleTouchEnabled = YES;

    _hw = (KRaceHW *)calloc(1, sizeof(KRaceHW));
    NSString *expPath = [[NSBundle mainBundle] pathForResource:@"krace" ofType:@"exp"];
    if (!expPath || !krace_load_exp_file(_hw, expPath.UTF8String)) {
        return;
    }
    NSString *savePath = [self nvramPath];
    if (!krace_load_nvram(_hw, savePath.UTF8String)) {
        NSString *defNv = [[NSBundle mainBundle] pathForResource:@"KRACE" ofType:@"DAT"];
        if (defNv) krace_load_nvram(_hw, defNv.UTF8String);
    }
    krace_reset(_hw);

    /* Skip 3.6s arcade boot delay immediately */
    KRaceInput empty;
    int16_t dummy[AUDIO_SAMPLES * 2];
    memset(&empty, 0, sizeof(empty));
    for (int w = 0; w < 250; w++) {
        krace_run_frame(_hw, &empty, dummy);
    }

    _bezelView = [[UIImageView alloc] init];
    _bezelView.image = [UIImage imageNamed:@"bezel.png"];
    _bezelView.contentMode = UIViewContentModeScaleToFill;
    [self.view addSubview:_bezelView];

    _gameView = [[UIImageView alloc] init];
    _gameView.layer.magnificationFilter = kCAFilterNearest;
    _gameView.layer.minificationFilter = kCAFilterNearest;
    [self.view addSubview:_gameView];

    _highlightView = [[UIView alloc] init];
    _highlightView.backgroundColor = [UIColor colorWithRed:1.0 green:0.88 blue:0.3 alpha:0.38];
    _highlightView.layer.borderColor = [UIColor colorWithRed:1.0 green:0.84 blue:0.0 alpha:1.0].CGColor;
    _highlightView.layer.borderWidth = 2.5;
    _highlightView.hidden = YES;
    _highlightView.userInteractionEnabled = NO;
    [self.view addSubview:_highlightView];

    [self initAudio];

    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(saveNvramNow)
                                                 name:UIApplicationWillResignActiveNotification
                                               object:nil];

    _displayLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(onFrame)];
    _displayLink.preferredFramesPerSecond = 60;
    [_displayLink addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGSize sz = self.view.bounds.size;
    double target = (double)BEZEL_W / (double)BEZEL_H;
    double cur = sz.width / sz.height;
    CGFloat vw, vh;
    if (cur > target) {
        vh = sz.height;
        vw = vh * target;
    } else {
        vw = sz.width;
        vh = vw / target;
    }
    _vpRect = CGRectMake((sz.width - vw) * 0.5, (sz.height - vh) * 0.5, vw, vh);
    _bezelView.frame = _vpRect;

    CGFloat sx = vw / BEZEL_W;
    CGFloat sy = vh / BEZEL_H;
    _gameView.frame = CGRectMake(
        _vpRect.origin.x + GAME_X * sx,
        _vpRect.origin.y + GAME_Y * sy,
        KRACE_SCREEN_W * GAME_SCALE * sx,
        KRACE_SCREEN_H * GAME_SCALE * sy
    );
}

- (void)initAudio {
    AudioStreamBasicDescription fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.mSampleRate = KRACE_AUDIO_RATE;
    fmt.mFormatID = kAudioFormatLinearPCM;
    fmt.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
    fmt.mBytesPerPacket = 4;
    fmt.mFramesPerPacket = 1;
    fmt.mBytesPerFrame = 4;
    fmt.mChannelsPerFrame = 2;
    fmt.mBitsPerChannel = 16;

    if (AudioQueueNewOutput(&fmt, audio_cb, (__bridge void *)self, NULL, NULL, 0, &_audioQueue) == noErr) {
        for (int i = 0; i < AUDIO_BUFS; i++) {
            AudioQueueAllocateBuffer(_audioQueue, AUDIO_BYTES, &_audioBufs[i]);
            memset(_audioBufs[i]->mAudioData, 0, AUDIO_BYTES);
            _audioBufs[i]->mAudioDataByteSize = AUDIO_BYTES;
            AudioQueueEnqueueBuffer(_audioQueue, _audioBufs[i], 0, NULL);
        }
        AudioQueueStart(_audioQueue, NULL);
    }
}

- (void)showHighlightBezelRect:(CGRect)r {
    CGFloat sx = _vpRect.size.width / BEZEL_W;
    CGFloat sy = _vpRect.size.height / BEZEL_H;
    _highlightView.frame = CGRectMake(
        _vpRect.origin.x + r.origin.x * sx,
        _vpRect.origin.y + r.origin.y * sy,
        r.size.width * sx,
        r.size.height * sy
    );
    _highlightView.hidden = NO;
    _flashTimer = 8;
}

- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
    (void)event;
    if (_vpRect.size.width <= 0 || _vpRect.size.height <= 0) return;
    for (UITouch *t in touches) {
        CGPoint pt = [t locationInView:self.view];
        if (!CGRectContainsPoint(_vpRect, pt)) continue;
        int bx = (int)(((pt.x - _vpRect.origin.x) * BEZEL_W) / _vpRect.size.width);
        int by = (int)(((pt.y - _vpRect.origin.y) * BEZEL_H) / _vpRect.size.height);

        BOOL handled = NO;
        for (int i = 0; i < 6; i++) {
            UIBox r = kUIBoxes[i];
            if (bx >= r.x && bx < r.x + r.w && by >= r.y && by < r.y + r.h) {
                [self showHighlightBezelRect:CGRectMake(r.x, r.y, r.w, r.h)];
                if (i == 0 || i == 3) _startTimer = 5;
                else if (i == 1 || i == 5) { if (_coinQueue < 20) _coinQueue++; }
                else if (i == 2) _keyoutTimer = 6;
                else if (i == 4) [self saveNvramNow];
                handled = YES;
                break;
            }
        }
        if (handled) continue;

        if (bx >= GAME_X && bx < GAME_X + KRACE_SCREEN_W * GAME_SCALE &&
            by >= GAME_Y && by < GAME_Y + KRACE_SCREEN_H * GAME_SCALE) {
            int gx = (bx - GAME_X) / GAME_SCALE;
            int gy = (by - GAME_Y) / GAME_SCALE;
            for (int i = 0; i < BET_COUNT; i++) {
                BetBox r = kBetBoxes[i];
                if (gx >= r.x && gx < r.x + r.w && gy >= r.y && gy < r.y + r.h) {
                    _betTimers[r.id] = 5;
                    if (is_grid_visible(_hw)) {
                        [self showHighlightBezelRect:CGRectMake(
                            GAME_X + r.x * GAME_SCALE, GAME_Y + r.y * GAME_SCALE,
                            r.w * GAME_SCALE, r.h * GAME_SCALE)];
                    }
                    break;
                }
            }
        }
    }
}

- (void)onFrame {
    if (!_hw) return;

    KRaceInput inp;
    memset(&inp, 0, sizeof(inp));
    for (int i = 0; i < BET_COUNT; i++) {
        if (_betTimers[i] > 0) { inp.bet[i] = true; _betTimers[i]--; }
    }
    if (_startTimer > 0) { inp.start = true; _startTimer--; }
    if (_keyoutTimer > 0) { inp.key_out = true; _keyoutTimer--; }
    if (_coinCooldown > 0) {
        _coinCooldown--;
    } else if (_coinQueue > 0) {
        inp.coin_in = true;
        _coinQueue--;
        _coinCooldown = 6;
    }

    int16_t pcm[AUDIO_SAMPLES * 2];
    krace_run_frame(_hw, &inp, pcm);

    int w = _ringW;
    for (int i = 0; i < AUDIO_SAMPLES * 2; i++) {
        int next = (w + 1) % RING_CAP;
        if (next != _ringR) {
            _ring[w] = pcm[i];
            w = next;
        }
    }
    _ringW = w;

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        _hw->fb_rgba, KRACE_SCREEN_W, KRACE_SCREEN_H, 8,
        KRACE_SCREEN_W * 4, cs,
        kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big
    );
    if (ctx) {
        CGImageRef img = CGBitmapContextCreateImage(ctx);
        if (img) {
            _gameView.image = [UIImage imageWithCGImage:img];
            CGImageRelease(img);
        }
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(cs);

    if (_flashTimer > 0) {
        _flashTimer--;
        if (_flashTimer == 0) _highlightView.hidden = YES;
    }

    _frameCount++;
    if ((_frameCount % 300) == 0) {
        uint32_t crc = 2166136261u;
        for (int i = 0; i < 0x800; i++) {
            crc ^= _hw->mem1[0x4000 + i];
            crc *= 16777619u;
        }
        if (crc != _nvramCrcPrev) {
            [self saveNvramNow];
            _nvramCrcPrev = crc;
        }
    }
}

- (void)saveNvramNow {
    if (_hw) krace_save_nvram(_hw, [self nvramPath].UTF8String);
}

- (void)dealloc {
    [_displayLink invalidate];
    if (_audioQueue) {
        AudioQueueStop(_audioQueue, true);
        AudioQueueDispose(_audioQueue, true);
    }
    [self saveNvramNow];
    if (_hw) free(_hw);
}

@end
