#include "iosQrScanner.h"

#include <QImage>
#include <QPainter>
#include <QSvgRenderer>

#import <AVFoundation/AVFoundation.h>
#import <UIKit/UIKit.h>

namespace
{
    constexpr CGFloat kNavigationBarHeight = 56.0;
    constexpr CGFloat kNavigationBarSideInset = 4.0;
    constexpr CGFloat kActionButtonSize = 48.0;
    constexpr CGFloat kActionButtonRadius = 12.0;
    constexpr CGFloat kIconSize = 24.0;
    constexpr CGFloat kTitleFontSize = 18.0;
    constexpr CGFloat kHintFontSize = 16.0;
    constexpr CGFloat kHintLineHeight = 24.0;
    constexpr CGFloat kHintLetterSpacing = -0.4;
    constexpr CGFloat kContentInset = 16.0;
    constexpr CGFloat kFrameMaxSide = 290.0;
    constexpr CGFloat kFrameMargin = 50.0;
    constexpr CGFloat kFrameRadius = 14.0;
    constexpr CGFloat kFrameLineWidth = 4.0;
    constexpr CGFloat kFrameArmRatio = 79.5 / 290.0;
    constexpr CGFloat kPanelTopPadding = 16.0;
    constexpr CGFloat kHintToTorchSpacing = 26.0;
    constexpr CGFloat kHintToProgressSpacing = 16.0;
    constexpr CGFloat kProgressBarHeight = 4.0;

    NSString *const kFontFamily = @"PT Root UI VF";

    UIColor *colorFromRgb(uint32_t rgb, CGFloat alpha = 1.0)
    {
        return [UIColor colorWithRed:((rgb >> 16) & 0xFF) / 255.0
                               green:((rgb >> 8) & 0xFF) / 255.0
                                blue:(rgb & 0xFF) / 255.0
                               alpha:alpha];
    }

    UIColor *overlayColor()
    {
        return colorFromRgb(0x09090B, 0.5);
    }

    UIColor *textSecondaryColor()
    {
        return colorFromRgb(0xE4E4E7);
    }

    UIColor *hintColor()
    {
        return colorFromRgb(0xD4D4D8);
    }

    UIColor *actionColor()
    {
        return colorFromRgb(0xE4E4E7);
    }

    UIColor *textInvertedColor()
    {
        return colorFromRgb(0x09090B);
    }

    UIColor *progressTrackColor()
    {
        return colorFromRgb(0x3F3F46);
    }

    UIColor *progressColor()
    {
        return colorFromRgb(0xFDBA74);
    }

    UIFont *appFont(CGFloat size, UIFontWeight weight)
    {
        NSDictionary *traits = @{UIFontWeightTrait : @(weight)};
        UIFontDescriptor *descriptor = [UIFontDescriptor fontDescriptorWithFontAttributes:@ {
            UIFontDescriptorFamilyAttribute : kFontFamily,
            UIFontDescriptorTraitsAttribute : traits
        }];
        UIFont *font = [UIFont fontWithDescriptor:descriptor size:size];
        return [font.familyName isEqualToString:kFontFamily] ? font : [UIFont systemFontOfSize:size weight:weight];
    }

    UIImage *templateIcon(const QString &resource)
    {
        const CGFloat scale = UIScreen.mainScreen.scale;
        const int side = qRound(kIconSize * scale);
        QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        QSvgRenderer(resource).render(&painter);
        painter.end();

        CGImageRef cgImage = image.toCGImage();
        UIImage *icon = [UIImage imageWithCGImage:cgImage scale:scale orientation:UIImageOrientationUp];
        CGImageRelease(cgImage);
        return [icon imageWithRenderingMode:UIImageRenderingModeAlwaysTemplate];
    }

