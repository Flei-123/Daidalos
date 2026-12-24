/* dai_environment.h - what surrounds a scene: sky, air, and how bright the
 * picture is taken (docs/LIGHTING.md).
 *
 * One line of text on one node of the scene (the "environment" property), e.g.
 * "sky=0.02,0.03,0.06 ambient=0.4 exposure=1.2". The sun is a light node; a
 * scene that describes its environment and has none is lit without a sun.
 */
#ifndef DAI_ENVIRONMENT_H
#define DAI_ENVIRONMENT_H

#include "daidalos.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_environment {
    dai_vec3 sky, ground;      /* light from straight above and below, linear  */
    float    ambient;          /* both times this                              */
    float    exposure;
    float    shadow_extent;    /* metres around the camera the sun shadows     */
    float    fog;              /* density per metre, 0 = clear air             */
    dai_vec3 fog_color;
} dai_environment;

/* A clear day: what a scene without an "environment" is shown in. */
DAI_API dai_environment dai_environment_default(void);

/* "name=value" pairs separated by spaces, colours as r,g,b; what is not named
 * keeps its value. Returns 0 and writes a message to `err` when a pair is not
 * understood; `env` is then unchanged. */
DAI_API int dai_environment_parse(const char *text, dai_environment *env, char *err, size_t err_size);

#ifdef __cplusplus
}
#endif

#endif
