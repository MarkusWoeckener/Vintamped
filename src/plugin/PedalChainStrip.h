#pragma once
#include "dsp/circuits/PedalChain.h"
#include "dsp/circuits/RigEnums.h"
#include "ModelMemory.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

/**
 * @brief The four pedal slots in signal order (issue #162).
 *
 * Click a tile to show its controls, click its lamp to switch the pedal on or off, drag a tile
 * to change the order. The number on a tile is the slot, which also names its host parameters.
 */
class PedalChainStrip : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit PedalChainStrip(juce::AudioProcessorValueTreeState& apvts) : apvts_(apvts) {
        setName("Pedal Chain");
        setTooltip("Pedal chain, guitar on the left. Click a pedal to show its controls, click its lamp to switch it, drag it to change the order.");
        refresh();
    }

    /// Called with the slot the user picked.
    std::function<void(int)> onSelect;

    void setSelectedSlot(int slot) {
        if (selected_ == slot) return;
        selected_ = slot;
        repaint();
    }

    /// Takes over the current parameters (message thread).
    void refresh() {
        State s;
        s.order = static_cast<int>(std::round(raw(plugin_memory::kPedalOrderParam)));
        for (int k = 0; k < kSlots; ++k) {
            const auto i = static_cast<size_t>(k);
            s.type[i] = static_cast<int>(std::round(raw(plugin_memory::slotParamId(k, "pedal_type"))));
            s.bypass[i] = raw(plugin_memory::slotParamId(k, "pedal_bypass")) > 0.5f;
        }
        if (s == state_) return;
        state_ = s;
        repaint();
    }

    /// Bounds of the tile at a position of the signal order, and of its lamp's click area.
    [[nodiscard]] juce::Rectangle<float> tileBounds(int position) const noexcept {
        const float gap = 9.0f * unit(), width = (static_cast<float>(getWidth()) - gap * (kSlots - 1)) / kSlots;
        return {static_cast<float>(position) * (width + gap), 0.0f, width, static_cast<float>(getHeight())};
    }
    [[nodiscard]] juce::Rectangle<float> lampBounds(int position) const noexcept {
        return tileBounds(position).removeFromTop(15.0f * unit()).removeFromRight(18.0f * unit());
    }

    void paint(juce::Graphics& g) override {
        const auto order = shownOrder();
        const float u = unit();
        for (int pos = 0; pos < kSlots; ++pos) {
            const auto tile = tileBounds(pos);
            if (pos + 1 < kSlots) { // signal direction
                const float x = tile.getRight() + 2.0f * u, y = tile.getCentreY();
                juce::Path arrow;
                arrow.addTriangle(x, y - 3.5f * u, x, y + 3.5f * u, x + 5.0f * u, y);
                g.setColour(juce::Colour(0xff9aa0aa));
                g.fillPath(arrow);
            }
            const int slot = order[static_cast<size_t>(pos)];
            paintTile(g, tile, lampBounds(pos), slot, isDragging() && slot == dragSlot_);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        dragFrom_ = dragTo_ = -1;
        if (!e.mods.isLeftButtonDown()) return;
        const int pos = positionAt(e.position.x);
        dragSlot_ = order()[static_cast<size_t>(pos)];
        lampPressed_ = lampBounds(pos).contains(e.position) && state_.type[static_cast<size_t>(dragSlot_)] != 0;
        dragFrom_ = pos;
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragFrom_ < 0 || (dragTo_ < 0 && std::abs(e.getDistanceFromDragStartX()) < 6)) return;
        dragTo_ = positionAt(e.position.x);
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override {
        if (dragFrom_ < 0) return;
        const int from = dragFrom_, to = dragTo_;
        dragFrom_ = dragTo_ = -1;
        if (to < 0) {
            if (lampPressed_) setParameter(plugin_memory::slotParamId(dragSlot_, "pedal_bypass"),
                                           state_.bypass[static_cast<size_t>(dragSlot_)] ? 0.0f : 1.0f);
            else if (onSelect) onSelect(dragSlot_);
        } else if (to != from) {
            using namespace dsp::circuits;
            setParameter(plugin_memory::kPedalOrderParam,
                         static_cast<float>(pedal_order::toIndex(pedal_order::moved(order(), from, to))));
        }
        refresh();
        repaint();
    }

private:
    static constexpr int kSlots = plugin_memory::kNumPedalSlots;
    struct State {
        int order = 0;
        std::array<int, kSlots> type{};
        std::array<bool, kSlots> bypass{};
        bool operator==(const State&) const = default;
    };
    struct Look { const char* first; const char* second; juce::uint32 colour; };

    [[nodiscard]] static Look lookFor(int type) noexcept {
        using dsp::circuits::PedalType;
        switch (static_cast<PedalType>(type)) {
            case PedalType::BritBluesOD: return {"BLUES", "OD", 0xffd4af37};
            case PedalType::GreenOD9: return {"GREEN", "OD 9", 0xff5fae78};
            case PedalType::YellowAsymOD: return {"YELLOW", "OD", 0xffe5a912};
            case PedalType::RoundFuzzGe: return {"ROUND", "FUZZ", 0xff6f9cc4};
            case PedalType::TrebleBooster: return {"TREBLE", "BOOST", 0xffa8b0ba};
            case PedalType::PlusDist: return {"PLUS", "DIST", 0xffe2d6a8};
            case PedalType::BlackOpDist: return {"BLACK", "OP DIST", 0xff9aa0aa};
            case PedalType::GoldTransparentOD: return {"GOLD", "OD", 0xfff0d68a};
            case PedalType::OrangeDist: return {"ORANGE", "DIST", 0xffffb347};
            case PedalType::BritFuzzMk2: return {"BRIT", "FUZZ", 0xffd8d2c4};
            case PedalType::SustainFuzz: return {"SUSTAIN", "FUZZ", 0xffe0453a};
            case PedalType::BritDrive: return {"BRIT", "DRIVE", 0xffe2583a};
            case PedalType::OrangePhase: return {"ORANGE", "PHASE", 0xffff9a3c};
            case PedalType::BlueChorus: return {"BLUE", "CHORUS", 0xff6fb7e6};
            case PedalType::AnalogEcho: return {"ANALOG", "ECHO", 0xffe58aa8};
            case PedalType::RedComp: return {"RED", "COMP", 0xffff6a5c};
            case PedalType::PhotoVibe: return {"PHOTO", "VIBE", 0xffd8c27a};
            case PedalType::None: break;
        }
        return {"EMPTY", "", 0xff60646c};
    }

    void paintTile(juce::Graphics& g, juce::Rectangle<float> tile, juce::Rectangle<float> lamp, int slot, bool lifted) const {
        const float u = unit();
        const int type = state_.type[static_cast<size_t>(slot)];
        const bool on = type != 0 && !state_.bypass[static_cast<size_t>(slot)];
        const bool selected = slot == selected_;
        const auto look = lookFor(type);
        const auto body = tile.reduced(1.0f * u);
        g.setColour(juce::Colour(lifted ? 0xff3d434f : selected ? 0xff2f343e : 0xff1c1f25));
        g.fillRoundedRectangle(body, 4.0f * u);
        g.setColour(juce::Colour(look.colour).withAlpha(on ? 1.0f : 0.45f));
        g.fillRoundedRectangle(body.withHeight(3.0f * u), 1.5f * u);
        g.setColour(selected || lifted ? juce::Colour(0xfff5c063) : juce::Colour(0xff4a505b));
        g.drawRoundedRectangle(body, 4.0f * u, (selected ? 1.6f : 1.0f) * u);

        g.setFont(juce::Font(9.5f * u, juce::Font::bold));
        g.setColour(juce::Colour(0xffd0d4dc));
        g.drawText(juce::String(slot + 1), tile.withHeight(15.0f * u).withTrimmedLeft(6.0f * u).translated(0.0f, 2.0f * u),
                   juce::Justification::centredLeft, false);
        if (type != 0) {
            const auto led = juce::Rectangle<float>(6.5f * u, 6.5f * u).withCentre(lamp.getCentre().translated(0.0f, 2.0f * u));
            if (on) { g.setColour(juce::Colour(0x66ff2211)); g.fillEllipse(led.expanded(2.5f * u)); }
            g.setColour(juce::Colour(on ? 0xffff5533 : 0xff4a1712));
            g.fillEllipse(led);
            g.setColour(juce::Colour(0xff8a929e));
            g.drawEllipse(led, 0.8f * u);
        }
        g.setColour(juce::Colour(on ? 0xfff0f2f5 : 0xffa4a9b3));
        g.setFont(juce::Font(9.5f * u, juce::Font::bold));
        auto text = tile.withTrimmedTop(15.0f * u).withTrimmedBottom(3.0f * u);
        if (*look.second == 0) { g.drawText(look.first, text, juce::Justification::centred, false); return; }
        g.drawText(look.first, text.removeFromTop(text.getHeight() * 0.5f), juce::Justification::centred, false);
        g.drawText(look.second, text, juce::Justification::centred, false);
    }

    /// One design unit in pixels; the strip is 40 units high.
    [[nodiscard]] float unit() const noexcept { return static_cast<float>(getHeight()) / 40.0f; }
    [[nodiscard]] int positionAt(float x) const noexcept {
        return std::clamp(static_cast<int>(x * kSlots / static_cast<float>(std::max(1, getWidth()))), 0, kSlots - 1);
    }
    [[nodiscard]] bool isDragging() const noexcept { return dragFrom_ >= 0 && dragTo_ >= 0; }
    [[nodiscard]] dsp::circuits::pedal_order::Order order() const noexcept {
        return dsp::circuits::pedal_order::fromIndex(state_.order);
    }
    [[nodiscard]] dsp::circuits::pedal_order::Order shownOrder() const noexcept {
        return isDragging() ? dsp::circuits::pedal_order::moved(order(), dragFrom_, dragTo_) : order();
    }
    [[nodiscard]] float raw(const juce::String& id) const {
        const auto* value = apvts_.getRawParameterValue(id);
        return value != nullptr ? value->load() : 0.0f; // the amp plugin has no pedals
    }
    void setParameter(const juce::String& id, float value) {
        if (auto* p = apvts_.getParameter(id)) {
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(value));
            p->endChangeGesture();
        }
    }

    juce::AudioProcessorValueTreeState& apvts_;
    State state_;
    int selected_ = 0;
    int dragFrom_ = -1, dragTo_ = -1, dragSlot_ = 0;
    bool lampPressed_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PedalChainStrip)
};