    UIBezierPath *frameCornersPath(CGRect frame)
    {
        const CGFloat r = kFrameRadius;
        const CGFloat arm = CGRectGetWidth(frame) * kFrameArmRatio;
        const CGFloat minX = CGRectGetMinX(frame);
        const CGFloat minY = CGRectGetMinY(frame);
        const CGFloat maxX = CGRectGetMaxX(frame);
        const CGFloat maxY = CGRectGetMaxY(frame);

        UIBezierPath *path = [UIBezierPath bezierPath];

        [path moveToPoint:CGPointMake(minX, minY + arm)];
        [path addArcWithCenter:CGPointMake(minX + r, minY + r)
                        radius:r
                    startAngle:M_PI
                      endAngle:3 * M_PI_2
                     clockwise:YES];
        [path addLineToPoint:CGPointMake(minX + arm, minY)];

        [path moveToPoint:CGPointMake(maxX - arm, minY)];
        [path addArcWithCenter:CGPointMake(maxX - r, minY + r) radius:r startAngle:3 * M_PI_2 endAngle:0 clockwise:YES];
        [path addLineToPoint:CGPointMake(maxX, minY + arm)];

        [path moveToPoint:CGPointMake(maxX, maxY - arm)];
        [path addArcWithCenter:CGPointMake(maxX - r, maxY - r) radius:r startAngle:0 endAngle:M_PI_2 clockwise:YES];
        [path addLineToPoint:CGPointMake(maxX - arm, maxY)];

        [path moveToPoint:CGPointMake(minX + arm, maxY)];
        [path addArcWithCenter:CGPointMake(minX + r, maxY - r) radius:r startAngle:M_PI_2 endAngle:M_PI clockwise:YES];
        [path addLineToPoint:CGPointMake(minX, maxY - arm)];

        return path;
    }

    UIWindowScene *activeWindowScene()
    {
        for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
            if (scene.activationState == UISceneActivationStateForegroundActive &&
                [scene isKindOfClass:UIWindowScene.class]) {
                return (UIWindowScene *)scene;
            }
        }
        return nil;
    }
}

@interface AmneziaQrScannerViewController : UIViewController <AVCaptureMetadataOutputObjectsDelegate>
@property (nonatomic, copy) NSString *titleText;
@property (nonatomic, copy) NSString *hintText;
@property (nonatomic, copy) NSString *progressText;
@property (nonatomic, copy) BOOL (^onCode)(NSString *code);
@property (nonatomic, copy) void (^onBack)(void);
- (void)setProgressText:(NSString *)progressText value:(float)value;
- (void)stopCapture;
@end

@implementation AmneziaQrScannerViewController {
    dispatch_queue_t _sessionQueue;
    AVCaptureSession *_session;
    AVCaptureMetadataOutput *_metadataOutput;
    AVCaptureDevice *_device;
    AVCaptureVideoPreviewLayer *_previewLayer;
    UIView *_overlayView;
    CAShapeLayer *_overlayMask;
    CAShapeLayer *_frameLayer;
    UIButton *_backButton;
    UILabel *_titleLabel;
    UILabel *_hintLabel;
    UIProgressView *_progressView;
    UIButton *_torchButton;
    CGRect _scanRect;
    BOOL _isTorchEnabled;
    BOOL _isFinished;
}

- (UIStatusBarStyle)preferredStatusBarStyle
{
    return UIStatusBarStyleLightContent;
}

