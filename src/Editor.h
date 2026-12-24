// Editor: the approved mockup (docs/mockups) as a live window. Everything is drawn in the mockup's own pixels (1668 wide) and scaled.
// Each paint also lists what can be clicked, so a control is always exactly where it is drawn.
#pragma once
#include <functional>
#include <cmath>
#include "Processor.h"
#include "catui/CatLookAndFeel.h"
#include "catui/RenderGate.h"
#ifndef JucePlugin_VersionString
 #define JucePlugin_VersionString "dev"
#endif

namespace ctled
{
using juce::String; using juce::Colour; using juce::Rectangle; using juce::Point; using juce::Justification;
constexpr float kDesignW = 1668.0f, kDesignH = 1137.0f, kDefaultScale = 0.72f;      // 100% = this size
namespace C
{
    const Colour panel { 0xff2D64A6 }, dark { 0xff24558F }, line { 0xff1C4777 }, accent { 0xff3A75BC }, strip { 0xff2A2B2F }, black { 0xff141416 }, edge { 0xff3A3B40 }, body { 0xff161618 }, text { 0xffF2F5FA }, dim { 0xffB8CBE6 }, green { 0xff8FD48A }, gold { 0xffFFC857 }, pink { 0xffFF1383 }, white { 0xffffffff };
}

// The Studio 87 cat head: the owner's own artwork, see LOGO.txt (not covered by the source licence).
inline void drawStudioCat(juce::Graphics& g, Rectangle<float> area)
{
    static const juce::Path head = juce::Drawable::parseSVGPath("M-210 0 L-81 74 Q0 40 81 74 L210 0 L208 185 C200 300 105 365 0 395 C-105 365 -200 300 -208 185 Z");
    static const juce::Path eyes = juce::Drawable::parseSVGPath("M153 164 C105 153 50 193 33 243 C88 255 144 223 153 164 Z M-153 164 C-105 153 -50 193 -33 243 C-88 255 -144 223 -153 164 Z");
    const auto t = juce::RectanglePlacement(juce::RectanglePlacement::centred).getTransformToFit(Rectangle<float>(-222.0f, -12.0f, 444.0f, 420.0f), area);
    juce::Path h(head), e(eyes); h.applyTransform(t); e.applyTransform(t);
    g.setColour(Colour(0xff0E0D0C)); g.fillPath(h); g.setColour(Colour(0xffF4EFE6)); g.strokePath(h, juce::PathStrokeType(juce::jmax(1.2f, area.getWidth() * 0.035f), juce::PathStrokeType::curved)); g.fillPath(e);
}

class View : public juce::Component, public juce::TooltipClient
{
public:
    using Type = cobalt::Type;
    std::function<void()> onResetSize; std::function<void(String, std::function<void(juce::File)>, bool save, String name)> onFile;
    explicit View(CtlProcessor& p) : proc(p), gate(*this)
    {
        setOpaque(true); setWantsKeyboardFocus(true); gate.onFrame = [this] { frame(); }; gate.start(30);
        for (auto* e : { &search, &field })
        {
            addChildComponent(e); e->setColour(juce::TextEditor::backgroundColourId, C::black); e->setColour(juce::TextEditor::textColourId, C::text); e->setColour(juce::TextEditor::outlineColourId, C::accent); e->setColour(juce::TextEditor::focusedOutlineColourId, C::dim);
            e->setColour(juce::TextEditor::highlightColourId, C::accent); e->setColour(juce::CaretComponent::caretColourId, C::text); e->setSelectAllWhenFocused(true); e->setJustification(Justification::centredLeft); e->setIndents(8, 0);
        }
        search.setTextToShowWhenEmpty("Search name or tag", C::dim.withAlpha(0.7f)); search.onTextChange = [this] { repaint(); }; search.onEscapeKey = [this] { search.clear(); grabKeyboardFocus(); }; search.onReturnKey = [this] { grabKeyboardFocus(); };
        field.onReturnKey = [this] { press(dialog.ok); }; field.onEscapeKey = [this] { closeDialog(); }; field.setInputRestrictions(int(cobalt::kMaxName));
    }
    int page() const { return proc.ui.page; }
    void closeMenu() { menu.items.clear(); search.setVisible(page() == 0 && ! dialog.open); }
    void setPage(int p) { inside = false; proc.ui.page = juce::jlimit(0, 5, p); closeMenu(); resized(); repaint(); }

    //============================================================================== painting
    void paint(juce::Graphics& g) override
    {
        const float s = getWidth() / kDesignW; g.fillAll(Colour(0xff0b0b0c)); g.addTransform(juce::AffineTransform::scale(s)); gfx = &g; hits.clear();
        catui::drawWood(g, { 0, 0, 34, int(kDesignH) }); catui::drawWood(g, { int(kDesignW) - 34, 0, 34, int(kDesignH) }, true);
        for (int x : { 0, int(kDesignW) - 34 }) { Hit h; h.r = Rectangle<float>(float(x), 0, 34, kDesignH); h.twice = [this] { if (onResetSize) onResetSize(); }; h.tip = "Double click: back to 100%."; hits.push_back(h); }
        g.setColour(C::body); g.fillRect(34, 0, 1600, int(kDesignH));
        header(); toolbar(); topPanel(); modStrip(); tabs();
        switch (page()) { case 0: library(proc.ui.type); break; case 1: modulation(); break; case 2: effects(); break; case 3: sequencer(); break; case 4: keyboard(); break; default: settings(); }
        if (! menu.items.empty()) paintMenu();
        if (dialog.open) paintDialog();
        gfx = nullptr;
    }
    void resized() override
    {
        const float s = getWidth() / kDesignW; auto put = [s] (juce::TextEditor& e, Rectangle<float> r) { e.setBounds((r * s).toNearestInt()); e.applyFontToAllText(juce::FontOptions(juce::jmax(9.0f, 14.0f * s))); };
        search.setVisible(page() == 0 && ! dialog.open && menu.items.empty()); put(search, { 66, 832, 280, 28 }); field.setVisible(dialog.open && dialog.hasField); put(field, { 584, 520, 500, 34 });
    }

