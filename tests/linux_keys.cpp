// Linux only: does the DAW keep the computer keyboard while the plugin window is used? A plain X11 window plays the DAW, the plugin's
// window sits in it the way a DAW puts it there. The mouse and the keys are real ones from the X server (XTEST). Needs xvfb-run.
#include "Processor.h"
#include "Editor.h"
juce::AudioProcessorEditor* CtlProcessor::createEditor() { return new ctled::CtlEditor(*this); }
#define Font XFont
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>
#undef Font
#undef None
#undef Bool
#undef Status
#undef KeyPress
static int failed = 0; static void check(bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++failed; }

struct Daw
{
    Display* d = XOpenDisplay(nullptr); Window w = 0; int keys = 0;
    Daw() { w = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 1500, 1200, 0, 0, 0); XSelectInput(d, w, KeyPressMask | KeyReleaseMask | FocusChangeMask); XMapRaised(d, w); XSync(d, False); spin(200); XSetInputFocus(d, w, RevertToParent, CurrentTime); XSync(d, False); }
    void spin(int ms) { const auto end = juce::Time::getMillisecondCounter() + juce::uint32(ms); while (juce::Time::getMillisecondCounter() < end) { juce::MessageManager::getInstance()->runDispatchLoopUntil(10); XEvent e; while (XPending(d)) { XNextEvent(d, &e); if (e.type == 2) ++keys; } } }
    void click(int x, int y) { XTestFakeMotionEvent(d, -1, x, y, CurrentTime); XTestFakeButtonEvent(d, 1, True, CurrentTime); XSync(d, False); spin(80); XTestFakeButtonEvent(d, 1, False, CurrentTime); XSync(d, False); spin(150); }
    int type(KeySym k) { const int was = keys; const auto c = XKeysymToKeycode(d, k); XTestFakeKeyEvent(d, c, True, CurrentTime); XTestFakeKeyEvent(d, c, False, CurrentTime); XSync(d, False); spin(150); return keys - was; }
};

int main()
{
    XSetErrorHandler([] (Display*, XErrorEvent*) { return 0; });      // a server without a window manager misses some names JUCE uses
    juce::ScopedJuceInitialiser_GUI gui; auto tmp = juce::File::createTempFile("keys"); tmp.createDirectory(); CtlProcessor::dataOverride() = tmp;
    Daw daw; CtlProcessor proc(false); std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    ed->setVisible(true); ed->addToDesktop(0, (void*) daw.w); ed->setTopLeftPosition(0, 0); daw.spin(500);
    juce::TextEditor* field = nullptr; std::function<void(juce::Component&)> look = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* t = dynamic_cast<juce::TextEditor*>(k)) if (t->isShowing() && field == nullptr) field = t; look(*k); } };
    const int w = ed->getWidth(), h = ed->getHeight(); std::printf("window %d x %d\n", w, h);
    check(daw.type(XK_a) == 1, "before anything: the DAW gets the key"); XTestFakeMotionEvent(daw.d, -1, w / 2, h / 2, CurrentTime); XSync(daw.d, False); daw.spin(100);
    check(daw.type(XK_a) == 1, "mouse over the plugin: the DAW gets the key");
    daw.click(w / 4, h / 4); check(daw.type(XK_a) == 1, "after a click in the plugin: the DAW gets the key"); check(daw.type(XK_space) == 1, "after a click in the plugin: the DAW gets the space bar");
    proc.ui.page = 0; ed->resized(); daw.spin(200); look(*ed); if (field == nullptr) { for (auto* c : ed->getChildren()) if (auto* v = dynamic_cast<ctled::View*>(c)) v->setPage(0); daw.spin(200); look(*ed); }
    check(field != nullptr, "there is a text field");
    if (field != nullptr)
    {
        const auto at = ed->getLocalPoint(field, field->getLocalBounds().getCentre()); daw.click(at.x, at.y); const int stolen = daw.type(XK_b) + daw.type(XK_c);
        check(field->getText() == "bc" && stolen == 0, "typing in a text field goes to the field"); std::printf("      field: \"%s\", the DAW got %d\n", field->getText().toRawUTF8(), stolen);
        daw.type(XK_Return); check(daw.type(XK_a) == 1 && field->getText() == "bc", "after Enter the DAW gets the keys again");
        daw.click(at.x, at.y); daw.click(w / 4, h / 4); check(daw.type(XK_a) == 1, "after a click elsewhere the DAW gets the keys again");
    }
    ed = nullptr; daw.spin(100); check(daw.type(XK_a) == 1, "window closed: the DAW gets the key"); tmp.deleteRecursively();
    std::printf(failed ? "%d FAILED\n" : "all right\n", failed); return failed ? 1 : 0;
}
