// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "bitrate_dialog.hpp"
#include <borealis.hpp>
#include <fmt/core.h>

namespace {
using namespace brls;
using foundation::AbrMode;

// Only this dialog owns the draft. Slider motion (including touch) never
// changes the session, starts an HTTP request, or writes preferences.
class BitrateDialog final : public Dialog {
    Slider* slider = new Slider();
    Label* amount = new Label();
    Label* range = new Label();
    const foundation::AbrState state;
    int draft;

    void preview(int kbps) {
        draft = std::clamp(kbps, 500, state.limit);
        amount->setText(fmt::format("{:.1f} Mbps", draft / 1000.));
        if (state.mode != AbrMode::Off) {
            const auto limits = foundation::abrRange(state.mode, draft, state.limit);
            const auto mode = state.mode == AbrMode::Balanced ? "settings/abr_balanced"_i18n :
                state.mode == AbrMode::Quality ? "settings/abr_quality"_i18n : "settings/abr_latency"_i18n;
            range->setText(fmt::format("{}    {:.1f} – {:.1f} Mbps", mode,
                                       limits.minimum / 1000., limits.maximum / 1000.));
        } else {
            range->setText(fmt::format("0.5 – {:.1f} Mbps", state.limit / 1000.));
        }
    }

    void move(int kbps) {
        preview(kbps);
        slider->setProgress(float(draft - 500) / std::max(1, state.limit - 500));
    }

public:
    BitrateDialog(const foundation::AbrState& state, int saved, const std::function<void(int)>& apply,
                  Box* content = new Box(Axis::COLUMN)) : Dialog(content), state(state), draft(state.base) {
        content->setPadding(32, 46, 32, 46);
        auto* title = new Label();
        title->setText(state.mode == AbrMode::Off ? "settings/bitrate_target"_i18n : "settings/abr_base"_i18n);
        title->setFontSize(24);
        amount->setFontSize(36);
        amount->setTextColor(Application::getTheme()["brls/accent"]);
        amount->setMargins(12, 0, 10, 0);
        range->setFontSize(21);
        for (auto* label : {title, amount, range}) {
            label->setHorizontalAlign(HorizontalAlign::CENTER);
            content->addView(label);
        }
        content->addView(slider);
        slider->setMargins(25, 0, 20, 0);
        auto* hint = new Label();
        hint->setFontSize(19);
        hint->setHorizontalAlign(HorizontalAlign::CENTER);
        hint->setText(Hint::getKeyIcon(BUTTON_LEFT) + Hint::getKeyIcon(BUTTON_RIGHT) + "  0.1 Mbps      " +
            Hint::getKeyIcon(BUTTON_LB) + Hint::getKeyIcon(BUTTON_RB) + "  1 Mbps      " +
            Hint::getKeyIcon(BUTTON_X) + "  " + "settings/abr_saved"_i18n);
        content->addView(hint);

        // Borealis normally changes progress every frame. Button steps must
        // be deterministic at both 30 and 60 FPS. Keep its touch gestures.
        slider->setStep(0);
        move(draft);
        slider->getProgressEvent()->subscribe([this](float progress) {
            if (!std::isfinite(progress)) return;
            const float kbps = 500 + progress * (this->state.limit - 500);
            if (std::abs(kbps - draft) < .5f) return;
            preview(int(std::lround(kbps / 100)) * 100);
        });
        auto* pointer = slider->getDefaultFocus();
        auto step = [this, pointer](ControllerButton button, int delta) {
            pointer->registerAction("", button, [this, delta](View*) {
                move(int(std::lround(draft / 100.)) * 100 + delta);
                return true;
            }, true, true, SOUND_NONE);
        };
        step(BUTTON_NAV_LEFT, -100);
        step(BUTTON_NAV_RIGHT, 100);
        step(BUTTON_LB, -1000);
        step(BUTTON_RB, 1000);
        pointer->registerAction("", BUTTON_X, [this, saved](View*) {
            move(saved);
            return true;
        }, true);
        pointer->registerClickAction([this, apply](View*) {
            close([apply, value = draft] { apply(value); });
            return true;
        });
        addButton("common/cancel"_i18n, [] {});
        addButton("settings/abr_apply"_i18n, [this, apply] { apply(draft); });
    }
    View* getDefaultFocus() override { return slider->getDefaultFocus(); }
};
}

void showBitrateDialog(const foundation::AbrState& state, int saved,
                       const std::function<void(int)>& apply) {
    (new BitrateDialog(state, saved, apply))->open();
}
#endif