    //============================================================================== mouse, in the mockup's pixels
    void mouseDown(const juce::MouseEvent& e) override { grabKeyboardFocus(); down(at(e.position), e.getNumberOfClicks(), e.mods.isPopupMenu()); }
    void mouseDrag(const juce::MouseEvent& e) override { drag(at(e.position), e.mods.isShiftDown()); }
    void mouseUp(const juce::MouseEvent& e) override { up(at(e.position)); }
    void mouseMove(const juce::MouseEvent& e) override { hover = at(e.position); if (! menu.items.empty()) repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hover = { -1, -1 }; }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (! menu.items.empty() || dialog.open) return; const float d = std::abs(w.deltaY) > std::abs(w.deltaX) ? w.deltaY : -w.deltaX; if (std::abs(d) < 1.0e-6f) return;
        if (auto* h = hitAt(at(e.position))) { if (h->wheel) h->wheel(d > 0 ? 1 : -1); else if (h->slot >= 0) nudge(h->slot, (d > 0 ? 1 : -1) * (e.mods.isShiftDown() ? 10 : 1)); }
    }
    bool keyPressed(const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { if (dialog.open) closeDialog(); else if (! menu.items.empty()) { closeMenu(); repaint(); } else return false; return true; }
        if (dialog.open) return false;
        if (k == juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0)) { proc.undo(); return true; }
        if (k == juce::KeyPress('y', juce::ModifierKeys::commandModifier, 0) || k == juce::KeyPress('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)) { proc.redo(); return true; }
        return false;
    }
    void down(Point<float> p, int clicks, bool right = false)
    {
        held = {}; heldOn = false; if (auto* h = hitAt(p))
        {
            held = *h; heldOn = true; start = p; moved = false;
            if (right && held.right) { const auto f = held.right; heldOn = false; f(); repaint(); return; }
            if (held.press) held.press(p);
            if (held.slot >= 0 && held.kind != Kind::Click)
            {
                auto* pa = proc.slots[size_t(held.slot)].param; if (right) { heldOn = false; typeValue(held.slot); return; }
                pa->beginChangeGesture(); held.from = float(pa->get()); if (held.second >= 0) { proc.slots[size_t(held.second)].param->beginChangeGesture(); held.from2 = float(proc.slots[size_t(held.second)].param->get()); }
                if (clicks > 1 && held.kind == Kind::Knob) set(held.slot, proc.mapRes.params[size_t(proc.slots[size_t(held.slot)].map)].defV);
                if (held.kind == Kind::Bar) bar(p.x);
            }
            if (clicks > 1 && held.twice) { const auto f = held.twice; heldOn = false; f(); }
        }
        repaint();
    }
    void drag(Point<float> p, bool fine)
    {
        if (! heldOn) return; if (p.getDistanceFrom(start) > 4) moved = true;
        if (held.move) held.move(p);
        if (held.slot >= 0)
        {
            const auto& r = proc.slots[size_t(held.slot)].param->getRange(); const float span = float(r.getEnd() - r.getStart()), per = fine ? 600.0f : 150.0f;
            if (held.kind == Kind::Knob) set(held.slot, int(std::lround(held.from + (start.y - p.y) * span / per)));
            if (held.kind == Kind::Bar) bar(p.x);
            if (held.kind == Kind::Pad) { set(held.slot, int(std::lround(held.from + (p.x - start.x) * span / held.r.getWidth()))); if (held.second >= 0) set(held.second, int(std::lround(held.from2 + (start.y - p.y) * 127.0f / held.r.getHeight()))); }
        }
        hover = p; repaint();
    }
    void up(Point<float> p)
    {
        if (! heldOn) return; heldOn = false; const auto h = held;
        if (h.slot >= 0 && h.kind != Kind::Click) { proc.slots[size_t(h.slot)].param->endChangeGesture(); if (h.second >= 0) proc.slots[size_t(h.second)].param->endChangeGesture(); }
        if (h.release) h.release(p); if (h.click && ! moved && h.r.contains(p)) h.click(); dragFrom = -1; repaint();
    }
    String getTooltip() override { if (! proc.options.bubbles || dialog.open || ! menu.items.empty()) return {}; if (auto* h = hitAt(hover)) return h->tip.isNotEmpty() ? h->tip : h->slot >= 0 ? describe(h->slot) : String(); return {}; }

    // for tests: the middle of a control, found by its name
    Point<float> find(const String& name) { for (int i = int(hits.size()); --i >= 0;) if (hits[size_t(i)].name == name) return hits[size_t(i)].r.getCentre(); return { -1, -1 }; }
    bool dialogOpen() const { return dialog.open; } bool menuOpen() const { return ! menu.items.empty(); } juce::TextEditor& textField() { return field; }
    juce::StringArray controlNames() const { juce::StringArray s; for (auto& h : hits) if (h.name.isNotEmpty()) s.add(h.name); return s; }

private:
    enum class Kind { Click, Knob, Bar, Pad };
    struct Hit { Rectangle<float> r; Kind kind = Kind::Click; int slot = -1, second = -1; float from = 0, from2 = 0; String tip, name; std::function<void()> click, twice, right; std::function<void(Point<float>)> press, move, release; std::function<void(int)> wheel; };
    struct Menu { std::vector<std::pair<int, String>> items; int current = -9999, cols = 1; Rectangle<float> box; std::function<void(int)> done; } menu;
    struct Dialog { bool open = false, hasField = false; String title, text, ok, cancel, third; std::function<void(String)> done; std::function<void()> other; } dialog;

    CtlProcessor& proc; catui::RenderGate gate; juce::Graphics* gfx = nullptr; std::vector<Hit> hits; Hit held; bool heldOn = false, moved = false; Point<float> start, hover { -1, -1 };
    juce::TextEditor search, field; juce::StringArray tagFilter; int dragFrom = -1, fxFocus = 0, octave = 4, seen = 0; float bendX = 0, padY = 0, meter = -100, clipAt = -1; double lastHash = 0; Point<float> pad { 0, 0 };

    Point<float> at(Point<float> p) const { const float s = getWidth() / kDesignW; return { p.x / s, p.y / s }; }
    Hit* hitAt(Point<float> p) { for (int i = int(hits.size()); --i >= 0;) if (hits[size_t(i)].r.contains(p)) return &hits[size_t(i)]; return nullptr; }
    int idx(const char* id) const { return proc.findSlot(id); }
    void set(int slot, int v) { auto* pa = proc.slots[size_t(slot)].param; const auto r = pa->getRange(); v = juce::jlimit(r.getStart(), r.getEnd(), v); if (pa->get() != v) pa->setValueNotifyingHost(pa->convertTo0to1(float(v))); }
    void nudge(int slot, int d)
    {
        auto* pa = proc.slots[size_t(slot)].param; const std::string id = pa->paramID.toStdString(); pa->beginChangeGesture();
        if (auto* c = cobalt::choices(id)) set(slot, (*c)[size_t(juce::jlimit(0, int(c->size()) - 1, cobalt::choiceIndex(*c, pa->get()) + (d > 0 ? 1 : -1)))].value);
        else if (id == "cc_14" || id == "cc_30") set(slot, cobalt::tuneValue(cobalt::semitoneOf(pa->get()) + (d > 0 ? 1 : -1) * (std::abs(d) > 1 ? 12 : 1))); else set(slot, pa->get() + (id == "cc_75" ? d * 2 : d));
        pa->endChangeGesture(); repaint();
    }
    void bar(float x) { const auto r = proc.slots[size_t(held.slot)].param->getRange(); const float t = juce::jlimit(0.0f, 1.0f, (x - held.from2) / juce::jmax(1.0f, held.r.getRight() - 14 - held.from2)); set(held.slot, r.getStart() + int(std::lround(t * float(r.getEnd() - r.getStart())))); }
    String describe(int slot) const
    {
        const auto& m = proc.mapRes.params[size_t(proc.slots[size_t(slot)].map)]; const String now = cobalt::text(m.id, proc.slots[size_t(slot)].param->get());
        const String where = m.kind == ctl::Kind::CC ? "MIDI CC " + String(m.a) : "extra control " + String(m.a) + "/" + String(m.b) + "/" + String(m.idx);
        return String(m.name) + ": " + now + ". Drag up or down (Shift: fine), wheel for one step, double click for the default, right click to type a value. " + where + ".";
    }
    void frame()
    {
        const float pk = proc.peak.exchange(0.0f); const float db = pk > 0 ? juce::Decibels::gainToDecibels(pk, -100.0f) : -100.0f; const float old = meter; meter = juce::jmax(db, meter - 1.2f); if (db >= 0) clipAt = float(juce::Time::getMillisecondCounter() % 100000000);
        double h = proc.library.revision * 7.0 + proc.jobDone * 3.0 + proc.jobTotal + (proc.online() ? 11 : 0) + int(proc.port.state.load()) * 13 + proc.message.hashCode() + proc.shownName.hashCode() + (proc.edited ? 17 : 0) + proc.shownSlot + proc.shownBank * 100 + proc.menuRevision() * 19.0 + proc.stateRevision.load() * 1000.0 + proc.abSide;
        for (size_t i = 0; i < proc.slots.size(); ++i) h = std::fmod(h * 1.0001 + proc.slots[i].param->get() * double(i + 1), 1.0e12); for (int i = 0; i < 128; ++i) if (proc.lit[size_t(i)].load()) h += i * 77.0 + 5;
        const bool talk = juce::Time::getMillisecondCounter() - proc.messageAt < 8200; if (h != lastHash || talk || (page() == 5 && std::abs(old - meter) > 0.05f)) { lastHash = h; repaint(); }
    }

    //------------------------------------------------------------------------------ drawing pieces
    static juce::Font font(float fs, bool bold = false) { return juce::Font(juce::FontOptions(fs * 1.28f, bold ? juce::Font::bold : juce::Font::plain)); }
    void box(float x, float y, float w, float h, Colour c, float rad = 0) { gfx->setColour(c); if (rad > 0) gfx->fillRoundedRectangle(x, y, w, h, rad); else gfx->fillRect(x, y, w, h); }
    void label(const String& s, float x, float y, float w, float fs = 12, Colour c = C::text, Justification j = Justification::centredLeft, bool bold = false) { gfx->setColour(c); gfx->setFont(font(fs, bold)); gfx->drawFittedText(s, Rectangle<float>(x, y - 1, w, fs + 7).toNearestInt(), j, 1, 0.7f); }
    Hit& hit(Rectangle<float> r, const String& name, const String& tip = {}) { Hit h; h.r = r; h.name = name; h.tip = tip; hits.push_back(std::move(h)); return hits.back(); }
    void pill(float x, float y, float w, float h, const String& s, bool on, std::function<void()> f, const String& tip = {}, Colour back = C::strip, float fs = 13)
    {
        const Rectangle<float> r(x, y, w, h); const bool over = r.contains(hover) && isMouseOver(); gfx->setColour(on ? C::black : over ? back.brighter(0.12f) : back); gfx->fillRoundedRectangle(r, h / 2); if (on) { gfx->setColour(C::text); gfx->drawRoundedRectangle(r.reduced(0.7f), h / 2, 1.2f); }
        gfx->setColour(f ? C::text : C::dim); gfx->setFont(font(fs)); gfx->drawFittedText(s, r.reduced(6, 0).toNearestInt(), Justification::centred, 1, 0.7f); if (f) hit(r, s, tip).click = std::move(f);
    }
    // one part of a joined bar; hidden behind the bar's own background
    void part(float x, float y, float w, float h, const String& s, bool on, std::function<void()> f, const String& tip = {}) { const Rectangle<float> r(x, y, w, h); if (on || (f && r.contains(hover) && isMouseOver())) { gfx->setColour(on ? C::black : C::strip.brighter(0.12f)); gfx->fillRoundedRectangle(r.reduced(2), h / 2 - 2); } gfx->setColour(f ? C::text : C::dim); gfx->setFont(font(13)); gfx->drawFittedText(s, r.reduced(5, 0).toNearestInt(), Justification::centred, 1, 0.7f); if (f) hit(r, s, tip).click = std::move(f); }
    void knob(float x, float y, float size, const char* id, const String& name)
    {
        const int i = idx(id); if (i < 0) return; auto* pa = proc.slots[size_t(i)].param; const int v = pa->get(), lo = pa->getRange().getStart(), hi = pa->getRange().getEnd(); auto& g = *gfx;
        const float cx = x + size / 2, cy = y + size / 2, r = size * 0.425f, t = float(v - lo) / float(juce::jmax(1, hi - lo)), a0 = juce::degreesToRadians(-135.0f), sweep = juce::degreesToRadians(270.0f), a = a0 + sweep * t; const bool two = cobalt::bipolar(id) || String(id) == "cc_14" || String(id) == "cc_30" || String(id) == "cc_15" || String(id) == "cc_31";
        g.setColour(C::line); g.drawEllipse(cx - r, cy - r, 2 * r, 2 * r, size * 0.05f); const float from = two ? a0 + sweep * (63.0f - float(lo)) / float(juce::jmax(1, hi - lo)) : a0;
        if (std::abs(a - from) > 0.01f) { juce::Path p; p.addCentredArc(cx, cy, r, r, 0, juce::jmin(a, from), juce::jmax(a, from), true); g.setColour(C::white); g.strokePath(p, juce::PathStrokeType(size * 0.06f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
        const float dx = cx + std::sin(a) * r * 0.78f, dy = cy - std::cos(a) * r * 0.78f; g.setColour(C::white); g.fillEllipse(dx - size * 0.04f, dy - size * 0.04f, size * 0.08f, size * 0.08f);
        g.setColour(C::text); g.setFont(font(size * 0.23f)); g.drawFittedText(String(cobalt::text(id, v)).upToFirstOccurrenceOf("+", false, false).isNotEmpty() && ! two ? String(cobalt::text(id, v)).upToFirstOccurrenceOf("+", false, false) : String(cobalt::text(id, v)), Rectangle<float>(cx - r * 0.72f, cy - r * 0.42f, r * 1.44f, r * 0.84f).toNearestInt(), Justification::centred, 1, 0.5f);
        if (name.isNotEmpty()) label(name, cx - 62, y + size + 3, 124, 12, C::text, Justification::centred); auto& h = hit({ x - 4, y - 4, size + 8, size + 8 }, id); h.kind = Kind::Knob; h.slot = i;
    }
    void drop(float x, float y, float w, float h, const char* id, const String& before = {}, bool plain = false, float fs = 13)
    {
        const int i = idx(id); if (i < 0) return; const auto r = Rectangle<float>(x, y, w, h); if (! plain) { gfx->setColour(r.contains(hover) && isMouseOver() ? C::black.brighter(0.15f) : C::black); gfx->fillRoundedRectangle(r, h / 2); } else if (r.contains(hover) && isMouseOver()) { gfx->setColour(C::dark); gfx->fillRoundedRectangle(r, 6); }
        gfx->setColour(C::text); gfx->setFont(font(fs)); gfx->drawFittedText(before + cobalt::text(id, proc.slots[size_t(i)].param->get()) + String::fromUTF8(" \342\226\276"), r.reduced(5, 0).toNearestInt(), Justification::centred, 1, 0.6f);
        auto& t = hit(r, id); t.slot = i; const String sid(id); t.click = [this, sid, r] { openChoices(sid, r); }; t.tip = String(proc.mapRes.params[size_t(proc.slots[size_t(i)].map)].name) + ": click to choose, wheel for the next one.";
    }
    void toggle(float x, float y, float w, float h, const char* id, const String& s, const String& tip = {}) { const int i = idx(id); const int v = proc.slots[size_t(i)].param->get(); const bool on = v > (proc.slots[size_t(i)].param->getRange().getEnd() == 1 ? 0 : 63); const String sid(id); pill(x, y, w, h, s, on, [this, sid, on, i] { proc.setValue(sid.toRawUTF8(), on ? 0 : proc.slots[size_t(i)].param->getRange().getEnd()); }, tip, C::dark); if (! hits.empty()) hits.back().name = id; }
    void slider(float x, float y, float w, float h, const char* id, const String& s)
    {
        const int i = idx(id); auto* pa = proc.slots[size_t(i)].param; label(s, x + 12, y + 10, 90, 13); const float x0 = x + 14 + juce::GlyphArrangement::getStringWidth(font(13), s) + 10, x1 = x + w - 52, t = float(pa->get()) / float(pa->getRange().getEnd());
        box(x0, y + h / 2 - 2, x1 - x0, 4, C::edge, 2); box(x0, y + h / 2 - 2, (x1 - x0) * t, 4, C::text, 2); gfx->setColour(C::white); gfx->fillEllipse(x0 + (x1 - x0) * t - 6, y + h / 2 - 6, 12, 12); label(cobalt::text(id, pa->get()), x1 + 8, y + 10, 40, 12, C::dim);
        auto& k = hit({ x, y, w - 38, h }, id); k.kind = Kind::Bar; k.slot = i; k.from2 = x0;
    }

    //------------------------------------------------------------------------------ menus and dialogs, inside the window
    void openMenu(std::vector<std::pair<int, String>> items, int current, Rectangle<float> near, std::function<void(int)> done)
    {
        const int n = int(items.size()); menu.items = std::move(items); menu.current = current; menu.done = std::move(done); menu.cols = juce::jmax(1, (n + 19) / 20); float w = 120; for (auto& i : menu.items) w = juce::jmax(w, juce::GlyphArrangement::getStringWidth(font(13), i.second) + 30);
        w = juce::jmin(w, 1560.0f / float(menu.cols)); const int rows = (n + menu.cols - 1) / menu.cols; const float bw = w * float(menu.cols) + 12, bh = float(rows) * 26 + 12; search.setVisible(false);
        menu.box = { juce::jlimit(44.0f, kDesignW - 44 - bw, near.getX()), near.getBottom() + 4 + bh > kDesignH - 8 ? juce::jmax(8.0f, juce::jmin(near.getY() - bh - 4, kDesignH - bh - 8)) : near.getBottom() + 4, bw, bh }; repaint();
    }
    void openChoices(const String& id, Rectangle<float> r)
    {
        auto* c = cobalt::choices(id.toStdString()); if (! c) return; std::vector<std::pair<int, String>> v; for (auto& e : *c) v.push_back({ e.value, e.name }); const int i = proc.findSlot(id), now = cobalt::choiceIndex(*c, proc.slots[size_t(i)].param->get());
        openMenu(std::move(v), now < 0 ? -9999 : (*c)[size_t(now)].value, r, [this, id] (int x)
        { if (id == "nr_128" || id == "nr_135" || id == "nr_142") { const auto why = proc.setFxType(id == "nr_128" ? 0 : id == "nr_135" ? 1 : 2, x); if (why.isNotEmpty()) proc.say(why); } else proc.setValue(id.toRawUTF8(), x); });
    }
    void paintMenu()
    {
        hits.clear(); auto& back = hit({ 0, 0, kDesignW, kDesignH }, "menu-back"); back.click = [this] { closeMenu(); }; auto& g = *gfx; g.setColour(juce::Colours::black.withAlpha(0.35f)); g.fillRect(0.0f, 0.0f, kDesignW, kDesignH); const auto b = menu.box; box(b.getX(), b.getY(), b.getWidth(), b.getHeight(), C::black, 10); g.setColour(C::accent); g.drawRoundedRectangle(b, 10, 1.5f);
        const int n = int(menu.items.size()), rows = (n + menu.cols - 1) / menu.cols; const float w = (b.getWidth() - 12) / float(menu.cols);
        for (int i = 0; i < n; ++i)
        {
            const Rectangle<float> r(b.getX() + 6 + w * float(i / rows), b.getY() + 6 + 26.0f * float(i % rows), w, 26); const auto [val, name] = menu.items[size_t(i)]; const bool now = val == menu.current; if (now || r.contains(hover)) { g.setColour(now ? C::panel : C::strip); g.fillRoundedRectangle(r.reduced(1), 6); }
            label(name, r.getX() + 10, r.getY() + 4, r.getWidth() - 14, 13); const int x = val; hit(r, "menu:" + name).click = [this, x] { const auto f = menu.done; closeMenu(); if (f) f(x); };
        }
    }
    void ask(const String& title, const String& text, const String& ok, std::function<void(String)> f, bool withField = false, const String& value = {}, const String& third = {}, std::function<void()> other = {}, const String& cancel = "Cancel")
    { closeMenu(); dialog = { true, withField, title, text, ok, cancel, third, std::move(f), std::move(other) }; resized(); if (withField) { field.setText(value, false); if (isShowing()) field.grabKeyboardFocus(); } repaint(); }
    void closeDialog() { dialog = {}; resized(); if (isShowing()) grabKeyboardFocus(); repaint(); }
    void press(const String& which) { const auto d = dialog; const auto t = field.getText().trim(); if (d.hasField && which == d.ok && t.isEmpty()) return; closeDialog(); if (which == d.ok && d.done) d.done(t); if (which == d.third && d.other) d.other(); repaint(); }
    void paintDialog()
    {
        hits.clear(); hit({ 0, 0, kDesignW, kDesignH }, "dialog-back"); auto& g = *gfx; g.setColour(juce::Colours::black.withAlpha(0.55f)); g.fillRect(0.0f, 0.0f, kDesignW, kDesignH); const bool tall = dialog.text.length() > 420; const Rectangle<float> b(tall ? 434.0f : 554.0f, tall ? 300.0f : 380.0f, tall ? 800.0f : 560.0f, tall ? 530.0f : 250.0f); box(b.getX(), b.getY(), b.getWidth(), b.getHeight(), C::panel, 18); g.setColour(C::text.withAlpha(0.5f)); g.drawRoundedRectangle(b, 18, 1.2f);
        label(dialog.title, b.getX() + 30, b.getY() + 22, b.getWidth() - 60, 17, C::text, Justification::centredLeft, true); juce::AttributedString a; a.append(dialog.text, font(13.5f), C::text); a.setLineSpacing(4); a.setWordWrap(juce::AttributedString::byWord); a.draw(g, { b.getX() + 30, b.getY() + 60, b.getWidth() - 60, dialog.hasField ? 74.0f : b.getHeight() - 130 });
        float x = b.getRight() - 30; auto button = [&] (const String& s, bool main) { if (s.isEmpty()) return; const float w = juce::jmax(90.0f, juce::GlyphArrangement::getStringWidth(font(13), s) + 36); x -= w; pill(x, b.getBottom() - 54, w, 34, s, main, [this, s] { press(s); }); x -= 10; }; button(dialog.ok, true); button(dialog.third, false); button(dialog.cancel, false);
    }
    void typeValue(int slot) { const auto& m = proc.mapRes.params[size_t(proc.slots[size_t(slot)].map)]; const std::string id = m.id; ask(m.name, "Type a value, the way it is shown on the knob.", "Set", [this, id] (String s) { int v = 0; if (cobalt::parse(id, s.toStdString(), v)) proc.setValue(id.c_str(), v); else proc.say("That value makes no sense here."); }, true, cobalt::text(id, proc.slots[size_t(slot)].param->get())); }

    //------------------------------------------------------------------------------ the shared top
    void header()
    {
        auto& g = *gfx; box(54, 18, 248, 46, C::strip, 10); drawStudioCat(g, { 68, 25, 34, 32 }); label("COBALT8M", 110, 30, 124, 18, Colour(0xffECEAE4), Justification::centredLeft, true); label("controller", 234, 35, 64, 11, C::dim);
        const bool ok = proc.online(); const bool daw = proc.options.midiPort == CtlProcessor::kThroughDaw; label(String::fromUTF8("\342\227\217"), 312, 33, 14, 12, ok || daw ? C::green : C::gold); label(proc.linkText(), 326, 33, 100, 12, C::text); hit({ 306, 22, 118, 38 }, "link", "The connection to your Cobalt8M. Click for the settings.").click = [this] { setPage(5); };
        box(428, 22, 1026, 38, C::strip, 19); float x = 428; auto seg = [&] (const String& s, float w, std::function<void()> f, const String& tip) { part(x, 22, w, 38, s, false, std::move(f), tip); x += w; box(x, 28, 1, 26, C::edge); };
        seg("Channel " + String(proc.channelParam->get()), 106, [this] { std::vector<std::pair<int, String>> v; for (int i = 1; i <= 16; ++i) v.push_back({ i, "Channel " + String(i) }); openMenu(v, proc.channelParam->get(), { 428, 22, 106, 38 }, [this] (int c) { proc.channelParam->setValueNotifyingHost(proc.channelParam->convertTo0to1(float(c))); proc.optionsChanged(); }); }, "The MIDI channel of the synth. It follows the synth when the synth tells it.");
        const int f = proc.options.filters; seg(String("MIDI from DAW: ") + (f == 15 ? "all on" : f == 0 ? "off" : "filtered"), 180, [this] { setPage(5); }, "What the plugin passes on from your track to the synth. Click for the filters.");
        const auto age = juce::Time::getMillisecondCounter() - proc.messageAt; String m = proc.working() ? proc.jobText + "  " + String(proc.jobDone) + " / " + String(proc.jobTotal) : age < 8000 ? proc.message : String(); if (m.isEmpty()) m = ok ? (proc.firmware().isNotEmpty() ? "Firmware " + proc.firmware() : String()) : daw ? "Sending through the DAW: presets and reading need the direct port" : "Turn the Cobalt8M on and connect its USB cable";
        label(m, x + 16, 33, 1440 - x - (proc.working() ? 90 : 10), 13, proc.working() || age < 8000 ? C::text : C::dim);
        if (proc.working()) { box(x + 16, 54, 1360 - x - 16, 3, C::edge, 1.5f); box(x + 16, 54, (1360 - x - 16) * float(proc.jobDone) / float(juce::jmax(1, proc.jobTotal)), 3, C::green, 1.5f); part(1376, 22, 76, 38, "Stop", false, [this] { proc.stopJob = true; }, "Stops after the preset it is busy with."); }
        const int percent = int(std::lround(getWidth() / (kDesignW * kDefaultScale) * 100)); pill(1467, 26, 63, 30, String(percent) + "%", false, [this] { if (onResetSize) onResetSize(); }, "Window size. Click for 100%. Drag any edge or corner to resize.", C::strip, 11);
        pill(1542, 26, 30, 30, "?", false, [this] { guide(); }, "How things work here."); pill(1584, 26, 30, 30, String::fromUTF8("\342\232\231"), page() == 5, [this] { setPage(5); }, "Settings, connection, about and support.");
    }
    void guide()
    {
        ask("How this works", "Knobs: drag up or down, Shift for fine steps, wheel for one step, double click for the default, right click to type a value.\n\nThe drawings are handles too: drag the envelopes, the filter curve, the two oscillator waves and the LFO waves.\n\nEverything goes both ways: turn a knob on the Cobalt8M and it moves here, and in your DAW's automation.\n\n"
            "Presets: click a name to play it. Right click a name for store, rename, copy, tags and more. Drag a name onto another one to copy or swap them (choose Replace or Swap on the left).\n\nNothing in the synth is overwritten without asking. Before it is, the old preset is saved in the safety folder (Settings shows it), and what was stored is read back to check it.\n\n"
            "Undo and redo: the arrows, or Ctrl+Z and Ctrl+Y. A and B hold two versions of the sound.\n\nIn a DAW, put the plugin on an instrument track. Notes on that track play the synth. If the synth is plugged into your audio interface, choose that input in Settings and its sound arrives on the track.", "Close", {}, false, {}, {}, {}, {});
    }
    void toolbar()
    {
        auto& g = *gfx; juce::ignoreUnused(g); box(54, 78, 640, 38, C::strip, 19); part(54, 78, 62, 38, CtlProcessor::label(proc.shownBank, proc.shownSlot), false, {}); const auto shown = proc.shownName + (proc.edited ? " *" : "");
        part(116, 78, 190, 38, shown, false, [this] { proc.ui.type = 0; proc.ui.bank = proc.shownBank; setPage(0); }, "The patch now playing. A star means it was changed. Click to open the preset list."); hits.back().name = "name"; hits.back().twice = [this] { renameDialog(Type::Patch, proc.shownBank, proc.shownSlot); };
        part(306, 78, 38, 38, String::fromUTF8("\342\210\222"), false, [this] { proc.stepSlot(-1); }, "Previous patch."); part(344, 78, 38, 38, "+", false, [this] { proc.stepSlot(1); }, "Next patch.");
        part(382, 78, 56, 38, "Init", false, [this] { proc.initSound(); }, "A plain starting sound. It is played, not stored; undo brings the old one back."); part(438, 78, 64, 38, "Rand", false, [this] { proc.randomSound(); }, "A new random sound that still plays. It is played, not stored.");
        part(502, 78, 44, 38, "A", proc.abSide == 0, [this] { if (proc.abSide != 0) proc.toggleAB(); }, "Version A. Right click: copy this version to B."); hits.back().right = [this] { proc.copyAB(); }; part(546, 78, 44, 38, "B", proc.abSide == 1, [this] { if (proc.abSide != 1) proc.toggleAB(); }, "Version B. Right click: copy this version to A."); hits.back().right = [this] { proc.copyAB(); };
        part(590, 78, 104, 38, String::fromUTF8("Save\342\200\246"), false, [this] { storeDialog(proc.shownBank, proc.shownSlot); }, "Stores this sound in the synth. You choose the place and the name.");
        box(704, 78, 330, 38, C::strip, 19); auto arrow = [&] (float x, bool back, bool can) { const float cx = x + 24, cy = 98; juce::Path p; p.addCentredArc(cx, cy + 1, 8, 8, 0, back ? -1.9f : -2.6f, back ? 2.6f : 1.9f, true); const float hx = back ? cx - 7.6f : cx + 7.6f, hy = cy + 3.2f; gfx->setColour(can ? C::text : C::edge.brighter(0.3f)); gfx->strokePath(p, juce::PathStrokeType(2)); juce::Path t; t.addTriangle(hx - 5, hy - 5, hx + 5, hy - 5, hx, hy + 3); gfx->fillPath(t); if (can) { auto& h = hit({ x, 78, 48, 38 }, back ? "undo" : "redo", back ? "Undo (Ctrl+Z)." : "Redo (Ctrl+Y)."); h.click = [this, back] { if (back) proc.undo(); else proc.redo(); }; } };
        arrow(704, true, proc.canUndo()); arrow(752, false, proc.canRedo()); part(800, 78, 118, 38, "Read synth", false, [this] { if (! proc.online()) proc.say("Connect the Cobalt8M first."); else proc.readSynth(); }, "Brings the sound that plays in the synth now into this window."); part(918, 78, 116, 38, "Send sound", false, [this] { proc.applyPatch(proc.buildPatch(), true); proc.say("Sent. The synth now plays what you see here."); }, "Sends the whole sound of this window to the synth. Nothing is stored.");
        box(1044, 78, 274, 38, C::strip, 19); slider(1044, 78, 274, 38, "cc_119", "Patch Gain"); box(1328, 78, 286, 38, C::strip, 19); slider(1328, 78, 286, 38, "cc_7", "Volume");
    }
    void envelope(float x, float y, float w, float h, const char* a, const char* d, const char* s, const char* r, const String& name)
    {
        auto v = [this] (const char* id) { return float(proc.value(id)) / 127.0f; }; const float ax = x + 3 + v(a) * w * 0.28f, dx = ax + 4 + v(d) * w * 0.28f, sy = y + 4 + (1 - v(s)) * (h - 10), rx = x + w - 4 - v(r) * w * 0.28f, top = y + 4, low = y + h - 2; juce::Path p; p.startNewSubPath(x, low); p.lineTo(ax, top); p.quadraticTo(ax + (dx - ax) * 0.35f, sy + (top - sy) * 0.25f, dx, sy); p.lineTo(juce::jmax(dx, rx), sy); p.quadraticTo(juce::jmax(dx, rx) + (x + w - juce::jmax(dx, rx)) * 0.35f, low + (sy - low) * 0.25f, x + w, low);
        juce::Path f(p); f.closeSubPath(); gfx->setColour(C::white.withAlpha(0.08f)); gfx->fillPath(f); gfx->setColour(C::text); gfx->strokePath(p, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        auto point = [&] (float px, float py, const char* h1, const char* v1, bool mirror, const String& part2) { gfx->setColour(C::text); gfx->fillEllipse(px - 4, py - 4, 8, 8); auto& k = hit({ px - 11, py - 11, 22, 22 }, name + part2, name + ": drag this point."); const String si(h1), ss(v1 ? v1 : ""); auto from = std::make_shared<std::pair<float, float>>(); auto begin = [this, si, ss] (bool on) { for (auto& i : { si, ss }) if (i.isNotEmpty()) { auto* pa = proc.slots[size_t(proc.findSlot(i))].param; if (on) pa->beginChangeGesture(); else pa->endChangeGesture(); } };
            k.press = [this, si, ss, from, begin] (Point<float>) { *from = { float(proc.value(si.toRawUTF8())), ss.isEmpty() ? 0.0f : float(proc.value(ss.toRawUTF8())) }; begin(true); }; k.move = [this, si, ss, from, mirror, w, h] (Point<float> q) { set(proc.findSlot(si), int(std::lround(from->first + (mirror ? -1 : 1) * (q.x - start.x) * 127.0f / (w * 0.28f)))); if (ss.isNotEmpty()) set(proc.findSlot(ss), int(std::lround(from->second + (start.y - q.y) * 127.0f / (h - 10)))); }; k.release = [begin] (Point<float>) { begin(false); }; };
        point(juce::jmax(dx, rx), sy, r, s, true, " release"); point(dx, sy, d, s, false, " decay"); point(ax, top, a, nullptr, false, " attack");
    }
    static float shape(const String& n, float ph, float a) { ph -= std::floor(ph); if (n.contains("Noise") || n.contains("Chaos")) return float(std::sin(ph * 97.0f) * std::sin(ph * 241.0f + a * 9)); if (n.contains("Sqr") || n.startsWith("PWM")) return ph < 0.5f + (n.startsWith("PWM") ? a * 0.42f : 0.0f) ? 0.85f : -0.85f; if (n.contains("Tri") || n.contains("Fold")) { const float t = 4 * std::abs(ph - 0.5f) - 1; return n.contains("Fold") ? std::sin(t * (1.57f + a * 6)) : t; } if (n.startsWith("VA")) { const float t = 4 * std::abs(ph - 0.5f) - 1, s = 1 - 2 * ph, q = ph < 0.5f ? 0.85f : -0.85f; return a < 0.5f ? t + (s - t) * a * 2 : s + (q - s) * (a * 2 - 1); } return 1 - 2 * ph; }
    void wave(float x, float y, float w, float h, const char* algo, const char* a, const char* b)
    {
        const String n = cobalt::algorithms()[size_t(juce::jlimit(0, 39, proc.value(algo)))].name; const float va = float(proc.value(a)) / 127.0f, vb = float(proc.value(b)) / 127.0f; juce::Path p; for (int i = 0; i <= 150; ++i)
        { const float ph = float(i) / 150.0f * 2.5f; float s; if (n.startsWith("RM")) s = shape(n.substring(3), ph, va) * std::sin(ph * (3 + va * 20) + vb * 3); else if (n.startsWith("FM")) s = shape("Sqr", ph + 0.08f * va * std::sin(ph * 6.283f * (2 + std::floor(vb * 6))), 0) * 0.9f; else if (n.contains("Sync") || n.startsWith("Fractal") || n.startsWith("Metal") || n.startsWith("Reverse")) { const float f = ph - std::floor(ph); s = shape(n, f * (1 + va * 4), va) * (n.startsWith("Win") ? 1 - f : 1.0f); } else if (n.startsWith("Spread")) s = (shape(n, ph, va) + shape(n, ph * (1 + vb * 0.12f), va) + shape(n, ph * (1 - vb * 0.1f), va)) / 3; else s = shape(n, ph, va); const float px = x + w * float(i) / 150.0f, py = y + h / 2 - juce::jlimit(-1.0f, 1.0f, s) * h * 0.42f; if (i == 0) p.startNewSubPath(px, py); else p.lineTo(px, py); }
        gfx->setColour(C::text); gfx->strokePath(p, juce::PathStrokeType(2)); auto& k = hit({ x, y, w, h }, String(algo) + " wave", "A sketch of the wave, not a measurement. Drag sideways and up or down for the two shape knobs."); k.kind = Kind::Pad; k.slot = idx(a); k.second = idx(b);
    }
    void topPanel()
    {
        box(54, 130, 1560, 365, C::panel, 18); for (float x : { 190.0f, 772.0f, 1127.0f }) box(x, 140, 1, 345, C::line);
        drop(64, 138, 116, 22, "cc_9", {}, true); label("Voice mode", 64, 160, 116, 12, C::dim, Justification::centred); toggle(82, 188, 80, 24, "cc_58", String("Arp ") + (proc.value("cc_58") > 63 ? "on" : "off"), "The arpeggiator. Its settings are on the Keyboard page."); knob(103, 236, 40, "cc_5", "Glide"); knob(103, 304, 40, "nr_152", "Width"); knob(103, 372, 40, "nr_196", "Vintage"); toggle(76, 446, 94, 24, "nr_195", "Free Run", "Free running oscillators: they do not restart with each note.");
        label(String::fromUTF8("Osc \302\267 40 algorithms"), 203, 139, 200, 12, C::dim); wave(229, 169, 150, 70, "cc_62", "cc_16", "cc_19"); wave(584, 169, 150, 70, "cc_63", "cc_17", "cc_20");
        drop(396, 158, 172, 22, "cc_62", {}, true); label("Osc1 Algorithm", 396, 181, 172, 12, C::dim, Justification::centred); drop(396, 208, 172, 22, "cc_63", {}, true); label("Osc2 Algorithm", 396, 231, 172, 12, C::dim, Justification::centred);
        const auto &o1 = cobalt::algorithms()[size_t(proc.value("cc_62"))], &o2 = cobalt::algorithms()[size_t(proc.value("cc_63"))]; knob(236, 253, 46, "cc_16", String("1 ") + o1.a); knob(347, 253, 46, "cc_19", String("1 ") + o1.b); knob(458, 253, 46, "cc_18", "Mix"); knob(570, 253, 46, "cc_17", String("2 ") + o2.a); knob(681, 253, 46, "cc_20", String("2 ") + o2.b);
        knob(236, 340, 46, "cc_14", "Tune1"); knob(347, 340, 46, "cc_15", "Fine1"); knob(458, 340, 46, "nr_151", "Drift"); knob(570, 340, 46, "cc_30", "Tune2"); knob(681, 340, 46, "cc_31", "Fine2");
        filter();
        for (int e = 0; e < 2; ++e) { const float y = e ? 141.0f : 0.0f; const char* ids[2][6] { { "cc_22", "cc_23", "cc_24", "cc_25", "cc_32", "cc_81" }, { "cc_26", "cc_27", "cc_28", "cc_29", "cc_51", "cc_80" } }; auto& k = ids[e]; if (e) box(1140, 296, 460, 1, C::line); const float o = e ? 163.0f : 0.0f; juce::ignoreUnused(y); label(e ? "AEG" : "FEG", 1140, 140 + o, 40, 12, C::dim); envelope(1182, 140 + o, 230, 54, k[0], k[1], k[2], k[3], e ? "Amp envelope" : "Filter envelope"); knob(1428, 140 + o, 40, k[4], "Depth"); drop(1484, 140 + o, 116, 20, k[5], {}, false, 11);
            knob(1175, 207 + o, 46, k[0], "Attack"); knob(1290, 207 + o, 46, k[1], "Decay"); knob(1405, 207 + o, 46, k[2], "Sustain"); knob(1520, 207 + o, 46, k[3], "Release"); }
    }
    void filter()
    {
        label(String::fromUTF8("Filter \302\267 31 types"), 785, 139, 130, 12, C::dim); label("Cutoff scaling", 944, 140, 90, 11, C::dim, Justification::centredRight); drop(1040, 139, 78, 18, "nr_197", {}, false, 11); const int type = proc.value("cc_42"); const String n = cobalt::text("cc_42", type); const float cut = float(proc.value("cc_34")) / 127.0f, res = float(proc.value("cc_35")) / 127.0f, mor = float(proc.value("cc_33")) / 127.0f;
        // a sketch: which side is cut, how steep, where the peak or the dip sits
        const float x0 = 785, y0 = 163, w = 330, h = 58; float lo = 0, hi = 0, notch = 0, peakAmt = res; if (type <= 1) lo = 1; else if (type == 2) hi = 1; else if (type == 3) notch = 0.7f; else if (type == 4 || type == 5) { lo = juce::jmax(0.0f, 1 - mor * 2) + (type == 4 && mor > 0.25f && mor < 0.75f ? 0.6f : 0); hi = juce::jmax(0.0f, mor * 2 - 1) + (type == 4 && mor > 0.25f && mor < 0.75f ? 0.6f : 0); if (type == 5) notch = 1 - std::abs(mor * 2 - 1); } else { if (n.contains("LP")) lo = n.contains("24") ? 1.0f : n.contains("18") ? 0.8f : n.contains("12") ? 0.55f : 0.35f; if (n.contains("HP")) hi = n.contains("24") ? 1.0f : n.contains("18") ? 0.8f : n.contains("12") ? 0.55f : 0.35f; if (n.contains("BP")) lo = hi = 0.55f; if (n.contains("Notch")) notch = 0.9f; if (n.contains("Phaser")) notch = 0.6f; if (n.contains("Peaking")) peakAmt = 0.4f + res * 0.6f; }
        juce::Path p; for (int i = 0; i <= 160; ++i) { const float t = float(i) / 160.0f, d = (t - (0.08f + cut * 0.84f)) * 10.0f; float db = 0; db -= lo * std::log1p(std::exp(d * 2.2f)) * 0.5f; db -= hi * std::log1p(std::exp(-d * 2.2f)) * 0.5f; db += peakAmt * 1.1f * std::exp(-d * d * 5); if (notch > 0) { const float q = d + (n.contains("+") ? 1.5f : 0); db -= notch * 1.5f * std::exp(-q * q * 9); if (n.contains("Phaser") || type == 3) db -= notch * std::exp(-(d - 2) * (d - 2) * 9) * 1.5f; } const float px = x0 + w * t, py = juce::jlimit(y0, y0 + h, y0 + h * 0.36f - db * h * 0.30f); if (i == 0) p.startNewSubPath(px, py); else p.lineTo(px, py); }
        gfx->setColour(C::text); gfx->strokePath(p, juce::PathStrokeType(2, juce::PathStrokeType::curved)); { auto& k = hit({ x0, y0, w, h }, "filter curve", "A sketch of the filter, not a measurement. Drag sideways for Cutoff, up or down for Reso."); k.kind = Kind::Pad; k.slot = idx("cc_34"); k.second = idx("cc_35"); }
        knob(793, 246, 60, "cc_34", "Cutoff"); drop(871, 228, 244, 22, "cc_42", {}, false, 12); const int first = juce::jlimit(0, 25, type - 2);
        for (int i = 0; i < 6; ++i) { const int t = first + i; const Rectangle<float> r(871, 254 + 15.0f * float(i), 244, 14); if (t == type) box(r.getX(), r.getY(), r.getWidth(), r.getHeight(), C::black, 3); else if (r.contains(hover)) box(r.getX(), r.getY(), r.getWidth(), r.getHeight(), C::dark, 3); label(cobalt::text("cc_42", t), 879, r.getY() - 1, 230, 10, t == type ? C::text : C::dim); auto& k = hit(r, "filter row " + String(i), "Filter types. Wheel to go through them."); k.click = [this, t] { proc.setValue("cc_42", t); }; k.wheel = [this] (int d) { proc.setValue("cc_42", juce::jlimit(0, 30, proc.value("cc_42") - d)); }; }
        knob(817, 372, 46, "cc_35", "Reso"); knob(927, 372, 46, "cc_33", type >= 6 ? "Drive" : "Morph"); knob(1037, 372, 46, "nr_163", "Note > Cut");
    }
    void modStrip()
    {
        box(54, 509, 1560, 82, C::strip, 16); for (int i = 1; i < 12; ++i) box(53 + 130.0f * float(i), 515, 1, 70, C::edge);
        for (int i = 0; i < 8; ++i) { const float x = 54 + 130.0f * float(i); drop(x + 4, 511, 122, 18, ("cc_" + String(108 + i)).toRawUTF8(), {}, true, 12); knob(x + 45, 530, 40, ("cc_" + String(88 + i)).toRawUTF8(), {}); drop(x + 4, 571, 122, 18, ("cc_" + String(100 + i)).toRawUTF8(), {}, true, 12); const bool used = proc.value(("cc_" + String(100 + i)).toRawUTF8()) != 127 && proc.value(("cc_" + String(108 + i)).toRawUTF8()) != 55; gfx->setColour(used ? C::green : C::edge); gfx->fillEllipse(x + 98, 546, 9, 9); }
        const char* fixed[4][3] { { "Cutoff", "nr_163", "Note" }, { "LFO1-Depth", "nr_164", "Y+" }, { "Cutoff", "nr_165", "AftT" }, { "AEG-Depth", "nr_166", "Velo" } }; for (int i = 0; i < 4; ++i) { const float x = 54 + 130.0f * float(i + 8); label(fixed[i][0], x, 512, 130, 12, C::dim, Justification::centred); knob(x + 45, 530, 40, fixed[i][1], {}); label(fixed[i][2], x, 572, 130, 12, C::dim, Justification::centred); }
    }
    void tabs()
    {
        box(54, 604, 1560, 515, C::panel, 18); const char* names[] { "Preset Manager", "Modulation", "FX", "Sequencer", "Keyboard", "Settings" };
        for (int i = 0; i < 6; ++i) { const Rectangle<float> r(54 + 260.0f * float(i), 604, 260, 40); juce::Path p; p.addRoundedRectangle(r.getX(), r.getY(), r.getWidth(), r.getHeight(), 18, 18, i == 0, i == 5, false, false); gfx->setColour(i == page() ? C::black : r.contains(hover) ? C::accent : C::dark); gfx->fillPath(p); if (i < 5) box(r.getRight() - 1, 604, 1, 40, C::line); label(names[i], r.getX(), 615, 260, 13, C::text, Justification::centred); hit(r, String("tab ") + names[i]).click = [this, i] { setPage(i); }; }
    }

    //------------------------------------------------------------------------------ page: presets
    void library(int typeNumber)
    {
        const Type t = Type(typeNumber); box(355, 644, 1, 475, C::line); const char* types[] { "Patches", "Sequences", "FX presets" }; for (int i = 0; i < 3; ++i) pill(66, 656 + 34.0f * float(i), 137, 30, types[i], i == typeNumber, [this, i] { proc.ui.type = i; if (i > 0) proc.ui.bank = 0; }, "What the list shows.", C::dark);
        pill(66, 758, 137, 30, "Replace", ! proc.ui.swap, [this] { proc.ui.swap = false; }, "Dragging a preset onto another one copies it there.", C::dark); pill(66, 792, 137, 30, "Swap", proc.ui.swap, [this] { proc.ui.swap = true; }, "Dragging a preset onto another one makes them change places.", C::dark);
        for (int i = 0; i < cobalt::kBanks; ++i) { if (typeNumber > 0 && i > 0) break; pill(209, 656 + 34.0f * float(i), 137, 30, typeNumber == 0 ? "Bank " + String(i) : String("All 100"), proc.ui.bank == i, [this, i] { proc.ui.bank = i; }, {}, C::dark); }
        const char* tags[] { "Fav", "Lead", "Pad", "Keys", "Bass", "Arp", "Pluck", "FX" }; float x = 66, y = 868; for (auto* s : tags) { const bool on = tagFilter.contains(s); const float w = juce::GlyphArrangement::getStringWidth(font(11), s) + 22; if (x + w > 348) { x = 66; y += 24; } const String name(s); pill(x, y, w, 20, name, on, [this, name, on] { if (on) tagFilter.removeString(name); else tagFilter.add(name); }, "Shows only presets with this tag. Give tags with a right click on a preset.", C::dark, 11); x += w + 5; }
        auto action = [&] (int row, const String& s, std::function<void()> f, const String& tip) { pill(66, 920 + 32.0f * float(row), 280, 28, s, false, std::move(f), tip, C::black, 12); };
        action(0, "Read names from the synth", [this, t] { proc.readLibrary(t); }, "Reads every " + String(cobalt::typeName(t)) + " so names, search and copies work. The synth is not changed.");
        action(1, "Backup everything to a file", [this] { if (proc.blocked()) return; if (onFile) onFile("Backup of the Cobalt8M", [this] (juce::File f) { proc.backupAll(f.withFileExtension("syx")); }, true, "Cobalt8M backup " + juce::Time::getCurrentTime().formatted("%Y-%m-%d") + ".syx"); }, "All patches, sequences and FX presets in one .syx file.");
        action(2, String::fromUTF8("Open or restore a file\342\200\246"), [this] { if (onFile) onFile("Open a Cobalt8 file", [this] (juce::File f) { openFile(f); }, false, {}); }, "A single sound is played; a bank or backup asks before anything is written.");
        action(3, String::fromUTF8("Save this sound to a file\342\200\246"), [this] { if (onFile) onFile("Save this sound", [this] (juce::File f) { proc.exportCurrent(f.withFileExtension("syx")); }, true, juce::File::createLegalFileName(proc.shownName) + ".syx"); }, "The sound now playing, as a .syx file.");
        action(4, "Store this sound in the synth", [this] { storeDialog(proc.shownBank, proc.shownSlot); }, "You choose the place and the name."); action(5, String::fromUTF8("Compare with a file\342\200\246"), [this] { if (onFile) onFile("Compare with a file", [this] (juce::File f) { const int n = proc.compareWith(f); if (n >= 0) proc.say(n == 0 ? String("No differences with the names and sounds read so far.") : String(n) + " presets differ. They have a yellow edge."); }, false, {}); }, "Marks the presets that are not the same as in the file.");
        grid(t, proc.ui.type == 0 ? proc.ui.bank : 0);
    }
    bool shows(const Library::Slot& s) const
    {
        for (auto& t : tagFilter) if (t == "Fav" ? ! s.fav : ! s.tags.contains(t)) return false; const auto q = search.getText().trim(); if (page() != 0 || q.isEmpty()) return true;
        if (String(s.p.name).containsIgnoreCase(q)) return true; for (auto& t : s.tags) if (t.containsIgnoreCase(q)) return true; return false;
    }
    void grid(Type t, int bank)
    {
        const float x0 = 358, y0 = 648, cw = 251, rh = 23.2f; const bool some = proc.library.knownCount(t) > 0, asking = page() == 0 && (search.getText().trim().isNotEmpty() || ! tagFilter.isEmpty());
        std::vector<int> list; if (asking) { for (int i = 0; i < Library::kCount[int(t)] && list.size() < 100; ++i) { auto& s = proc.library.slots[int(t)][size_t(i)]; if (s.known && shows(s)) list.push_back(i); } } else for (int i = 0; i < 100; ++i) list.push_back(bank * 100 + i);
        for (size_t n = 0; n < list.size(); ++n)
        {
            const int i = list[n], b = i / 100, s = i % 100; auto& sl = proc.library.slots[int(t)][size_t(i)]; const Rectangle<float> r(x0 + cw * float(n / 20), y0 + rh * float(n % 20), cw, rh); const bool now = t == Type::Patch && b == proc.shownBank && s == proc.shownSlot, over = r.contains(hover) && ! menuOpen();
            box(r.getX(), r.getY(), r.getWidth(), r.getHeight(), now ? C::black : dragFrom >= 0 && over && i != dragFrom ? C::green.darker(0.6f) : over ? C::accent : ((n / 20) + (n % 20)) % 2 ? C::dark : C::panel); if (sl.differs) { gfx->setColour(C::gold); gfx->drawRect(r.reduced(1), 1.5f); }
            label(asking ? CtlProcessor::label(b, s) : String(s).paddedLeft('0', 3), r.getX() + 12, r.getY() + 3, 40, 12, C::dim); label(sl.known ? String(sl.p.name) : String("-"), r.getX() + 56, r.getY() + 3, 166, 12, sl.known ? C::text : C::dim.withAlpha(0.6f)); if (sl.fav) label(String::fromUTF8("\342\230\205"), r.getRight() - 24, r.getY() + 3, 18, 12, C::gold);
            auto& h = hit(r, "slot " + String(i), sl.tags.isEmpty() ? String("Click to load. Right click for more. Drag onto another place to copy or swap.") : "Tags: " + sl.tags.joinIntoString(", ") + ". Right click to change them."); h.click = [this, t, b, s] { proc.loadSlot(t, b, s); }; h.right = [this, t, i, r] { slotMenu(t, i, r); }; h.press = [this, i] (Point<float>) { pressed = i; }; h.move = [this] (Point<float>) { if (moved) dragFrom = pressed; };
            h.release = [this, t] (Point<float> p) { if (dragFrom < 0) return; auto* o = hitAt(p); const int from = dragFrom, to = o != nullptr && o->name.startsWith("slot ") ? o->name.substring(5).getIntValue() : -1; if (to < 0 || to == from) return; const auto A = nameOf(t, from), B = nameOf(t, to); const bool sw = proc.ui.swap; ask(sw ? "Swap these two?" : "Copy over this preset?", sw ? A + "\nand\n" + B + "\nchange places in the synth. A copy of both is kept first." : A + "\nreplaces\n" + B + "\nin the synth. A copy of the old one is kept first.", sw ? "Swap" : "Replace", [this, t, from, to, sw] (String) { proc.copySlot(t, from, to, sw); }); };
        }
        if (asking && list.empty()) gridNote(some ? "Nothing found." : "No names have been read yet."); else if (! some && ! proc.online()) gridNote("Connect the Cobalt8M to see its names.");
    }
    int pressed = -1;
    void gridNote(const String& s) { box(785, 862, 400, 36, C::black, 18); label(s, 793, 872, 384, 13, C::text, Justification::centred); }
    String nameOf(Type t, int i) { const auto n = proc.library.name(t, i / 100, i % 100); return CtlProcessor::label(i / 100, i % 100) + "  " + (n.isEmpty() ? String("(name not read yet)") : n); }
    void slotMenu(Type t, int i, Rectangle<float> r)
    {
        auto& s = proc.library.slots[int(t)][size_t(i)]; std::vector<std::pair<int, String>> v { { 1, "Load" } }; if (t == Type::Patch) v.push_back({ 2, String::fromUTF8("Store the current sound here\342\200\246") }); v.push_back({ 3, String::fromUTF8("Rename\342\200\246") }); if (t == Type::Patch) v.push_back({ 4, String::fromUTF8("Empty this place\342\200\246") }); if (s.known) { v.push_back({ 5, String::fromUTF8("Save to a file\342\200\246") }); v.push_back({ 6, s.fav ? "Remove from favourites" : "Add to favourites" }); v.push_back({ 7, String::fromUTF8("Tags\342\200\246") }); }
        openMenu(v, -9999, r, [this, t, i, r] (int c) { const int b = i / 100, n = i % 100; auto& sl = proc.library.slots[int(t)][size_t(i)]; switch (c) { case 1: proc.loadSlot(t, b, n); break; case 2: storeDialog(b, n); break; case 3: renameDialog(t, b, n); break;
            case 4: ask("Empty this place?", nameOf(t, i) + "\nis replaced by a plain Init sound in the synth. A copy of the old one is kept first.", "Empty it", [this, b, n] (String) { proc.clearSlot(b, n); }); break; case 5: if (onFile) onFile("Save preset", [this, t, b, n] (juce::File f) { proc.exportSlot(t, b, n, f.withFileExtension("syx")); }, true, juce::File::createLegalFileName(sl.p.name) + ".syx"); break; case 6: sl.fav = ! sl.fav; ++proc.library.revision; proc.library.save(); break; case 7: tagMenu(t, i, r); break; default: break; } });
    }
    void tagMenu(Type t, int i, Rectangle<float> r)
    {
        static const juce::StringArray all { "Lead", "Pad", "Keys", "Bass", "Arp", "Pluck", "Strings", "Brass", "Bell", "Drum", "FX", "Trance", "Hardstyle", "Hardcore", "House", "Techno", "Ambient" }; auto& s = proc.library.slots[int(t)][size_t(i)]; std::vector<std::pair<int, String>> v; for (int k = 0; k < all.size(); ++k) v.push_back({ k, (s.tags.contains(all[k]) ? String::fromUTF8("\342\234\223 ") : String("   ")) + all[k] }); v.push_back({ 999, "Done" });
        openMenu(v, -9999, r, [this, t, i, r] (int c) { auto& sl = proc.library.slots[int(t)][size_t(i)]; if (c == 999) { proc.library.save(); return; } if (sl.tags.contains(all[c])) sl.tags.removeString(all[c]); else sl.tags.add(all[c]); ++proc.library.revision; tagMenu(t, i, r); });
    }
    void renameDialog(Type t, int b, int s) { if (proc.blocked()) return; const auto n = proc.library.name(t, b, s); ask("Rename " + CtlProcessor::label(b, s), "The new name goes into the synth. Up to 20 plain letters, digits and signs.", "Rename", [this, t, b, s] (String x) { proc.renameSlot(t, b, s, x); }, true, n.isNotEmpty() ? n : t == Type::Patch ? proc.shownName : String()); }
    void storeDialog(int b, int s)
    {
        if (proc.blocked()) return; const auto old = nameOf(Type::Patch, b * 100 + s); ask("Store in " + CtlProcessor::label(b, s) + "?", "This replaces " + old + " in the synth. A copy of it is kept first.\nName of the new sound:", "Store", [this, b, s] (String n) { proc.storeCurrent(b, s, n); }, true, proc.shownName, String::fromUTF8("Another place\342\200\246"), [this] { std::vector<std::pair<int, String>> v; for (int k = 0; k < 5; ++k) v.push_back({ k, "Bank " + String(k) }); openMenu(v, proc.shownBank, { 584, 500, 100, 10 }, [this] (int bk) { std::vector<std::pair<int, String>> w; for (int k = 0; k < 100; ++k) w.push_back({ k, nameOf(Type::Patch, bk * 100 + k) }); openMenu(w, bk == proc.shownBank ? proc.shownSlot : -9999, { 60, 300, 100, 10 }, [this, bk] (int k) { storeDialog(bk, k); }); }); });
    }
public:
    void openFile(const juce::File& f)
    {
        const auto r = Library::read(f); if (! r.error.empty()) { proc.say(r.error); return; } int n[3] {}; for (auto& p : r.presets) ++n[int(p.type)];
        if (r.presets.size() == 1 && n[0] == 1) { proc.playPreset(r.presets[0]); proc.say("Playing " + String(r.presets[0].name) + ". Use Save to store it."); return; }
        juce::StringArray what; if (n[0]) what.add(String(n[0]) + " patches"); if (n[1]) what.add(String(n[1]) + " sequences"); if (n[2]) what.add(String(n[2]) + " FX presets"); const auto v = r.presets;
        ask("Write this file to the synth?", f.getFileName() + " holds " + what.joinIntoString(", ") + ". They go back to the places written in the file and replace what is there now.\n\nThe old presets are read and saved in the safety folder first. This can take a few minutes; Stop works at any time.", "Write to the synth", [this, v] (String) { proc.writePresets(v, "Wrote " + String(int(v.size())) + " presets."); });
    }
private:
    //------------------------------------------------------------------------------ page: modulation
    void modulation()
    {
        for (float x : { 274.0f, 607.0f, 940.0f, 1273.0f }) box(x, 645, 1, 280, C::line); label("Joystick XY", 64, 655, 120, 12, C::dim); const Rectangle<float> j(64, 680, 200, 150); box(j.getX(), j.getY(), j.getWidth(), j.getHeight(), C::dark, 8); box(j.getCentreX(), 688, 1, 134, C::dim.withAlpha(0.5f)); box(72, j.getCentreY(), 184, 1, C::dim.withAlpha(0.5f)); gfx->setColour(C::text); gfx->fillEllipse(j.getCentreX() + pad.x * 90 - 7, j.getCentreY() - pad.y * 65 - 7, 14, 14);
        { auto& h = hit(j, "joystick", "Sideways: pitch bend. Up: Y+ (the mod wheel). Down: Y-. It springs back when you let go."); auto go = [this, j] (Point<float> p) { pad = { juce::jlimit(-1.0f, 1.0f, (p.x - j.getCentreX()) / 90), juce::jlimit(-1.0f, 1.0f, (j.getCentreY() - p.y) / 65) }; joystick(); }; h.press = go; h.move = go; h.release = [this] (Point<float>) { pad = { 0, 0 }; joystick(); }; }
        toggle(64, 840, 96, 26, "nr_153", "Pitch bend", "On: the joystick's X axis bends the pitch."); toggle(168, 840, 96, 26, "nr_154", "XY Lock", "Holds the joystick position.");
        const char* l[3][4] { { "cc_39", "cc_36", "cc_37", "cc_56" }, { "cc_50", "cc_47", "cc_48", "cc_57" }, { "cc_21", "cc_3", "cc_13", "cc_54" } };
        for (int i = 0; i < 3; ++i)
        {
            const float x = 285 + 333.0f * float(i); label("LFO-" + String(i + 1), x, 655, 44, 12, C::dim); drop(x + 48, 654, 82, 19, l[i][3], {}, false, 11); const int sync = proc.value("cc_52"); const bool on = (sync >> i) & 1; pill(x + 136, 654, 56, 19, "Sync", on, [this, i, sync] { proc.setValue("cc_52", sync ^ (1 << i)); }, "Follows the tempo of the MIDI clock.", C::black, 11); hits.back().name = "sync" + String(i + 1); label(i == 0 ? "one for all voices" : "one per voice", x + 200, 656, 110, 10, C::dim);
            const Rectangle<float> r(x, 684, 310, 96); box(r.getX(), r.getY(), r.getWidth(), r.getHeight(), C::dark, 8); const int kind = juce::jlimit(0, 6, proc.value(l[i][0]) / 18), next = juce::jmin(6, kind + 1); const float mix = kind == 6 ? 0 : float(proc.value(l[i][0]) % 18) / 18.0f, depth = float(proc.value(l[i][2]) - 63) / 64.0f, turns = 1.5f + float(proc.value(l[i][1])) / 127.0f * 7; juce::Path p; for (int k = 0; k <= 300; ++k) { const float ph = float(k) / 300.0f * turns, v = lfo(kind, ph) * (1 - mix) + lfo(next, ph) * mix, py = r.getCentreY() - v * depth * 40; if (k == 0) p.startNewSubPath(r.getX() + 5, py); else p.lineTo(r.getX() + 5 + float(k), py); } gfx->setColour(C::text); gfx->strokePath(p, juce::PathStrokeType(2));
            auto& h = hit(r, "lfo" + String(i + 1), "Drag sideways for the rate, up or down for the depth."); h.kind = Kind::Pad; h.slot = idx(l[i][1]); h.second = idx(l[i][2]); knob(x + 30, 796, 46, l[i][0], "Shape"); knob(x + 132, 796, 46, l[i][1], "Rate"); knob(x + 234, 796, 46, l[i][2], "Depth");
        }
        label("MEG", 1284, 655, 40, 12, C::dim); drop(1482, 654, 120, 19, "cc_82", {}, false, 11); box(1284, 684, 318, 96, C::dark, 8); envelope(1290, 690, 306, 84, "cc_43", "cc_44", "cc_45", "cc_46", "Mod envelope"); const char* m[] { "cc_49", "cc_43", "cc_44", "cc_45", "cc_46" }, *mn[] { "Depth", "Attack", "Decay", "Sustain", "Release" }; for (int i = 0; i < 5; ++i) knob(1290 + 65.0f * float(i), 798, 42, m[i], mn[i]);
        box(54, 925, 1560, 1, C::line); label("Global source depths", 64, 958, 150, 12); label("for all slots above", 64, 978, 150, 11, C::dim); const char* d[] { "nr_156", "nr_158", "nr_155", "nr_157", "nr_159", "nr_160", "nr_161", "nr_162" }, *dn[] { "Velo", "AftT", "Note", "Expr", "X+", "X-", "Y+", "Y-" }; for (int i = 0; i < 8; ++i) knob(250 + 100.0f * float(i), 948, 46, d[i], dn[i]);
        label("12 sources, 55 destinations, 8 slots. The strip above the tabs is always in view.", 1090, 962, 510, 11, C::dim);
    }
    void joystick() { proc.queueBend(pad.x); proc.queueCC(1, int(juce::jmax(0.0f, pad.y) * 127)); proc.queueCC(118, int(juce::jmax(0.0f, -pad.y) * 127)); }
    static float lfo(int k, float ph) { const float f = ph - std::floor(ph); auto step = [] (float x) { return float(std::fmod(std::abs(std::sin(std::floor(x) * 12.9898f + 1) * 43758.547f), 2.0f) - 1.0f); }; switch (k) { case 0: return std::sin(ph * 6.2832f); case 1: return 1 - 4 * std::abs(f - 0.5f); case 2: return f < 0.5f ? 1.0f : -1.0f; case 3: return 2 * f - 1; case 4: return 1 - 2 * f; case 5: return step(ph * 4); default: { const float a = step(ph * 4), b = step(ph * 4 + 1), t = ph * 4 - std::floor(ph * 4); return a + (b - a) * t; } } }

    //------------------------------------------------------------------------------ page: FX
    void effects()
    {
        box(298, 644, 1, 380, C::line); box(736, 644, 1, 380, C::line); box(1175, 644, 1, 380, C::line); label("FX PRESETS IN THE SYNTH", 66, 655, 220, 11, C::dim); pill(66, 679, 220, 34, String::fromUTF8("Choose\342\200\246"), false, [this] { if (proc.library.knownCount(Type::Fx) == 0) { proc.ui.type = 2; proc.ui.bank = 0; setPage(0); return; } std::vector<std::pair<int, String>> v; for (int i = 0; i < 100; ++i) v.push_back({ i, nameOf(Type::Fx, i).substring(2) }); openMenu(v, -9999, { 66, 679, 220, 34 }, [this] (int i) { proc.loadSlot(Type::Fx, 0, i); }); }, "Loads three effects with their settings."); label("GLOBAL", 66, 745, 120, 11, C::dim); knob(96, 772, 46, "cc_73", "FX Amount"); knob(206, 772, 46, "cc_83", "Audio In"); toggle(96, 862, 158, 28, "nr_149", "Audio In to FX", "Sends the audio input of the synth through the effects.");
        const char* typeIds[] { "nr_128", "nr_135", "nr_142" }; bool delay = false;
        for (int s = 0; s < 3; ++s)
        {
            const float x = 310 + 438.5f * float(s); const int t = proc.value(typeIds[s]); const auto& fx = cobalt::fxTypes()[size_t(juce::jlimit(0, 26, t))]; delay = delay || (t >= 8 && t <= 10); label("FX" + String(s + 1), x, 661, 32, 13, fxFocus == s ? C::white : C::dim, Justification::centredLeft, true); drop(x + 34, 655, 330, 30, typeIds[s]);
            const Rectangle<float> sw(x + 374, 659, 40, 22); box(sw.getX(), sw.getY(), 40, 22, t > 0 ? C::green : C::line, 11); gfx->setColour(C::white); gfx->fillEllipse(t > 0 ? sw.getRight() - 20 : sw.getX() + 2, sw.getY() + 2, 18, 18); hit(sw, "fx on " + String(s + 1), "Effect on or off. Its settings are kept.").click = [this, s] { fxFocus = s; proc.toggleFx(s); };
            for (int k = 0; k < 6; ++k) { const float kx = x + 44 + 140.5f * float(k % 3), ky = 712 + 100.0f * float(k / 3); if (fx.knob[size_t(k)] != nullptr) { const String id = CtlProcessor::fxId(s, k + 1); knob(kx, ky, 54, id.toRawUTF8(), fx.knob[size_t(k)]); } else label("-", kx, ky + 18, 54, 12, C::dim.withAlpha(0.5f), Justification::centred); }
            hit({ x - 6, 652, 42, 34 }, "fx slot " + String(s + 1), "The list of effects below goes to this slot.").click = [this, s] { fxFocus = s; };
        }
        label("Delay", 310, 950, 40, 12, delay ? C::text : C::dim); toggle(356, 944, 84, 28, "cc_55", "Sync", "Delay times follow the tempo of the MIDI clock."); drop(448, 944, 110, 28, "cc_41");
        box(54, 1024, 1560, 1, C::line); label("Chain", 68, 1040, 40, 12, C::dim); float x = 112; for (int s = 0; s < 3; ++s) { const String n = "FX" + String(s + 1) + " " + cobalt::text(typeIds[s], proc.value(typeIds[s])); const float w = juce::GlyphArrangement::getStringWidth(font(12), n) + 30; pill(x, 1036, w, 26, n, fxFocus == s, [this, s] { fxFocus = s; }, "The list of effects below goes to this slot.", C::black, 12); x += w + 6; label(String::fromUTF8("\342\206\222"), x, 1039, 20, 14); x += 24; } label("Out", x, 1040, 30, 12, C::dim);
        pill(x + 50, 1036, 110, 26, String::fromUTF8("Swap 1 \342\206\224 2"), false, [this] { proc.swapFx(0, 1); }, "The two effects change places with all their settings.", C::strip, 12); pill(x + 168, 1036, 110, 26, String::fromUTF8("Swap 2 \342\206\224 3"), false, [this] { proc.swapFx(1, 2); }, "The two effects change places with all their settings.", C::strip, 12); label("+ effects need two slots, one at a time. Each effect can be used once.", x + 296, 1040, 1600 - x - 300, 11, C::dim);
        float cx = 68, cy = 1070; const auto now = proc.fxNow(); for (int t : cobalt::fxMenu()) { const String n = cobalt::fxTypes()[size_t(t)].name; const float w = juce::GlyphArrangement::getStringWidth(font(10), n) + 18; if (cx + w > 1604) { cx = 68; cy += 21; } const bool on = t > 0 && (now[0] == t || now[1] == t || now[2] == t); pill(cx, cy, w, 18, n, on, [this, t] { const auto why = proc.setFxType(fxFocus, t); if (why.isNotEmpty()) proc.say(why); }, "Puts this effect in FX" + String(fxFocus + 1) + ".", C::dark, 10); cx += w + 4; }
    }

    //------------------------------------------------------------------------------ page: sequencer
    void sequencer()
    {
        box(355, 644, 1, 475, C::line); label("SEQUENCER", 66, 655, 200, 11, C::dim); toggle(66, 680, 134, 34, "cc_72", String::fromUTF8("\342\227\217 Record")); toggle(212, 680, 134, 34, "cc_71", "Loop"); toggle(66, 722, 134, 34, "cc_70", "Hold"); pill(212, 722, 134, 34, String::fromUTF8("Clear\342\200\246"), false, [this] { ask("Clear the sequence?", "Empties the sequence now in the synth's edit memory. Stored sequences stay.", "Clear", [this] (String) { proc.setValue("cc_69", 127); releaseClear(); }); }, "Empties the sequence that is playing now.", C::dark);
        knob(82, 780, 50, "cc_67", "Length"); knob(181, 780, 50, "cc_79", "Quantise"); knob(280, 780, 50, "cc_68", "Mute");
        label("LINKED TO THIS PATCH", 66, 872, 220, 11, C::dim); const int link = proc.value("nr_182"); pill(66, 892, 280, 32, link >= 100 ? String("No sequence") : nameOf(Type::Sequence, link).substring(2), false, [this, link] { std::vector<std::pair<int, String>> v { { 127, "No sequence" } }; for (int i = 0; i < 100; ++i) v.push_back({ i, nameOf(Type::Sequence, i).substring(2) }); openMenu(v, link >= 100 ? 127 : link, { 66, 892, 280, 32 }, [this] (int i) { proc.setValue("nr_182", i); }); }, "The sequence that loads together with this patch. Store the patch to keep the link.", C::black, 12); hits.back().name = "linked";
        pill(66, 950, 280, 30, "Read names from the synth", false, [this] { proc.readLibrary(Type::Sequence); }, "Reads the 100 stored sequences. The synth is not changed.", C::black, 12); label("Click a sequence to load it. Right click to", 66, 994, 285, 11, C::dim); label("rename or save it, drag to copy or swap.", 66, 1010, 285, 11, C::dim); grid(Type::Sequence, 0);
    }

    //------------------------------------------------------------------------------ page: keyboard
    void keyboard()
    {
        box(66, 654, 270, 36, C::strip, 18); part(66, 654, 90, 36, "Octave -", false, octave > 1 ? std::function<void()>([this] { --octave; }) : nullptr, "The keys on the screen, one octave down."); part(156, 654, 90, 36, "C" + String(octave - 1) + " to C" + String(octave + 2), false, {}); part(246, 654, 90, 36, "Octave +", false, octave < 7 ? std::function<void()>([this] { ++octave; }) : nullptr, "The keys on the screen, one octave up."); label("Click a key: lower on the key is louder. Keys light up for the notes of your track.", 352, 664, 700, 11, C::dim);
        auto wheelStrip = [&] (float x, const String& n, float v, bool bend) { const Rectangle<float> r(x, 704, 40, 180); box(r.getX(), r.getY(), 40, 180, C::dark, 10); const float y = bend ? r.getCentreY() - v * 72 : r.getBottom() - 18 - v * 144; box(x + 4, y - 13, 32, 26, C::text, 6); label(n, x - 10, 888, 60, 11, C::text, Justification::centred); auto& h = hit(r, n, bend ? "Pitch bend. Springs back." : "Mod wheel (Y+)."); auto go = [this, r, bend] (Point<float> p) { if (bend) { bendX = juce::jlimit(-1.0f, 1.0f, (r.getCentreY() - p.y) / 72); proc.queueBend(bendX); } else { padY = juce::jlimit(0.0f, 1.0f, (r.getBottom() - 18 - p.y) / 144); proc.queueCC(1, int(padY * 127)); } }; h.press = go; h.move = go; if (bend) h.release = [this] (Point<float>) { bendX = 0; proc.queueBend(0); }; }; wheelStrip(66, "Pitch", bendX, true); wheelStrip(114, "Mod", padY, false);
        const float x0 = 166, w = 1438.0f / 22; const int white[] { 0, 2, 4, 5, 7, 9, 11 }; auto key = [this] (Rectangle<float> r, int note, bool black) { const bool on = proc.lit[size_t(juce::jlimit(0, 127, note))].load(); gfx->setColour(on ? C::gold : black ? C::black : Colour(0xffEAF0F8)); gfx->fillRoundedRectangle(r, 5); auto& h = hit(r, "key " + String(note)); h.press = [this, note, r] (Point<float> p) { playing = note; proc.queueNote(note, true, juce::jlimit(20, 127, int(30 + 97 * (p.y - r.getY()) / r.getHeight()))); }; h.release = [this] (Point<float>) { if (playing >= 0) proc.queueNote(playing, false); playing = -1; }; h.tip = " "; };
        for (int i = 0; i < 22; ++i) { const int n = octave * 12 + (i / 7) * 12 + white[i % 7]; if (n > 127) break; const Rectangle<float> r(x0 + w * float(i) + 1, 704, w - 2, 200); key(r, n, false); if (i % 7 == 0) label("C" + String(n / 12 - 1), r.getX(), 882, r.getWidth(), 11, Colour(0xff555555), Justification::centred); }
        for (int i = 0; i < 21; ++i) if (i % 7 != 2 && i % 7 != 6) { const int n = octave * 12 + (i / 7) * 12 + white[i % 7] + 1; if (n > 127) break; key({ x0 + w * float(i + 1) - w * 0.3f, 704, w * 0.6f, 120 }, n, true); }
        box(54, 922, 1560, 1, C::line); label("ARPEGGIATOR", 66, 932, 120, 11, C::dim); toggle(66, 954, 70, 32, "cc_58", "On"); drop(144, 954, 176, 32, "cc_60"); label("Rate", 66, 1004, 40, 12); drop(106, 998, 90, 28, "cc_61"); label("Octaves", 210, 1004, 60, 12); drop(268, 998, 52, 28, "cc_59"); knob(350, 962, 50, "cc_78", "Swing"); knob(436, 962, 50, "cc_53", "Gate");
        box(530, 932, 1, 170, C::line); label("TRANSPOSE AND CHORD", 548, 932, 200, 11, C::dim); knob(560, 962, 50, "cc_75", "Transpose"); label("Octave", 654, 960, 60, 12); drop(650, 980, 70, 28, "cc_40"); toggle(746, 962, 110, 32, "cc_96", "Chord", "Remembers a chord and plays it from one key."); label("Invert", 878, 960, 80, 12); drop(872, 980, 100, 28, "nr_189", {}, false, 12); box(985, 932, 1, 170, C::line); label("PEDALS", 1003, 932, 120, 11, C::dim); toggle(1003, 962, 110, 32, "cc_64", "Sustain", "Holds the notes, like a sustain pedal."); knob(1150, 954, 50, "cc_11", "Expression"); pill(1250, 962, 150, 32, "All notes off", false, [this] { proc.queueCC(123, 0); proc.queueCC(64, 0); for (int i = 0; i < 128; ++i) proc.lit[size_t(i)] = false; proc.say("All notes off."); }, "Stops notes that hang.", C::dark);
    }
    int playing = -1;
    void releaseClear() { juce::Component::SafePointer<View> safe(this); juce::Timer::callAfterDelay(60, [safe] { if (auto* v = safe.getComponent()) v->proc.setValue("cc_69", 0); }); }      // the Clear button is let go again

    //------------------------------------------------------------------------------ page: settings
    void settings()
    {
        if (inside) { synthSettings(); return; }
        auto card = [&] (float x, float y, float w, float h, const String& t) { box(x, y, w, h, C::dark, 12); label(t, x + 14, y + 10, w - 28, 11, C::dim); }; auto row = [&] (float x, float y, float w, const String& n, const String& v, std::function<void()> f, const String& tip) { label(n, x + 14, y + 5, 170, 12); pill(x + 190, y, w - 204, 26, v, false, std::move(f), tip, C::black, 11); box(x + 14, y + 31, w - 28, 1, C::line); };
        card(66, 656, 504, 214, "CONNECTION TO THE COBALT8M"); const auto& o = proc.options; const bool daw = o.midiPort == CtlProcessor::kThroughDaw; row(66, 682, 504, "MIDI port", daw ? String("Through the DAW") : o.midiPort.isEmpty() ? String("Automatic: the Cobalt8M") : o.midiPort, [this] { ports = proc.portNames(); std::vector<std::pair<int, String>> v { { -1, "Automatic: the Cobalt8M" }, { -2, "Through the DAW" } }; for (int i = 0; i < ports.size(); ++i) v.push_back({ i, ports[i] }); openMenu(v, -9999, { 256, 682, 300, 26 }, [this] (int i) { proc.choosePort(i == -1 ? String() : i == -2 ? String(CtlProcessor::kThroughDaw) : ports[i]); }); }, "Automatic finds the synth's own USB port. Choose a port if you use a MIDI interface. Through the DAW: only knobs and notes, no presets."); row(66, 718, 504, "Status", proc.linkText(), [this] { proc.connectMidi(); }, "Click to connect again. If the port is in use, close other programs that use the synth."); row(66, 754, 504, "Firmware of the synth", proc.firmware().isEmpty() ? String("not read yet") : proc.firmware(), {}, {}); row(66, 790, 504, "When a project opens", o.sendOnLoad ? "Send the project's sound" : "Keep the synth's sound", [this] { proc.options.sendOnLoad = ! proc.options.sendOnLoad; proc.optionsChanged(); }, "Sending plays the sound of the project without storing anything in the synth."); row(66, 826, 504, "DAW tempo to the synth", o.clock ? "On" : "Off", [this] { proc.options.clock = ! proc.options.clock; proc.optionsChanged(); }, "Sends MIDI clock at your DAW's tempo, for arpeggios, synced LFOs and delays. Leave it off if your DAW already does.");
        card(66, 882, 504, 224, "SOUND OF THE SYNTH ON THIS TRACK"); row(66, 908, 504, "Where the synth is plugged in", o.soundIn.isEmpty() ? String("Off") : SoundIn::labelOf(o.soundIn), [this] { sounds = proc.soundNames(); std::vector<std::pair<int, String>> v { { -1, "Off" } }; for (int i = 0; i < int(sounds.size()); ++i) v.push_back({ i, sounds[size_t(i)].label }); openMenu(v, -9999, { 256, 908, 300, 26 }, [this] (int i) { proc.chooseSound(i < 0 ? String() : sounds[size_t(i)].id); }); }, "The input of your audio interface that the Cobalt8M's outputs go to."); label(o.soundIn.isEmpty() ? "Off: use your DAW's own input, or listen on your mixer." : proc.sound.running() ? "Running." : proc.soundError.isNotEmpty() ? proc.soundError : "Waiting for the interface.", 80, 946, 480, 11, C::dim); meterBar(80, 978, 476);
        card(582, 656, 504, 214, "FROM YOUR TRACK TO THE SYNTH"); const char* fn[] { "Notes", "Knobs and controllers", "Pitch bend and aftertouch", "Program changes" }; for (int i = 0; i < 4; ++i) { const bool on = (o.filters >> i) & 1; row(582, 682 + 36.0f * float(i), 504, fn[i], on ? "On" : "Off", [this, i] { proc.options.filters ^= 1 << i; proc.optionsChanged(); }, "Off: this does not reach the synth from your track. The knobs in this window always work."); hits.back().name = "filter" + String(i); } row(582, 826, 504, "Info bubbles", o.bubbles ? "On" : "Off", [this] { proc.options.bubbles = ! proc.options.bubbles; proc.optionsChanged(); }, "These explanations.");
        card(582, 882, 504, 124, "SAFETY COPIES"); label("Before a preset in the synth is replaced, the old one is saved here:", 596, 910, 476, 12); label(proc.safetyDir().getFullPathName(), 596, 932, 476, 11, C::dim); pill(596, 962, 200, 30, "Open the folder", false, [this] { proc.safetyDir().createDirectory(); proc.safetyDir().revealToUser(); }, "The .syx files can be opened on the Preset Manager page.", C::black, 12); label("Your choices on this page are remembered", 812, 960, 262, 11, C::dim); label("on this computer and in every project.", 812, 976, 262, 11, C::dim);
        card(582, 1018, 504, 88, "INSIDE THE COBALT8M"); label("Its own menu: MIDI, pedal, screen, MPE", 596, 1052, 270, 12); label("and output settings.", 596, 1069, 270, 12); pill(872, 1054, 200, 32, String::fromUTF8("Synth settings\342\200\246"), false, [this] { inside = true; proc.readMenu(true); }, "The settings of the synth itself. They count for every sound.", C::black);
        card(1098, 656, 504, 450, "ABOUT AND SUPPORT"); drawStudioCat(*gfx, { 1112, 690, 76, 70 }); label("Cobalt8M Controller", 1204, 692, 380, 18, C::text, Justification::centredLeft, true); label("Version " + String(JucePlugin_VersionString) + "  by Studio 87", 1204, 720, 380, 12, C::dim); const char* t[] { "Free and open source (AGPL-3.0). It collects nothing and never", "goes online. It talks only to your synth, over MIDI.", "", "Not made by or connected with Modal Electronics. Cobalt8 is their", "name, used here to say which synth this works with.", "", "The cat head logo is copyright Studio 87 and is not part of the", "open source licence." }; for (int i = 0; i < 8; ++i) label(t[i], 1112, 784 + 19.0f * float(i), 480, 12); pill(1112, 956, 220, 34, "Support on Ko-fi", false, [] { juce::URL("https://ko-fi.com/studio87").launchInDefaultBrowser(); }, "Opens ko-fi.com/studio87 in your browser.", C::black); pill(1346, 956, 220, 34, "Source code and help", false, [] { juce::URL("https://github.com/SpeakingColors/cobalt8m-controller-vst").launchInDefaultBrowser(); }, "Opens the project page in your browser.", C::black); pill(1112, 1004, 220, 34, "Check my synth", false, [this] { proc.checkSynth([] (juce::File f) { f.revealToUser(); }); }, "Reads the sound, the settings and a few presets, sequences and FX, and writes a text file about it. Changes nothing on the synth.", C::black); label("Something odd? This only reads, and makes", 1346, 1006, 246, 11, C::dim); label("a report file. It stays on this computer.", 1346, 1022, 246, 11, C::dim); label("Undo Ctrl+Z, redo Ctrl+Y, close a menu Esc.", 1112, 1058, 480, 12, C::dim);
    }
    // the synth's own menu: three columns of rows, and the filters of its MIDI sockets as small switches
    void synthSettings()
    {
        const float xs[] { 66, 582, 1098 }; const char* titles[] { "INSIDE THE SYNTH: MIDI", "INSIDE THE SYNTH: PLAYING AND OUTPUT", "SCREEN AND MPE" }; for (int c = 0; c < 3; ++c) { box(xs[c], 656, 504, 450, C::dark, 12); label(titles[c], xs[c] + 14, 666, 330, 11, C::dim); }
        pill(1454, 661, 134, 22, "Back", false, [this] { inside = false; }, "Back to the settings of this plugin.", C::black, 11); pill(1308, 661, 134, 22, "Read again", false, [this] { proc.readMenu(); }, "Asks the synth for its settings. Nothing is changed.", C::black, 11);
        int n[3] {}; for (auto& s : cobalt::synthMenu())
        {
            const int v = proc.menuValue(s); const String now = v < 0 ? (s.reported() ? "not read" : "not known") : s.text(v); const auto* p = &s;
            if (s.card < 3)
            {
                const float x = xs[s.card], y = 690 + 37.0f * float(n[s.card]++); label(s.name, x + 14, y + 5, 170, 12); box(x + 14, y + 31, 476, 1, C::line); pill(x + 190, y, 300, 26, now, false, [this, p, x, y] { pickSetting(*p, { x + 190, y, 300, 26 }); }, String(s.tip), C::black, 11);
                hits.back().name = "synth " + s.id;
            }
            else
            {
                const int d = s.cmd[1], k = s.cmd[2]; const float x = 1112 + 60.0f * float(k), y = 962 + 60.0f * float(d); if (k == 0) label(d ? "What goes out of its MIDI sockets" : "What comes into its MIDI sockets", 1112, y - 22, 476, 11, C::dim);
                pill(x, y, 56, 24, s.name, v == 1, [this, p, x, y] { pickSetting(*p, { x, y, 56, 24 }); }, String(s.tip) + " Now: " + now + ".", C::black, 10); hits.back().name = "synth " + s.id; if (v == 0) { gfx->setColour(C::pink); gfx->drawLine(x + 10, y + 12, x + 46, y + 12, 1.5f); }
            }
        }
        label("Ring: on. Line: off. Neither: not known, the synth does not tell these.", 1112, 1078, 476, 11, C::dim);
    }
    void pickSetting(const cobalt::Setting& s, Rectangle<float> r)
    {
        const auto* p = &s; const int v = proc.menuValue(s);
        if (! s.list.empty() || s.hi - s.lo < 20) { std::vector<std::pair<int, String>> m; for (int i = s.lo; i <= s.hi; ++i) m.push_back({ i, s.text(i) }); openMenu(std::move(m), v < 0 ? -9999 : v, r, [this, p] (int i) { proc.setMenu(*p, i); }); return; }
        ask(s.name, String(s.tip) + " Type a number from " + String(s.lo) + " to " + String(s.hi) + ".", "Set", [this, p] (String t) { const int x = t.getIntValue(); if (t.containsOnly("0123456789") && x >= p->lo && x <= p->hi) proc.setMenu(*p, x); else proc.say("That value makes no sense here."); }, true, v < 0 ? String() : String(v));
    }
    bool inside = false; juce::StringArray ports; std::vector<SoundIn::Entry> sounds;
    void meterBar(float x, float y, float w)
    {
        auto pos = [x, w] (float db) { return x + w * juce::jlimit(0.0f, 1.0f, (db + 60) / 66); }; box(x, y, w, 14, C::black, 4); const float top = juce::jmin(meter, 6.0f); struct Zone { float a, b; juce::uint32 c; }; for (const auto& z : { Zone { -60, -12, 0xff6CC9F5 }, Zone { -12, 0, 0xffA43DFF }, Zone { 0, 6, 0xffFF1383 } }) if (top > z.a) box(pos(z.a), y + 2, pos(juce::jmin(top, z.b)) - pos(z.a), 10, Colour(z.c)); if (clipAt >= 0) box(x + w - 6, y, 6, 14, C::pink, 3);
        for (int db : { -60, -48, -36, -24, -12, -6, 0, 6 }) { box(pos(float(db)), y + 16, 1, 5, C::dim); label(String(db), pos(float(db)) - 16, y + 22, 32, 10, C::dim, Justification::centred); } label("dB", x + w - 24, y + 40, 24, 10, C::dim, Justification::centredRight); label(meter > -99 ? "Peak " + String(meter, 1) + " dB" : "Silent", x, y + 40, 200, 11, C::dim); hit({ x, y - 6, w, 40 }, "meter", "Level of the sound that comes in. Click to clear the clip mark.").click = [this] { clipAt = -1; };
    }
};

class CtlEditor : public juce::AudioProcessorEditor
{
public:
    explicit CtlEditor(CtlProcessor& p) : AudioProcessorEditor(p), view(p), proc(p), border(this, &constrainer), tips(this, 900)
    {
        tips.setLookAndFeel(&look); look.setColour(juce::TooltipWindow::backgroundColourId, ctled::C::black); look.setColour(juce::TooltipWindow::textColourId, ctled::C::text); look.setColour(juce::TooltipWindow::outlineColourId, ctled::C::accent);
        addAndMakeVisible(view); addAndMakeVisible(border); border.setBorderThickness(juce::BorderSize<int>(5)); setConstrainer(&constrainer); setResizable(true, false); constrainer.setMinimumWidth(560); constrainer.setMaximumWidth(3600); constrainer.setFixedAspectRatio(double(ctled::kDesignW) / double(ctled::kDesignH));
        view.onResetSize = [this] { reset(); }; view.onFile = [this] (juce::String title, std::function<void(juce::File)> f, bool save, juce::String name)
        {
            const auto dir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory); chooser = std::make_unique<juce::FileChooser>(title, name.isEmpty() ? dir : dir.getChildFile(name), "*.syx");
            chooser->launchAsync(save ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting : juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [f] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) f(c.getResult()); });
        };
        int w = p.options.width, most = 0; for (auto& d : juce::Desktop::getInstance().getDisplays().displays) most = juce::jmax(most, d.totalArea.getWidth());
        if (most > 560) w = juce::jmin(w, most); if (w < 560) reset(); else setSize(w, int(std::lround(ctled::kDesignH * w / ctled::kDesignW)));       // as it was left
        shown = getWidth();
    }
    ~CtlEditor() override { if (getWidth() != shown) proc.keepWidth(getWidth()); tips.setLookAndFeel(nullptr); }
    void resized() override { view.setBounds(getLocalBounds()); border.setBounds(getLocalBounds()); }
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colours::black); }
    ctled::View view;
private:
    void reset() { const int w = int(ctled::kDesignW * ctled::kDefaultScale); setSize(w, int(std::lround(ctled::kDesignH * w / ctled::kDesignW))); }
    CtlProcessor& proc; int shown = 0; juce::ComponentBoundsConstrainer constrainer; juce::ResizableBorderComponent border; juce::LookAndFeel_V4 look; juce::TooltipWindow tips; std::unique_ptr<juce::FileChooser> chooser;
};
}
