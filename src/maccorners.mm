#import <AppKit/AppKit.h>
#import <objc/runtime.h>

#include "maccorners.h"

#include <QWidget>

// The radius to apply to a view's (and window's) content layers, kept as an
// associated object so it survives layer swaps; -isOpaque reads it too.
static char kCornerRadiusKey;

static qreal csd_associatedCornerRadius(id object)
{
    NSNumber *value = objc_getAssociatedObject(object, &kCornerRadiusKey);
    return value ? static_cast<qreal>(value.doubleValue) : 0.0;
}

static void csd_applyRounding(NSView *view)
{
    const qreal radius = csd_associatedCornerRadius(view);
    if (radius <= 0.0)
        return;
    if (CALayer *layer = view.layer) {
        layer.cornerRadius = radius;
        layer.masksToBounds = YES;
    }
    // Re-assert the transparent window so the corners stay transparent even
    // if the layer swap coincided with the window being re-created.
    if (NSWindow *window = view.window) {
        window.opaque = NO;
        window.backgroundColor = NSColor.clearColor;
    }
}

// Re-asserts the corner clipping only when it has actually been lost (the
// macOS style teardown resets masksToBounds), so it is cheap for hot paths.
static void csd_ensureRounding(NSView *view)
{
    const qreal radius = csd_associatedCornerRadius(view);
    if (radius <= 0.0)
        return;
    CALayer *layer = view.layer;
    if (!layer)
        return;
    if (layer.cornerRadius == radius && layer.masksToBounds)
        return; // already correct
    layer.cornerRadius = radius;
    layer.masksToBounds = YES;
}

// -setLayer: swizzle on QNSView: Qt wraps layers in QContainerLayer and
// AppKit swaps them, dropping the cornerRadius; we re-apply it on every set.
@interface CSDLayerSwizzleHelper : NSObject
@end

@implementation CSDLayerSwizzleHelper

- (void)csd_setLayer:(CALayer *)layer
{
    // After the implementation exchange, this calls QNSView's original -setLayer:.
    [self csd_setLayer:layer];
    // At runtime `self` is a QNSView; the cast just satisfies the compiler.
    csd_applyRounding((NSView *)self);
}

@end

// -isOpaque swizzle on QNSWindow/QNSView: Qt's override always reports opaque,
// painting over the corners; report non-opaque when our radius is set instead.
@interface CSDOpaqueSwizzleHelper : NSObject
@end

@implementation CSDOpaqueSwizzleHelper

- (BOOL)csd_isOpaque
{
    if (csd_associatedCornerRadius(self) > 0.0)
        return NO;
    // After the implementation exchange, this calls the class's original -isOpaque.
    return [self csd_isOpaque];
}

@end

namespace CSD::Internal {

// Adds -helperSel to `target` with `helperClass`'s implementation and swaps it
// with -targetOrigSel, so the helper can call the original via `[self helperSel]`.
static void swizzle(Class target,
                    SEL targetOrigSel,
                    Class helperClass,
                    SEL helperSel)
{
    Method helperMethod = class_getInstanceMethod(helperClass, helperSel);
    if (!helperMethod)
        return;
    if (!class_addMethod(target,
                         helperSel,
                         method_getImplementation(helperMethod),
                         method_getTypeEncoding(helperMethod)))
        return; // selector already present on target; leave it untouched
    Method original = class_getInstanceMethod(target, targetOrigSel);
    Method added = class_getInstanceMethod(target, helperSel);
    if (original && added)
        method_exchangeImplementations(original, added);
}

static void installSwizzles()
{
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        if (Class qnsView = NSClassFromString(@"QNSView")) {
            swizzle(qnsView,
                    @selector(setLayer:),
                    [CSDLayerSwizzleHelper class],
                    @selector(csd_setLayer:));
            swizzle(qnsView,
                    @selector(isOpaque),
                    [CSDOpaqueSwizzleHelper class],
                    @selector(csd_isOpaque));
        }
        if (Class qnsWindow = NSClassFromString(@"QNSWindow")) {
            swizzle(qnsWindow,
                    @selector(isOpaque),
                    [CSDOpaqueSwizzleHelper class],
                    @selector(csd_isOpaque));
        }
    });
}

void setWindowCornerRadius(QWidget *widget, qreal radius)
{
    if (!widget)
        return;
    NSView *view = reinterpret_cast<NSView *>(widget->winId());
    if (!view)
        return;
    NSWindow *window = view.window;
    if (!window)
        return;

    installSwizzles();

    // Remember the radius on the view and the window; it drives the -setLayer:
    // re-application and the -isOpaque swizzle respectively.
    objc_setAssociatedObject(view, &kCornerRadiusKey, @(radius),
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(window, &kCornerRadiusKey, @(radius),
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);

    if (radius <= 0.0) {
        // Square corners: restore the default opaque appearance.
        if (CALayer *layer = view.layer) {
            layer.cornerRadius = 0.0;
            layer.masksToBounds = NO;
        }
        window.opaque = YES;
        window.backgroundColor = NSColor.windowBackgroundColor;
        return;
    }

    // Make the window non-opaque (the -isOpaque swizzle makes AppKit honor it)
    // so the corners are transparent and the shadow follows the rounded shape.
    window.opaque = NO;
    window.backgroundColor = NSColor.clearColor;

    view.wantsLayer = YES;
    csd_applyRounding(view);
}

void reassertWindowCornerRadius(QWidget *widget)
{
    if (!widget)
        return;
    if (NSView *view = reinterpret_cast<NSView *>(widget->winId()))
        csd_ensureRounding(view);
}

} // namespace CSD::Internal