- (void)viewDidLoad
{
    [super viewDidLoad];
    self.view.backgroundColor = UIColor.blackColor;
    _sessionQueue = dispatch_queue_create("org.amnezia.vpn.qrscanner", DISPATCH_QUEUE_SERIAL);

    _previewLayer = [AVCaptureVideoPreviewLayer layer];
    _previewLayer.videoGravity = AVLayerVideoGravityResizeAspectFill;
    [self.view.layer addSublayer:_previewLayer];

    _overlayView = [[UIView alloc] init];
    _overlayView.backgroundColor = overlayColor();
    _overlayView.userInteractionEnabled = NO;
    _overlayMask = [CAShapeLayer layer];
    _overlayMask.fillRule = kCAFillRuleEvenOdd;
    _overlayView.layer.mask = _overlayMask;
    [self.view addSubview:_overlayView];

    _frameLayer = [CAShapeLayer layer];
    _frameLayer.fillColor = nil;
    _frameLayer.strokeColor = UIColor.whiteColor.CGColor;
    _frameLayer.lineWidth = kFrameLineWidth;
    [self.view.layer addSublayer:_frameLayer];

    _backButton = [UIButton buttonWithType:UIButtonTypeCustom];
    [_backButton setImage:templateIcon(QStringLiteral(":/images/controls/arrow-left.svg"))
                 forState:UIControlStateNormal];
    _backButton.tintColor = textSecondaryColor();
    [_backButton addTarget:self action:@selector(backTapped) forControlEvents:UIControlEventTouchUpInside];
    [self.view addSubview:_backButton];

    _titleLabel = [[UILabel alloc] init];
    _titleLabel.text = self.titleText;
    _titleLabel.font = appFont(kTitleFontSize, UIFontWeightSemibold);
    _titleLabel.textColor = textSecondaryColor();
    _titleLabel.textAlignment = NSTextAlignmentCenter;
    [self.view addSubview:_titleLabel];

    _hintLabel = [[UILabel alloc] init];
    _hintLabel.numberOfLines = 0;
    [self updateHintLabel];
    [self.view addSubview:_hintLabel];

    _progressView = [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
    _progressView.trackTintColor = progressTrackColor();
    _progressView.progressTintColor = progressColor();
    _progressView.hidden = YES;
    [self.view addSubview:_progressView];

    _torchButton = [UIButton buttonWithType:UIButtonTypeCustom];
    [_torchButton setImage:templateIcon(QStringLiteral(":/images/controls/flashlight.svg"))
                  forState:UIControlStateNormal];
    _torchButton.tintColor = textInvertedColor();
    _torchButton.backgroundColor = actionColor();
    _torchButton.layer.cornerRadius = kActionButtonRadius;
    _torchButton.hidden = YES;
    [_torchButton addTarget:self action:@selector(torchTapped) forControlEvents:UIControlEventTouchUpInside];
    [self.view addSubview:_torchButton];

    [self startCapture];
}

- (void)setProgressText:(NSString *)progressText value:(float)value
{
    self.progressText = progressText;
    [self updateHintLabel];
    _progressView.hidden = progressText.length == 0;
    _progressView.progress = value;
    [self.view setNeedsLayout];
}

- (void)updateHintLabel
{
    NSMutableParagraphStyle *hintParagraph = [[NSMutableParagraphStyle alloc] init];
    hintParagraph.alignment = NSTextAlignmentCenter;
    hintParagraph.minimumLineHeight = kHintLineHeight;
    hintParagraph.maximumLineHeight = kHintLineHeight;

    NSString *text = self.hintText ?: @"";
    if (self.progressText.length > 0) {
        text = [NSString stringWithFormat:@"%@\n%@", text, self.progressText];
    }
    _hintLabel.attributedText =
            [[NSAttributedString alloc] initWithString:text
                                            attributes:@{
                                                NSFontAttributeName : appFont(kHintFontSize, UIFontWeightRegular),
                                                NSForegroundColorAttributeName : hintColor(),
                                                NSKernAttributeName : @(kHintLetterSpacing),
                                                NSParagraphStyleAttributeName : hintParagraph
                                            }];
}

- (void)viewDidLayoutSubviews
{
    [super viewDidLayoutSubviews];

    const CGRect bounds = self.view.bounds;
    const CGFloat width = CGRectGetWidth(bounds);
    const CGFloat navigationTop = self.view.safeAreaInsets.top;
    const CGFloat navigationBottom = navigationTop + kNavigationBarHeight;

    _backButton.frame =
            CGRectMake(kNavigationBarSideInset, navigationTop + (kNavigationBarHeight - kActionButtonSize) / 2,
                       kActionButtonSize, kActionButtonSize);
    const CGFloat titleInset = kNavigationBarSideInset + kActionButtonSize;
    _titleLabel.frame = CGRectMake(titleInset, navigationTop, width - 2 * titleInset, kNavigationBarHeight);

    const CGFloat frameSide = MIN(kFrameMaxSide, width - 2 * kFrameMargin);
    const CGRect frame = CGRectMake((width - frameSide) / 2, navigationBottom + kFrameMargin, frameSide, frameSide);
    _scanRect = CGRectInset(frame, -kFrameLineWidth / 2, -kFrameLineWidth / 2);

    UIBezierPath *overlayPath = [UIBezierPath bezierPathWithRect:bounds];
    [overlayPath appendPath:[UIBezierPath bezierPathWithRoundedRect:_scanRect
                                                       cornerRadius:kFrameRadius + kFrameLineWidth / 2]];

    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _previewLayer.frame = bounds;
    _overlayView.frame = bounds;
    _overlayMask.path = overlayPath.CGPath;
    _frameLayer.path = frameCornersPath(frame).CGPath;
    [CATransaction commit];

    const CGFloat contentWidth = width - 2 * kContentInset;
    const CGFloat hintTop = CGRectGetMaxY(frame) + kFrameMargin + kPanelTopPadding;
    const CGFloat hintHeight = [_hintLabel sizeThatFits:CGSizeMake(contentWidth, CGFLOAT_MAX)].height;
    _hintLabel.frame = CGRectMake(kContentInset, hintTop, contentWidth, hintHeight);
    _progressView.frame = CGRectMake(kContentInset, CGRectGetMaxY(_hintLabel.frame) + kHintToProgressSpacing,
                                     contentWidth, kProgressBarHeight);
    const CGFloat torchAnchor = CGRectGetMaxY(_progressView.hidden ? _hintLabel.frame : _progressView.frame);
    _torchButton.frame = CGRectMake((width - kActionButtonSize) / 2, torchAnchor + kHintToTorchSpacing,
                                    kActionButtonSize, kActionButtonSize);

    [self updateRectOfInterest];
}

- (void)updateRectOfInterest
{
    AVCaptureMetadataOutput *output = _metadataOutput;
    if (!output || !_session.isRunning || CGRectIsEmpty(_scanRect)) {
        return;
    }
    const CGRect rectOfInterest = [_previewLayer metadataOutputRectOfInterestForRect:_scanRect];
    if (CGRectIsEmpty(rectOfInterest)) {
        return;
    }
    dispatch_async(_sessionQueue, ^{
        output.rectOfInterest = rectOfInterest;
    });
}

- (void)startCapture
{
    AVCaptureDevice *device = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo];
    AVCaptureDeviceInput *input = device ? [AVCaptureDeviceInput deviceInputWithDevice:device error:nil] : nil;
    if (!input) {
        return;
    }

    AVCaptureSession *session = [[AVCaptureSession alloc] init];
    if (![session canAddInput:input]) {
        return;
    }
    [session addInput:input];

    AVCaptureMetadataOutput *output = [[AVCaptureMetadataOutput alloc] init];
    if (![session canAddOutput:output]) {
        return;
    }
    [session addOutput:output];
    [output setMetadataObjectsDelegate:self queue:dispatch_get_main_queue()];
    output.metadataObjectTypes = @[ AVMetadataObjectTypeQRCode ];

    _device = device;
    _session = session;
    _metadataOutput = output;
    _previewLayer.session = session;
    _torchButton.hidden = !device.hasTorch;

    dispatch_async(_sessionQueue, ^{
        [session startRunning];
        dispatch_async(dispatch_get_main_queue(), ^{
            [self updateRectOfInterest];
        });
    });
}

