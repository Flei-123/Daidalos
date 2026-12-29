// Finds what a ray meets with the graphics card's own units (VK_KHR_ray_query). Their
// structure is made of gRayTriangles, mesh by mesh (src/rhi_vulkan_ray_units.cpp).
#extension GL_EXT_ray_query : require

layout(set = 2, binding = 7) uniform accelerationStructureEXT uRayScene;

const uint  EVERYTHING = 1u, CASTERS = 2u;      // the bits of RayMask there
const float FARTHEST = 1e16;                    // MISSED is further than the units go

RayHit ray_met(int instance, int triangle, vec2 at, float dist) {
    return RayHit(dist, uint(instance), gRayInstances.items[instance].first_triangle + uint(triangle), at);
}

RayHit walk_scene(vec3 from, vec3 dir, float reach, bool shadow) {
    uint flags = shadow ? gl_RayFlagsTerminateOnFirstHitEXT
               : two_sided_rays ? gl_RayFlagsNoneEXT : gl_RayFlagsCullBackFacingTrianglesEXT;
    rayQueryEXT q;
    rayQueryInitializeEXT(q, uRayScene, flags, shadow ? CASTERS : EVERYTHING, from, 0.0, dir, min(reach, FARTHEST));
    while (rayQueryProceedEXT(q)) {     // it only asks about what may have holes
        // Asked for by name although nothing else comes up: Mesa's software driver reads the
        // instance of rays that have already ended otherwise, and crashes.
        if (rayQueryGetIntersectionTypeEXT(q, false) != gl_RayQueryCandidateIntersectionTriangleEXT) continue;
        RayHit met = ray_met(rayQueryGetIntersectionInstanceCustomIndexEXT(q, false),
                             rayQueryGetIntersectionPrimitiveIndexEXT(q, false),
                             rayQueryGetIntersectionBarycentricsEXT(q, false), rayQueryGetIntersectionTEXT(q, false));
        if (!ray_hole(met)) rayQueryConfirmIntersectionEXT(q);
    }
    if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT)
        return RayHit(reach, NOBODY, 0u, vec2(0.0));
    return ray_met(rayQueryGetIntersectionInstanceCustomIndexEXT(q, true),
                   rayQueryGetIntersectionPrimitiveIndexEXT(q, true),
                   rayQueryGetIntersectionBarycentricsEXT(q, true), rayQueryGetIntersectionTEXT(q, true));
}
