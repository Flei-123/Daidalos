// Everything the renderer and the runtime cannot do without, asked before a byte of the game is
// fetched: a missing one would otherwise be a black picture.
import { text } from "./i18n/texts.js";

const SAMPLED_TEXTURES_PER_STAGE = 33;     // what the largest shader of the renderer binds

export async function missingRequirements() {
    if (!window.isSecureContext || !window.crossOriginIsolated) return [text.isolation];
    if (!navigator.gpu) return [text.webgpu];
    const adapter = await navigator.gpu.requestAdapter({ powerPreference: "high-performance" });
    if (!adapter) return [text.adapter];
    const missing = [];
    if (!("Suspending" in WebAssembly)) missing.push(text.jspi);
    if (!adapter.features.has("texture-compression-bc")) missing.push(text.bc);
    if (!adapter.features.has("dual-source-blending")) missing.push(text.dualSource);
    if (adapter.limits.maxSampledTexturesPerShaderStage < SAMPLED_TEXTURES_PER_STAGE) missing.push(text.textures);
    return missing;
}
