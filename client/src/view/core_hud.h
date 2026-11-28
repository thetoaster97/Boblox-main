#pragma once

#include <algorithm>
#include <string>
#include <variant>
#include <vector>

#include "gui/gui_layout.h"
#include "instance/instance.h"

namespace rbxclient {

inline void append_core_hud(std::vector<GuiDrawCommand>* out,
                            const rbx::Instance* root, int win_w, int win_h) {
    if (!out || !root || win_w <= 0 || win_h <= 0)
        return;
    const rbx::Instance* players = root->find_first_child_of_class("Players");
    if (!players)
        return;

    std::vector<std::string> names;
    for (const auto& child : players->children()) {
        if (child && child->is_a("Player") && !child->destroyed())
            names.push_back(child->name());
    }
    std::sort(names.begin(), names.end());

    double local_health = -1.0;
    double local_max = 100.0;
    std::string local_name;
    {
        rbx::Variant lp;
        if (players->get_prop("LocalPlayer", lp)) {
            if (const auto* p = std::get_if<rbx::Instance*>(&lp)) {
                const rbx::Instance* player = *p;
                if (player) {
                    local_name = player->name();
                    rbx::Variant ch;
                    if (player->get_prop("Character", ch)) {
                        if (const auto* c = std::get_if<rbx::Instance*>(&ch)) {
                            const rbx::Instance* hum =
                                *c ? (*c)->find_first_child_of_class("Humanoid")
                                   : nullptr;
                            if (hum) {
                                rbx::Variant h;
                                if (hum->get_prop("Health", h))
                                    if (const auto* d = std::get_if<double>(&h))
                                        local_health = *d;
                                if (hum->get_prop("MaxHealth", h))
                                    if (const auto* d = std::get_if<double>(&h))
                                        local_max = std::max(1.0, *d);
                            }
                        }
                    }
                }
            }
        }
    }

    const double panel_w = 200.0;
    const double row_h = 22.0;
    const double margin = 10.0;
    const size_t max_rows = 24;
    const size_t rows = std::min(names.size(), max_rows);
    double y = margin;
    const double x = double(win_w) - panel_w - margin;

    if (rows > 0) {
        GuiDrawCommand bg;
        bg.kind = GuiKind::Rect;
        bg.x = x;
        bg.y = y;
        bg.w = panel_w;
        bg.h = row_h * double(rows) + 6.0;
        bg.background = rbx::Color3{0.0, 0.0, 0.0};
        bg.background_alpha = 0.45;
        bg.corner_radius = 6.0;
        out->push_back(bg);
        for (size_t i = 0; i < rows; ++i) {
            GuiDrawCommand t;
            t.kind = GuiKind::Text;
            t.x = x + 8.0;
            t.y = y + 3.0 + row_h * double(i);
            t.w = panel_w - 16.0;
            t.h = row_h;
            t.text = names[i];
            t.text_size = 15.0;
            t.h_align = 0;
            t.v_align = 1;
            t.text_color = names[i] == local_name ? rbx::Color3{1.0, 0.95, 0.5}
                                                  : rbx::Color3{1.0, 1.0, 1.0};
            out->push_back(t);
        }
        y += bg.h + 8.0;
    }

    if (local_health >= 0.0) {
        const double frac = std::clamp(local_health / local_max, 0.0, 1.0);
        GuiDrawCommand back;
        back.kind = GuiKind::Rect;
        back.x = x;
        back.y = y;
        back.w = panel_w;
        back.h = 18.0;
        back.background = rbx::Color3{0.0, 0.0, 0.0};
        back.background_alpha = 0.55;
        back.corner_radius = 5.0;
        out->push_back(back);
        GuiDrawCommand fill = back;
        fill.x += 2.0;
        fill.y += 2.0;
        fill.w = std::max(0.0, (panel_w - 4.0) * frac);
        fill.h = 14.0;
        fill.background = frac > 0.5 ? rbx::Color3{0.30, 0.85, 0.35}
                          : frac > 0.25 ? rbx::Color3{0.95, 0.75, 0.2}
                                        : rbx::Color3{0.9, 0.25, 0.2};
        fill.background_alpha = 1.0;
        fill.corner_radius = 4.0;
        if (fill.w > 0.0)
            out->push_back(fill);
    }
}

} // namespace rbxclient
