/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCORCHED_MOTION_H
#define SCORCHED_MOTION_H

/* The 1.06 clock advances by 12 units per second. Take the observed
 * 30 Hz behaviour as the reference for incremental rotations. Never
 * amplify an impulse on a slow frame or try to catch up a pause. */
static inline float sc_motion_angle(float angle,float dt){
    return dt>=0.f&&dt<0.4f?angle*(dt*2.5f):angle;
}
#endif
