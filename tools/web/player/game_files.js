// The game's files, kept in the browser's cache under the version the export wrote, so that the
// second visit downloads nothing.
const CACHE_PREFIX = "daidalos:" + location.pathname + ":";

async function answer(url, options) {
    const got = await fetch(url, options);
    if (!got.ok) throw new Error(url + ": " + got.status);
    return got;
}

async function read(response, onBytes) {
    const reader = response.body.getReader();
    const parts = [];
    for (let part = await reader.read(); !part.done; part = await reader.read()) {
        parts.push(part.value);
        onBytes(part.value.length);
    }
    return new Uint8Array(await new Blob(parts).arrayBuffer());
}

async function cached(cache, url, onBytes) {
    let response = await cache?.match(url);
    if (!response) {
        response = await answer(url, { cache: "no-cache" });
        if (cache) await cache.put(url, response.clone()).catch(error => console.warn("not cached: " + error));
    }
    return read(response, onBytes);
}

async function openCache(version) {
    if (!window.caches) return null;
    const name = CACHE_PREFIX + version;
    for (const old of await caches.keys())
        if (old.startsWith(CACHE_PREFIX) && old !== name) await caches.delete(old);
    return caches.open(name);
}

// { archive, textures: [[name, bytes]] }
export async function fetchGame(onBytes) {
    const manifest = await (await answer("manifest.json", { cache: "no-cache" })).json();
    const cache = await openCache(manifest.version);
    const [archive, pack] = await Promise.all(
        ["game.dpk", "textures.pack"].map(url => cached(cache, url, onBytes)));
    let at = 0;
    const textures = manifest.textures.map(([name, size]) => [name, pack.subarray(at, at += size)]);
    return { archive, textures };
}
