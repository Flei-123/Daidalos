// Every fine slider in one place. A new one is a line here.
#include "sliders.hpp"

namespace daihuman {

const std::vector<Slider> &face_sliders() {
    static const std::vector<Slider> all = {
        { "face_width", "head/head-scale-horiz-decr", "head/head-scale-horiz-incr", "narrow to wide head" },
        { "face_length", "head/head-scale-vert-decr", "head/head-scale-vert-incr", "short to long head" },
        { "face_depth", "head/head-scale-depth-decr", "head/head-scale-depth-incr", "flat to deep head, seen from the side" },
        { "back_of_head", "head/head-back-scale-depth-decr", "head/head-back-scale-depth-incr", "flat to round back of the head" },
        { "face_fat", "head/head-fat-decr", "head/head-fat-incr", "gaunt to chubby" },
        { "face_age", "head/head-age-decr", "head/head-age-incr", "a face younger or older than its body" },
        { "round", "", "head/head-round", "round face" },
        { "oval", "", "head/head-oval", "oval face" },
        { "square", "", "head/head-square", "square face" },
        { "rectangular", "", "head/head-rectangular", "long square face" },
        { "diamond", "", "head/head-diamond", "widest at the cheekbones" },
        { "triangular", "", "head/head-triangular", "widest at the jaw" },
        { "heart", "", "head/head-invertedtriangular", "widest at the forehead" },

        { "forehead_height", "forehead/forehead-scale-vert-decr", "forehead/forehead-scale-vert-incr", "low to high" },
        { "forehead_bulge", "forehead/forehead-trans-backward", "forehead/forehead-trans-forward", "receding to bulging" },
        { "forehead_round", "forehead/forehead-nubian-decr", "forehead/forehead-nubian-incr", "flat to domed" },
        { "temples", "forehead/forehead-temple-decr", "forehead/forehead-temple-incr", "hollow to full" },

        { "brow_angle", "eyebrows/eyebrows-angle-down", "eyebrows/eyebrows-angle-up", "outer ends down or up" },
        { "brow_height", "eyebrows/eyebrows-trans-down", "eyebrows/eyebrows-trans-up", "low to high" },
        { "brow_ridge", "eyebrows/eyebrows-trans-backward", "eyebrows/eyebrows-trans-forward", "smooth to heavy ridge" },

        { "eye_size", "eyes/@-eye-scale-decr", "eyes/@-eye-scale-incr", "small to large" },
        { "eye_distance", "eyes/@-eye-trans-in", "eyes/@-eye-trans-out", "close set to wide set" },
        { "eye_height", "eyes/@-eye-trans-down", "eyes/@-eye-trans-up", "low to high in the face" },
        { "eye_open_inner", "eyes/@-eye-height1-decr", "eyes/@-eye-height1-incr", "opening at the inner third" },
        { "eye_open", "eyes/@-eye-height2-decr", "eyes/@-eye-height2-incr", "narrow to wide open" },
        { "eye_open_outer", "eyes/@-eye-height3-decr", "eyes/@-eye-height3-incr", "opening at the outer third" },
        { "eye_inner_corner", "eyes/@-eye-corner1-down", "eyes/@-eye-corner1-up", "inner corners down or up" },
        { "eye_slant", "eyes/@-eye-corner2-down", "eyes/@-eye-corner2-up", "outer corners down or up" },
        { "eye_bags", "eyes/@-eye-bag-decr", "eyes/@-eye-bag-incr", "smooth to heavy bags: tired, old" },
        { "eye_bag_depth", "eyes/@-eye-bag-in", "eyes/@-eye-bag-out", "sunken to swollen below the eyes" },
        { "eye_fold", "eyes/@-eye-eyefold-concave", "eyes/@-eye-eyefold-convex", "hollow to full upper lid" },
        { "eye_fold_height", "eyes/@-eye-eyefold-down", "eyes/@-eye-eyefold-up", "drooping to raised lid fold" },
        { "eye_fold_angle", "eyes/@-eye-eyefold-angle-down", "eyes/@-eye-eyefold-angle-up", "lid fold droops outside or inside" },
        { "epicanthus", "eyes/@-eye-epicanthus-in", "eyes/@-eye-epicanthus-out", "fold over the inner corner" },
        { "eye_depth", "eyes/@-eye-push1-in", "eyes/@-eye-push1-out", "deep set to protruding lids" },

        { "nose_size", "nose/nose-volume-decr", "nose/nose-volume-incr", "small to big" },
        { "nose_width", "nose/nose-scale-horiz-decr", "nose/nose-scale-horiz-incr", "narrow to wide" },
        { "nose_length", "nose/nose-scale-vert-decr", "nose/nose-scale-vert-incr", "short to long" },
        { "nose_depth", "nose/nose-scale-depth-decr", "nose/nose-scale-depth-incr", "flat to prominent" },
        { "nose_bridge", "nose/nose-width1-decr", "nose/nose-width1-incr", "narrow to wide between the eyes" },
        { "nose_middle", "nose/nose-width2-decr", "nose/nose-width2-incr", "narrow to wide in the middle" },
        { "nose_wings", "nose/nose-width3-decr", "nose/nose-width3-incr", "narrow to wide at the nostrils" },
        { "nose_hump", "nose/nose-hump-decr", "nose/nose-hump-incr", "a bump on the bridge" },
        { "nose_curve", "nose/nose-curve-concave", "nose/nose-curve-convex", "saddle to hooked" },
        { "nose_root", "nose/nose-greek-decr", "nose/nose-greek-incr", "deep to straight root" },
        { "nose_bent", "nose/nose-compression-compress", "nose/nose-compression-uncompress", "squashed to stretched" },
        { "nose_tip", "nose/nose-point-down", "nose/nose-point-up", "drooping to upturned" },
        { "nose_tip_width", "nose/nose-point-width-decr", "nose/nose-point-width-incr", "pointed to bulbous" },
        { "nose_base", "nose/nose-base-down", "nose/nose-base-up", "low to high base" },
        { "nose_septum", "nose/nose-septumangle-decr", "nose/nose-septumangle-incr", "angle of the septum" },
        { "nostrils", "nose/nose-nostrils-width-decr", "nose/nose-nostrils-width-incr", "narrow to wide nostrils" },
        { "nostril_angle", "nose/nose-nostrils-angle-down", "nose/nose-nostrils-angle-up", "nostrils down or up" },
        { "nose_flare", "nose/nose-flaring-decr", "nose/nose-flaring-incr", "tight to flaring" },

        { "mouth_width", "mouth/mouth-scale-horiz-decr", "mouth/mouth-scale-horiz-incr", "narrow to wide" },
        { "mouth_height", "mouth/mouth-trans-down", "mouth/mouth-trans-up", "low to high in the face" },
        { "mouth_depth", "mouth/mouth-trans-backward", "mouth/mouth-trans-forward", "set back to protruding" },
        { "mouth_corners", "mouth/mouth-angles-down", "mouth/mouth-angles-up", "corners down or up at rest" },
        { "lips", "mouth/mouth-scale-vert-decr", "mouth/mouth-scale-vert-incr", "thin to full" },
        { "upper_lip", "mouth/mouth-upperlip-volume-decr", "mouth/mouth-upperlip-volume-incr", "flat to full" },
        { "lower_lip", "mouth/mouth-lowerlip-volume-decr", "mouth/mouth-lowerlip-volume-incr", "flat to full" },
        { "upper_lip_height", "mouth/mouth-upperlip-height-decr", "mouth/mouth-upperlip-height-incr", "thin to tall" },
        { "lower_lip_height", "mouth/mouth-lowerlip-height-decr", "mouth/mouth-lowerlip-height-incr", "thin to tall" },
        { "cupids_bow", "mouth/mouth-cupidsbow-decr", "mouth/mouth-cupidsbow-incr", "straight to curved upper lip" },
        { "philtrum", "mouth/mouth-philtrum-volume-decr", "mouth/mouth-philtrum-volume-incr", "groove below the nose" },
        { "laugh_lines", "mouth/mouth-laugh-lines-out", "mouth/mouth-laugh-lines-in", "smooth to deep folds from nose to mouth" },
        { "dimples", "mouth/mouth-dimples-out", "mouth/mouth-dimples-in", "none to deep" },

        { "cheeks", "cheek/@-cheek-volume-decr", "cheek/@-cheek-volume-incr", "hollow to full" },
        { "cheek_hollow", "cheek/@-cheek-inner-incr", "cheek/@-cheek-inner-decr", "full to hollow beside the mouth" },
        { "cheekbones", "cheek/@-cheek-bones-decr", "cheek/@-cheek-bones-incr", "flat to high" },
        { "cheek_height", "cheek/@-cheek-trans-down", "cheek/@-cheek-trans-up", "low to high" },

        { "jaw", "chin/chin-bones-decr", "chin/chin-bones-incr", "soft to angular" },
        { "jaw_drop", "chin/chin-jaw-drop-decr", "chin/chin-jaw-drop-incr", "firm to sagging jaw line" },
        { "chin_width", "chin/chin-width-decr", "chin/chin-width-incr", "pointed to broad" },
        { "chin_height", "chin/chin-height-decr", "chin/chin-height-incr", "short to long" },
        { "chin_out", "chin/chin-prominent-decr", "chin/chin-prominent-incr", "receding to prominent" },
        { "chin_cleft", "chin/chin-cleft-decr", "chin/chin-cleft-incr", "smooth to split" },
        { "underbite", "chin/chin-prognathism-decr", "chin/chin-prognathism-incr", "overbite to underbite" },
        { "double_chin", "neck/neck-double-decr", "neck/neck-double-incr", "tight to double" },

        { "ear_size", "ears/@-ear-scale-decr", "ears/@-ear-scale-incr", "small to large" },
        { "ears_out", "ears/@-ear-wing-decr", "ears/@-ear-wing-incr", "close to the head to sticking out" },
        { "ear_lobes", "ears/@-ear-lobe-decr", "ears/@-ear-lobe-incr", "small to large lobes" },
        { "ears_pointed", "", "ears/@-ear-shape-pointed", "elf ears" },
    };
    return all;
}

const std::vector<Slider> &body_sliders() {
    static const std::vector<Slider> all = {
        { "shoulders", "measure/measure-shoulder-dist-decr", "measure/measure-shoulder-dist-incr", "narrow to broad" },
        { "chest", "torso/torso-scale-depth-decr", "torso/torso-scale-depth-incr", "flat to deep" },
        { "chest_muscle", "torso/torso-muscle-pectoral-decr", "torso/torso-muscle-pectoral-incr", "flat to strong" },
        { "back_muscle", "torso/torso-muscle-dorsi-decr", "torso/torso-muscle-dorsi-incr", "flat to strong" },
        { "v_shape", "torso/torso-vshape-decr", "torso/torso-vshape-incr", "straight to v shaped torso" },
        { "torso_width", "torso/torso-scale-horiz-decr", "torso/torso-scale-horiz-incr", "narrow to wide" },
        { "torso_length", "torso/torso-scale-vert-decr", "torso/torso-scale-vert-incr", "short to long" },
        { "belly", "stomach/stomach-tone-incr", "stomach/stomach-tone-decr", "flat to round" },
        { "belly_out", "", "stomach/stomach-pregnant-incr", "a belly that sticks out" },
        { "waist", "measure/measure-waist-circ-decr", "measure/measure-waist-circ-incr", "slim to thick" },
        { "hips", "hip/hip-scale-horiz-decr", "hip/hip-scale-horiz-incr", "narrow to wide" },
        { "seat", "buttocks/buttocks-volume-decr", "buttocks/buttocks-volume-incr", "flat to full" },
        { "neck_width", "neck/neck-scale-horiz-decr", "neck/neck-scale-horiz-incr", "thin to bull neck" },
        { "neck_length", "neck/neck-scale-vert-decr", "neck/neck-scale-vert-incr", "short to long" },
        { "neck_forward", "neck/neck-trans-backward", "neck/neck-trans-forward", "upright to head pushed forward" },
        { "upper_arms", "armslegs/@-upperarm-muscle-decr", "armslegs/@-upperarm-muscle-incr", "thin to strong" },
        { "forearms", "armslegs/@-lowerarm-muscle-decr", "armslegs/@-lowerarm-muscle-incr", "thin to strong" },
        { "arm_length", "armslegs/@-lowerarm-scale-vert-decr", "armslegs/@-lowerarm-scale-vert-incr", "short to long forearms" },
        { "hands", "armslegs/@-hand-scale-decr", "armslegs/@-hand-scale-incr", "small to large" },
        { "finger_length", "armslegs/@-hand-fingers-length-decr", "armslegs/@-hand-fingers-length-incr", "short to long" },
        { "finger_width", "armslegs/@-hand-fingers-diameter-decr", "armslegs/@-hand-fingers-diameter-incr", "thin to thick" },
        { "thighs", "armslegs/@-upperleg-fat-decr", "armslegs/@-upperleg-fat-incr", "thin to thick" },
        { "calves", "armslegs/@-lowerleg-muscle-decr", "armslegs/@-lowerleg-muscle-incr", "thin to strong" },
        { "leg_length", "armslegs/upperlegs-height-decr", "armslegs/upperlegs-height-incr", "short to long" },
        { "feet", "armslegs/@-foot-scale-decr", "armslegs/@-foot-scale-incr", "small to large" },
    };
    return all;
}

const std::vector<Slider> &creature_sliders() {
    static const std::vector<Slider> all = {
        { "faun", "", "creature/culturalibre_faun_face", "goat like face" },
        { "pig_nose", "", "creature/elvs_piggy_nose1", "snout of a pig" },
        { "donkey", "", "creature/jaldmic_donkey_head", "head of a donkey" },
        { "horse", "", "creature/jaldmic_equinus_headv2", "head of a horse" },
        { "cat_ears", "", "creature/titleknown_catgirl_ears", "ears of a cat" },
    };
    return all;
}

} // namespace daihuman
