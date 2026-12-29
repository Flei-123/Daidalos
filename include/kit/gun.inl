/* kit.gun: shots along a ray with ammunition, cooldown, reload and recoil
 * (docs/FIGURES.md). Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var guns = {};

    function reload(gun, o) {
        var take = Math.min(o.clip - gun.loaded, gun.reserve);
        gun.loaded += take;
        gun.reserve -= take;
    }

    function shot(gun, o) {
        gun.loaded--;
        gun.wait = o.cooldown;
        gun.kick += o.recoil;
        var hit = physics.raycast(o.from, o.direction, o.range, { ignore: o.ignore });
        if (!hit) return null;
        var target = hit.node === null ? 0 : +hit.node;
        var zones = o.zones[target], zone = zones ? kit.hitZone(target, hit.point, zones) : null;
        return { node: target, point: hit.point, normal: hit.normal, zone: zone ? zone.name : "",
                 damage: o.damage * (zone ? zone.factor : 1) };
    }

    // One per id. options: from, direction, trigger, reload, ignore, range, damage, cooldown,
    // clip, reserve (at the start), reloadTime, recoil (rad per shot), settle (rad/s), zones {node: []}.
    // Add `kick` to the view's pitch; it eases back by itself.
    kit.gun = function (id, options) {
        var o = kit.options(options, { from: [0, 0, 0], direction: [0, 0, -1], trigger: false, reload: false,
                                       ignore: null, range: 60, damage: 10, cooldown: 0.25, clip: 8,
                                       reserve: 24, reloadTime: 1.4, recoil: 0.04, settle: 0.3, zones: {} });
        var gun = guns[id] || (guns[id] = { loaded: o.clip, reserve: o.reserve, wait: 0, loading: 0,
                                            kick: 0, down: false });
        var pulled = o.trigger && !gun.down, fired = false, hit = null;
        gun.down = o.trigger;
        gun.wait = Math.max(0, gun.wait - state.dt);
        gun.kick = Math.max(0, gun.kick - o.settle * state.dt);
        if (gun.loading > 0) {
            gun.loading -= state.dt;
            if (gun.loading <= 0) reload(gun, o);
        } else if (o.reload && gun.loaded < o.clip && gun.reserve > 0) {
            gun.loading = o.reloadTime;
        } else if (pulled && gun.wait <= 0 && gun.loaded > 0) {
            fired = true;
            hit = shot(gun, o);
        }
        return { fired: fired, hit: hit, kick: gun.kick, ammo: gun.loaded, reserve: gun.reserve,
                 reloading: gun.loading > 0, empty: pulled && gun.loaded === 0 };
    };
})();
)JS"
