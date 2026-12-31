/* Vehicles: a chassis body on wheels with suspension, tyres, engine and gears.
 *
 * A vehicle drives along the -Z axis of its chassis, the direction a camera
 * looks in. The grip comes from the surface of whatever a wheel stands on
 * (dai_surface::tire_grip and friction_rolling). */
#ifndef DAI_VEHICLE_H
#define DAI_VEHICLE_H

#include "daidalos.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAI_MAX_WHEELS 8

typedef uint32_t dai_vehicle;
#define DAI_INVALID_VEHICLE 0u

typedef struct dai_wheel_desc {
    dai_vec3 position;     /* wheel centre at rest, relative to the chassis body */
    float    radius;       /* 0 -> 0.35 m                                        */
    float    width;        /* 0 -> 0.25 m                                        */
    float    max_steer;    /* degrees at full steering, 0 = not steered          */
    int      driven;
    int      handbrake;    /* 1 = the handbrake holds this wheel                 */
} dai_wheel_desc;

typedef struct dai_vehicle_desc {
    dai_body       chassis;
    uint32_t       wheel_count;
    dai_wheel_desc wheels[DAI_MAX_WHEELS];
    float          engine_torque;          /* N*m, 0 -> 500                     */
    float          brake_torque;           /* N*m per wheel, 0 -> 2000          */
    float          suspension_travel;      /* m, 0 -> 0.3                       */
    float          suspension_frequency;   /* Hz, 0 -> 1.6                      */
    float          suspension_damping;     /* 1 = critical, 0 -> 0.6            */
    float          anti_roll;              /* N/m across each axle, 0 = none    */
    float          tire_grip;              /* a tyre holds up to this times its load on
                                              grip 1 (dry asphalt), 0 -> 1.3    */
    float          tire_slide;             /* and pushes with this while it slides, 0 -> 0.9 */
    int            anti_lock;              /* the brake never locks a wheel that has grip */
    int            traction;               /* the engine never spins one                  */
} dai_vehicle_desc;

/* Held until the next call. */
typedef struct dai_vehicle_input {
    float throttle;    /* -1..1, negative selects reverse once the car stands */
    float steer;       /* -1..1, positive turns right                         */
    float brake;       /* 0..1                                                */
    float handbrake;   /* 0..1                                                */
} dai_vehicle_input;

typedef struct dai_vehicle_state {
    float    speed;        /* m/s forwards, negative backwards */
    float    engine_rpm;
    int      gear;         /* -1 reverse                       */
    uint32_t wheel_count;
} dai_vehicle_state;

typedef struct dai_wheel_state {
    int      contact;
    int      sliding;
    dai_vec3 position;     /* wheel centre, world                               */
    dai_quat rotation;     /* chassis, steering and rolling, world              */
    float    load;         /* N                                                 */
    float    slip;         /* m/s between tyre and ground along the wheel       */
    float    side_slip;    /* m/s the tyre moves sideways, positive to its right */
    float    radius;       /* m                                                 */
    float    travel;       /* m the spring is pressed in from hanging free      */
    dai_body ground;       /* what it stands on; DAI_INVALID_BODY in the air and on the land */
} dai_wheel_state;

/* The chassis must be a dynamic body. Destroying it destroys the vehicle. */
DAI_API dai_vehicle dai_vehicle_create(dai_world *w, const dai_vehicle_desc *desc);
DAI_API dai_result  dai_vehicle_destroy(dai_world *w, dai_vehicle v);
DAI_API dai_result  dai_vehicle_drive(dai_world *w, dai_vehicle v, const dai_vehicle_input *input);
DAI_API dai_result  dai_vehicle_get_state(dai_world *w, dai_vehicle v, dai_vehicle_state *out);
DAI_API dai_result  dai_vehicle_get_wheel(dai_world *w, dai_vehicle v, uint32_t wheel, dai_wheel_state *out);

#ifdef __cplusplus
}
#endif
#endif
