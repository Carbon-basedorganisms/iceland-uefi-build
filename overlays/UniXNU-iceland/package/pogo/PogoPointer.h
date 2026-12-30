// SPDX-License-Identifier: BSD-2-Clause-Patent
// OPD2513 dock, relative HID report 4: buttons, delta X, delta Y, vertical wheel, horizontal AC Pan.
#pragma once
#include <stdint.h>
#include "PogoSwipe.h"
extern "C" int iceland_pogo_pointer(const uint8_t *report);
extern "C" void iceland_mtp_feed(uint16_t mask, const uint16_t x[10], const uint16_t y[10]);
extern "C" bool iceland_mtp_active(void);
struct PogoPointer {
    PogoSwipe continuous;
    int x = 0, y = 0, wheel = 0, pan = 0;
    int swipeX = 0, swipeY = 0;
    bool swipeDone = false;
    uint8_t swipeKey = 0;
    unsigned swipes = 0, scrolls = 0;
    unsigned mask = 0, fingers = 0, accepted = 0, errors = 0;
    unsigned multiFrames = 0, multiLifts = 0, multiSkipped = 0;
    uint8_t buttons = 0;
    bool secondaryPress = false;
    bool multiFed = false, nativeStroke = false;
    bool tapArmed = false;
    uint8_t tapMaxFingers = 0;
    uint64_t tapStartMs = 0;
    int tapStartX = 0, tapStartY = 0, tapTravel = 0;
    uint8_t tapReleaseBtn = 0;
    uint64_t tapReleaseAt = 0;
    unsigned taps = 0;
    static int iabs(int v) { return v < 0 ? -v : v; }
    static uint8_t axis(int n) {
        return static_cast<uint8_t>(n < -127 ? -127 : n > 127 ? 127 : n);
    }
    void flushTapRelease() {
        if (!tapReleaseBtn) return;
        const uint8_t up[] = {4, 0, 0, 0, 0, 0};
        if (!iceland_pogo_pointer(up)) { buttons = 0; ++accepted; }
        else ++errors;
        tapReleaseBtn = 0;
        tapReleaseAt = 0;
    }
    void tick(uint64_t now) {
        if (tapReleaseBtn && now >= tapReleaseAt) flushTapRelease();
    }
    void feed(const uint8_t *payload, unsigned bytes, bool keyHeld=false, uint64_t now=0) {
        swipeKey = 0;
        if (!payload || bytes < 2) return;
        unsigned count = payload[bytes-2];
        if (count > 5 || bytes < count*5 + 2) return;
        unsigned ids = 0, active = 0;
        int cx = 0, cy = 0;
        uint16_t tx[10] = {}, ty[10] = {};
        for (unsigned i = 0; i < count; ++i) {
            auto *p = payload + 5*i;
            if ((p[0] & 3) != 3) continue;
            const unsigned id = p[0] >> 4;
            if (id >= 10) return;
            const unsigned bit = 1u << id;
            int px = p[1] | (p[2] << 8), py = p[3] | (p[4] << 8);
            if (px > 2560 || py > 1440 || (ids & bit)) return;
            ids |= bit;
            ++active;
            cx += px;
            cy += py;
            // The cover reports 2560x1440; MTCompactV7 uses 16-bit logical units.
            tx[id] = static_cast<uint16_t>((static_cast<unsigned>(px) * 32767u + 1280u) / 2560u);
            ty[id] = static_cast<uint16_t>((static_cast<unsigned>(py) * 32767u + 720u) / 1440u);
        }
        if (active) { cx /= active; cy /= active; }
        // Change routing only between strokes. Release the final native contact
        // even if the user-space bounds monitor exits during the stroke.
        if (!fingers) nativeStroke = iceland_mtp_active();
        const bool native = nativeStroke;
        if (native) {
            if (active >= 2) {
                iceland_mtp_feed(static_cast<uint16_t>(ids), tx, ty);
                multiFed = true;
                ++multiFrames;
            } else if (multiFed) {
                iceland_mtp_feed(0, nullptr, nullptr);
                multiFed = false;
                ++multiLifts;
            }
        } else if (active >= 2) {
            ++multiFrames;
        }
        int dx = 0, dy = 0, scroll = 0, horizontal = 0;
        const uint8_t physical = payload[bytes-1] & 3;
        if (tapReleaseBtn && (active > 0 || physical || (now && now >= tapReleaseAt))) flushTapRelease();
        // The dock's clickpad reports a primary switch. Decide on the down
        // edge so changing finger count cannot turn a drag into a right click.
        if (physical != 1) secondaryPress = false;
        else if (!buttons) secondaryPress = active == 2;
        const uint8_t next = secondaryPress ? 2 : physical;
        // A new contact set has a different centroid. Never integrate a jump
        // as motion. Require a full lift to re-arm after a desktop gesture.
        if (!active) swipeDone = false;
        if (active != fingers || ids != mask || next || buttons) {
            swipeX = cx; swipeY = cy;
            pan = wheel = 0;
        }
        const bool same = active == fingers && ids == mask;
        const bool tracking = continuous.consume;
        const bool used = continuous.update(active, same,
            keyHeld || native || next || buttons || swipeDone,
            cx-swipeX, cy-swipeY, cx-x, cy-y);
        if (used && !tracking) ++swipes;
        if (!fingers && active > 0) {
            if (!keyHeld && !physical && !buttons && now != 0 && active <= 2) {
                tapArmed = true; tapMaxFingers = static_cast<uint8_t>(active);
                tapStartMs = now; tapStartX = cx; tapStartY = cy; tapTravel = 0;
            } else {
                tapArmed = false; tapMaxFingers = 0;
            }
        }
        if (active > 0 && tapArmed) {
            if (keyHeld || physical || buttons || active > 2 || used || swipeDone ||
                (now > tapStartMs && (now - tapStartMs) > 240)) {
                tapArmed = false; tapMaxFingers = 0;
            } else {
                if (active > tapMaxFingers) {
                    if (now >= tapStartMs && (now - tapStartMs) <= 80) {
                        tapMaxFingers = 2; tapStartX = cx; tapStartY = cy;
                    } else {
                        tapArmed = false; tapMaxFingers = 0;
                    }
                }
                if (tapArmed && same) {
                    tapTravel += iabs(cx - x) + iabs(cy - y);
                    if (tapTravel > 90 || iabs(cx - tapStartX) > 70 || iabs(cy - tapStartY) > 70) {
                        tapArmed = false; tapMaxFingers = 0;
                    }
                }
            }
        }
        if (!used && same) {
            if (active == 1) { dx = cx-x; dy = cy-y; }
            if (!native && !swipeDone && !next && !buttons) {
                if (active == 2) {
                    wheel += y - cy; pan += cx - x;
                    // macOS accelerates relative wheel events. Keep sub-tick
                    // travel until the next report, with independent X/Y scales.
                    constexpr int verticalStep = 72, horizontalStep = 36;
                    scroll = wheel / verticalStep; horizontal = pan / horizontalStep;
                    wheel %= verticalStep; pan %= horizontalStep;
                    if (scroll || horizontal) { ++scrolls; tapArmed = false; tapMaxFingers = 0; }
                } else if (active == 3 || active == 4) {
                    int sx = cx - swipeX, sy = cy - swipeY;
                    int ax = sx < 0 ? -sx : sx, ay = sy < 0 ? -sy : sy;
                    // Control + arrows. Finger movement to the left shows
                    // the next Space on the right, matching natural swipes.
                    if (ax >= 240 && ax * 2 >= ay * 3) swipeKey = sx < 0 ? 0x4f : 0x50;
                    if (ay >= 180 && ay * 2 >= ax * 3) swipeKey = sy < 0 ? 0x52 : 0x51;
                    if (swipeKey) { swipeDone = true; ++swipes; }
                }
            }
        }
        bool fireTap = false;
        uint8_t tapBtn = 0;
        if (fingers > 0 && active == 0) {
            fireTap = tapArmed && !keyHeld && !physical && !buttons &&
                      now >= tapStartMs && (now - tapStartMs) <= 240 &&
                      (tapMaxFingers == 1 || (tapMaxFingers == 2 && !native));
            tapBtn = (tapMaxFingers == 2) ? 2u : 1u;
            tapArmed = false; tapMaxFingers = 0;
        }
        x = cx; y = cy; mask = ids; fingers = active;
        if (fireTap) {
            const uint8_t tapDown[] = {4, tapBtn, 0, 0, 0, 0};
            if (!iceland_pogo_pointer(tapDown)) {
                buttons = tapBtn; ++accepted; ++taps;
                tapReleaseBtn = tapBtn; tapReleaseAt = now + 18;
            } else {
                ++errors;
            }
            return;
        }
        if (!dx && !dy && !scroll && !horizontal && next == buttons) return;
        const uint8_t report[] = {4, next, axis(dx), axis(dy), axis(scroll), axis(horizontal)};
        if (!iceland_pogo_pointer(report)) { buttons = next; ++accepted; }
        else ++errors;
    }
    void release() {
        tapArmed = false; tapMaxFingers = 0;
        flushTapRelease();
        continuous.stop(true);
        const uint8_t up[2] = {};
        feed(up, 2);
    }
};