- (void)stopCapture
{
    _isFinished = YES;
    [self setTorchEnabled:NO];
    AVCaptureSession *session = _session;
    _session = nil;
    if (session) {
        dispatch_async(_sessionQueue, ^{
            [session stopRunning];
        });
    }
}

- (void)setTorchEnabled:(BOOL)enabled
{
    if (!_device.hasTorch || ![_device lockForConfiguration:nil]) {
        return;
    }
    _device.torchMode = enabled ? AVCaptureTorchModeOn : AVCaptureTorchModeOff;
    [_device unlockForConfiguration];
    _isTorchEnabled = enabled;
}

- (void)torchTapped
{
    [self setTorchEnabled:!_isTorchEnabled];
}

- (void)backTapped
{
    if (self.onBack) {
        self.onBack();
    }
}

- (void)captureOutput:(AVCaptureOutput *)output
        didOutputMetadataObjects:(NSArray<__kindof AVMetadataObject *> *)metadataObjects
                  fromConnection:(AVCaptureConnection *)connection
{
    if (_isFinished || !self.onCode) {
        return;
    }
    for (AVMetadataObject *object in metadataObjects) {
        if (![object isKindOfClass:AVMetadataMachineReadableCodeObject.class]) {
            continue;
        }
        NSString *value = ((AVMetadataMachineReadableCodeObject *)object).stringValue;
        if (value.length > 0 && self.onCode(value)) {
            _isFinished = YES;
            return;
        }
    }
}

