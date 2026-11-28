#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

#include "view/view.h"

namespace rbxclient {

namespace char_anim_detail {

struct State {
    bool init = false;
    double x = 0.0;
    double z = 0.0;
    double speed = 0.0;
    double phase = 0.0;
    double amp = 0.0;
};

struct Vec {
    double x, y, z;
};

inline Vec rotate(const Vec& v, const Vec& a, double c, double s) {
    const double dot = a.x * v.x + a.y * v.y + a.z * v.z;
    const Vec cr{a.y * v.z - a.z * v.y, a.z * v.x - a.x * v.z,
                 a.x * v.y - a.y * v.x};
    const double k = dot * (1.0 - c);
    return {v.x * c + cr.x * s + a.x * k, v.y * c + cr.y * s + a.y * k,
            v.z * c + cr.z * s + a.z * k};
}

struct Chain {
    const char* names[3];
    double sign;
    double gain;
};

inline const Chain* chains(size_t* count) {
    static const Chain list[] = {
        {{"Left Leg", "", ""}, -1.0, 0.9},
        {{"Right Leg", "", ""}, 1.0, 0.9},
        {{"Left Arm", "", ""}, 1.0, 0.7},
        {{"Right Arm", "", ""}, -1.0, 0.7},
        {{"LeftUpperLeg", "LeftLowerLeg", "LeftFoot"}, -1.0, 0.9},
        {{"RightUpperLeg", "RightLowerLeg", "RightFoot"}, 1.0, 0.9},
        {{"LeftUpperArm", "LeftLowerArm", "LeftHand"}, 1.0, 0.7},
        {{"RightUpperArm", "RightLowerArm", "RightHand"}, -1.0, 0.7},
    };
    *count = sizeof(list) / sizeof(list[0]);
    return list;
}

} // namespace char_anim_detail

inline void animateCharacters(std::vector<ViewBox>& boxes, double dt) {
    using namespace char_anim_detail;
    static std::unordered_map<const void*, State> states;
    if (!(dt > 0.0))
        return;
    dt = std::min(dt, 0.25);

    std::unordered_map<const void*, std::vector<size_t>> groups;
    for (size_t i = 0; i < boxes.size(); ++i)
        if (boxes[i].character)
            groups[boxes[i].character].push_back(i);

    size_t chain_count = 0;
    const Chain* chain_list = chains(&chain_count);

    for (auto& entry : groups) {
        const std::vector<size_t>& idx = entry.second;
        long root = -1;
        for (size_t i : idx) {
            if (boxes[i].name == "HumanoidRootPart") {
                root = long(i);
                break;
            }
        }
        if (root < 0)
            continue;
        const ViewBox& rb = boxes[size_t(root)];
        if (!std::isfinite(rb.px) || !std::isfinite(rb.pz))
            continue;

        State& st = states[entry.first];
        double inst = 0.0;
        if (st.init) {
            const double dx = rb.px - st.x;
            const double dz = rb.pz - st.z;
            inst = std::sqrt(dx * dx + dz * dz) / dt;
            if (inst > 90.0)
                inst = 0.0;
        }
        st.init = true;
        st.x = rb.px;
        st.z = rb.pz;
        st.speed += (inst - st.speed) * (1.0 - std::exp(-dt * 3.0));
        const double target = std::clamp(st.speed / 14.0, 0.0, 1.0);
        st.amp += (target - st.amp) * (1.0 - std::exp(-dt * 8.0));
        st.phase += st.speed * dt * 0.62;
        if (st.amp < 0.03)
            continue;

        Vec axis{rb.r00, rb.r10, rb.r20};
        const double len = std::sqrt(axis.x * axis.x + axis.y * axis.y +
                                     axis.z * axis.z);
        if (len < 1e-6)
            continue;
        axis = {axis.x / len, axis.y / len, axis.z / len};
        const double swing = std::sin(st.phase) * st.amp;

        for (size_t c = 0; c < chain_count; ++c) {
            const Chain& ch = chain_list[c];
            std::vector<size_t> members;
            for (const char* nm : ch.names) {
                if (!*nm)
                    continue;
                for (size_t i : idx) {
                    if (boxes[i].name == nm) {
                        members.push_back(i);
                        break;
                    }
                }
            }
            if (members.empty())
                continue;
            const ViewBox& top = boxes[members.front()];
            const Vec pivot{top.px + top.r01 * top.sy * 0.5,
                            top.py + top.r11 * top.sy * 0.5,
                            top.pz + top.r21 * top.sy * 0.5};
            const double angle = ch.sign * ch.gain * swing;
            const double cs = std::cos(angle);
            const double sn = std::sin(angle);
            for (size_t i : members) {
                ViewBox& b = boxes[i];
                const Vec rel = rotate({b.px - pivot.x, b.py - pivot.y,
                                        b.pz - pivot.z}, axis, cs, sn);
                b.px = pivot.x + rel.x;
                b.py = pivot.y + rel.y;
                b.pz = pivot.z + rel.z;
                const Vec c0 = rotate({b.r00, b.r10, b.r20}, axis, cs, sn);
                const Vec c1 = rotate({b.r01, b.r11, b.r21}, axis, cs, sn);
                const Vec c2 = rotate({b.r02, b.r12, b.r22}, axis, cs, sn);
                b.r00 = c0.x;
                b.r10 = c0.y;
                b.r20 = c0.z;
                b.r01 = c1.x;
                b.r11 = c1.y;
                b.r21 = c1.z;
                b.r02 = c2.x;
                b.r12 = c2.y;
                b.r22 = c2.z;
            }
        }
    }

    if (states.size() > 512) {
        for (auto it = states.begin(); it != states.end();) {
            if (!groups.count(it->first))
                it = states.erase(it);
            else
                ++it;
        }
    }
}

} // namespace rbxclient
