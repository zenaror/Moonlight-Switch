// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "views/option_help.hpp"
#include <borealis.hpp>
#include <initializer_list>

namespace option_help {
namespace {
using namespace brls;

struct Topic {
    const char* id;
    const char* title;
    const char* description = nullptr; // Defaults to the control's XML id.
};

void show(Topic topic) {
    auto* content = new Box(Axis::COLUMN);
    content->setPadding(32, 40, 32, 40);

    auto* title = new Label();
    title->setFontSize(27);
    title->setTextColor(Application::getTheme()["brls/accent"]);
    title->setSingleLine(false);
    title->setText(getStr(topic.title));
    content->addView(title);

    auto* description = new Label();
    description->setFontSize(23);
    description->setSingleLine(false);
    description->setMargins(16, 0, 0, 0);
    description->setText(getStr(std::string("option_help/") +
        (topic.description ? topic.description : topic.id)));
    content->addView(description);

    auto* dialog = new Dialog(content);
    dialog->addButton("common/close"_i18n, [] {});
    dialog->open();
}

void attach(View& tab, std::initializer_list<Topic> topics) {
    // Bind only existing controls. Both the toggle and its nested strength
    // slider inherit the same action. A tap on the footer also invokes it.
    for (auto topic : topics) {
        if (auto* control = tab.getView(topic.id)) {
            control->registerAction("option_help/hint"_i18n, BUTTON_X, [topic](View*) {
                show(topic);
                return true;
            });
        }
    }
}

void shared(View& tab) {
    attach(tab, {
        {"dithering", "settings/dithering"},
        {"upscaling", "settings/upscaling"},
        {"rcas", "settings/rcas_sharpening"},
        {"rumble_slider", "settings/rumble_force"},
        {"swap_stick_to_dpad", "settings/swap_stick_to_dpad"},
        {"guide_key_buttons", "settings/guide_key"},
        {"guide_by_system_button", "settings/guide_key"},
        {"keyboard_type", "settings/keyboard_type"},
        {"keyboard_fingers", "settings/keyboard_fingers"},
        {"touchscreen_mouse_mode", "settings/touchscreen_mouse_mode"},
        {"mouse_speed_slider", "settings/mouse_speed"},
        {"mouse_scroll_slider", "settings/mouse_scroll_sensitivity"},
    });
}
} // namespace

void settings(brls::View& tab) {
    shared(tab);
    attach(tab, {
        {"fps", "settings/fps"},
        {"resolution", "settings/resolution"},
        {"resolution_scale", "settings/resolution_scale"},
        {"codec", "settings/video_codec"},
        {"decoder", "settings/decoder_threads"},
        {"use_hw_decoding", "settings/use_hw_decoding"},
        {"video_bitrate_slider", "settings/video_bitrate"},
        {"audio_backend", "settings/audio_backend"},
        {"optimal", "settings/usops"},
        {"pcAudio", "settings/paop"},
        {"volume_amplification", "settings/volume_amplification"},
        {"swap_ui", "settings/swap_ui"},
        {"swap_game", "settings/keys_mapping_title"},
        {"halfcon_mapping", "halfcon/title"},
        {"dead_zone_stick_left", "settings/deadzone/stick_left", "dead_zone"},
        {"dead_zone_stick_right", "settings/deadzone/stick_right", "dead_zone"},
        {"overlay_time", "settings/overlay"},
        {"overlay_buttons", "settings/overlay"},
        {"overlay_by_system_button", "settings/overlay"},
        {"mouse_input_time", "settings/mouse_input"},
        {"mouse_input_buttons", "settings/mouse_input"},
        {"disconnect_time", "settings/disconnect"},
        {"disconnect_buttons", "settings/disconnect"},
        {"swap_mouse_keys", "settings/swap_mouse_keys"},
        {"swap_mouse_scroll", "settings/swap_mouse_scroll"},
        {"writeLog", "settings/debugging_view"},
        {"stream_stats", "settings/stream_stats"},
    });
}

void options(brls::View& tab) {
    shared(tab);
    attach(tab, {
        {"host_layout", "host/layout"},
        {"restore_global", "host/restore"},
        {"input_overlay", "streaming/mouse_input"},
        {"volume_slider", "streaming/volume"},
        {"debug", "settings/stream_stats", "stream_stats"},
        {"onscreen_log", "streaming/show_logs", "writeLog"},
    });
}

void foundation(brls::View& tab) {
    attach(tab, {
        {"runtime_bitrate", "option_help/session_bitrate"},
        {"adaptive_bitrate", "settings/abr"},
        {"runtime_fec", "settings/fec_request"},
        {"runtime_fps", "settings/fps_request"},
        {"runtime_resolution", "settings/res_request"},
        {"restore_profile", "settings/restore_profile"},
        {"runtime_mic", "settings/mic"},
        {"mic_gain", "vplus/gain"},
        {"precision_pad", "settings/precision_pad"},
        {"super_commands", "settings/super_commands"},
    });
}

void tools(brls::View& tab) {
    attach(tab, {
        {"aim_mode", "vplus/aim_mode"},
        {"aim_horizontal", "vplus/aim_horizontal"},
        {"aim_speed", "vplus/aim_speed"},
        {"invert_x", "vplus/invert_x"},
        {"invert_y", "vplus/invert_y"},
        {"local_zoom", "vplus/zoom"},
        {"show_line", "vplus/line_enabled"},
        {"corner", "vplus/position"},
        {"rates", "vplus/rates"},
        {"received", "vplus/received"},
        {"low", "vplus/low"},
        {"host", "vplus/host"},
        {"network", "vplus/network"},
        {"decode", "vplus/decode"},
        {"use_wheel", "vplus/trigger"},
        {"north", "vplus/north", "wheel_direction"},
        {"east", "vplus/east", "wheel_direction"},
        {"south", "vplus/south", "wheel_direction"},
        {"west", "vplus/west", "wheel_direction"},
    });
}
} // namespace option_help
#endif