@end

namespace
{
    UIWindow *scannerWindow = nil;

    void dismissLater()
    {
        dispatch_async(dispatch_get_main_queue(), ^{
            iosQrScanner::dismiss();
        });
    }

    void showScanner(const QString &title, const QString &hint, iosQrScanner::CodeHandler onCode)
    {
        UIWindowScene *scene = activeWindowScene();
        if (!scene) {
            return;
        }

        AmneziaQrScannerViewController *controller = [[AmneziaQrScannerViewController alloc] init];
        controller.titleText = title.toNSString();
        controller.hintText = hint.toNSString();
        controller.onCode = ^BOOL(NSString *code) {
            if (!onCode(QString::fromNSString(code))) {
                return NO;
            }
            dismissLater();
            return YES;
        };
        controller.onBack = ^{
            dismissLater();
        };

        UIWindow *window = [[UIWindow alloc] initWithWindowScene:scene];
        window.windowLevel = UIWindowLevelNormal + 1;
        window.rootViewController = controller;
        scannerWindow = window;
        [window makeKeyAndVisible];
    }
}

void iosQrScanner::present(const QString &title, const QString &hint, CodeHandler onCode,
                           AccessDeniedHandler onAccessDenied)
{
    dismiss();

    switch ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo]) {
    case AVAuthorizationStatusAuthorized: showScanner(title, hint, std::move(onCode)); return;
    case AVAuthorizationStatusNotDetermined: {
        const QString titleCopy = title;
        const QString hintCopy = hint;
        [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo
                                 completionHandler:^(BOOL granted) {
                                     dispatch_async(dispatch_get_main_queue(), ^{
                                         if (granted) {
                                             showScanner(titleCopy, hintCopy, onCode);
                                         } else {
                                             onAccessDenied();
                                         }
                                     });
                                 }];
        return;
    }
    default: onAccessDenied(); return;
    }
}

void iosQrScanner::setProgress(const QString &text, float value)
{
    UIViewController *controller = scannerWindow.rootViewController;
    if ([controller isKindOfClass:AmneziaQrScannerViewController.class]) {
        [(AmneziaQrScannerViewController *)controller setProgressText:text.toNSString() value:value];
    }
}

void iosQrScanner::dismiss()
{
    UIWindow *window = scannerWindow;
    scannerWindow = nil;
    if (!window) {
        return;
    }

    if ([window.rootViewController isKindOfClass:AmneziaQrScannerViewController.class]) {
        [(AmneziaQrScannerViewController *)window.rootViewController stopCapture];
    }
    window.hidden = YES;
    window.rootViewController = nil;

    for (UIWindow *candidate in window.windowScene.windows) {
        if (candidate != window && !candidate.hidden) {
            [candidate makeKeyWindow];
            break;
        }
    }
}
