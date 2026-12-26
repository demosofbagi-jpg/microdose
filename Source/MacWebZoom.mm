// Plugin-window zoom on macOS: scale the whole web page natively (WKWebView pageZoom),
// so the panel is laid out at exactly the same size at every zoom and only gets bigger or smaller.
#include <juce_gui_extra/juce_gui_extra.h>
#import <WebKit/WebKit.h>

static WKWebView* microdoseFindWebView (NSView* v)
{
    if (v == nil) return nil;
    if ([v isKindOfClass: [WKWebView class]]) return (WKWebView*) v;
    for (NSView* s in [v subviews])
        if (WKWebView* w = microdoseFindWebView (s)) return w;
    return nil;
}

bool microdoseSetPageZoom (juce::Component& editor, double zoom)
{
    auto* peer = editor.getPeer();
    if (peer == nullptr) return false;
    NSView* root = (NSView*) peer->getNativeHandle();
    WKWebView* wk = microdoseFindWebView (root);
    if (wk == nil) return false;
    if (@available (macOS 11.0, *))
    {
        if (std::abs ((double) wk.pageZoom - zoom) > 1.0e-4) wk.pageZoom = (CGFloat) zoom;
        return true;
    }
    return false;
}
