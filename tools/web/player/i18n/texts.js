// What the player of a game reads, in German or English after the browser's language.
const TEXTS = {
    en: {
        loading: "Loading", fullscreen: "Fullscreen", failed: "The game cannot start",
        needs: "This browser cannot run the game. Use a current Chrome or Edge on a PC with a recent graphics card.",
        webgpu: "WebGPU is missing", adapter: "No graphics card is available to the page",
        isolation: "Shared memory is blocked (the page needs HTTPS or localhost and the COOP/COEP headers)",
        jspi: "WebAssembly stack switching (JSPI) is missing",
        bc: "BC texture compression is missing", dualSource: "Dual-source blending is missing",
        textures: "The graphics card offers too few textures per shader",
    },
    de: {
        loading: "Lädt", fullscreen: "Vollbild", failed: "Das Spiel kann nicht starten",
        needs: "Dieser Browser kann das Spiel nicht ausführen. Nimm ein aktuelles Chrome oder Edge auf einem PC mit neuerer Grafikkarte.",
        webgpu: "WebGPU fehlt", adapter: "Die Seite bekommt keine Grafikkarte",
        isolation: "Geteilter Speicher ist gesperrt (die Seite braucht HTTPS oder localhost und die COOP/COEP-Kopfzeilen)",
        jspi: "WebAssembly-Stack-Wechsel (JSPI) fehlt",
        bc: "BC-Texturkompression fehlt", dualSource: "Dual-Source-Blending fehlt",
        textures: "Die Grafikkarte bietet zu wenige Texturen pro Shader",
    },
};

export const text = TEXTS[navigator.language.startsWith("de") ? "de" : "en"];
