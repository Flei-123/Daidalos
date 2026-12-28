/* The built in look; a project's assets/ui.fss is read after it and wins. */
R"FSS(
:root {
    --accent: #ffb347; --surface: #141a2ae8; --surface-raised: #232c44; --text: #f2eee4; --muted: #a9adbd;
    --on-accent: #1b1406; --scrim: #05070cb0; --radius: 14px;
}
/* inherited from the root; a `*` rule would stop every container handing its colour down */
root { color: var(--text); accent-color: var(--accent); }
text { font-size: 24px; text-shadow: #000000a0; }
.h1 { font-size: 56px; font-weight: bold; color: var(--accent); }
.h2 { font-size: 34px; font-weight: bold; }
.muted { color: var(--muted); font-size: 19px; }
.scrim { background: var(--scrim); width: 100%; height: 100%; }
.panel { background: linear-gradient(180deg, #1b2236f4, #10141ff4); border: 1px #ffffff1c; border-radius: 22px;
         padding: 32px; gap: 10px; align-items: stretch; box-shadow: 0px 12px 44px #000000a0;
         transition: 160ms; rise: 14px; }
button, slider, toggle, choice { min-height: 52px; padding: 10px 20px; border-radius: var(--radius);
         background: #ffffff0d; border: 2px transparent; transition: 110ms; justify-content: center;
         align-items: center; font-size: 25px; }
button:hover, slider:hover, toggle:hover, choice:hover { background: #ffffff1a; }
button:focus, slider:focus, toggle:focus, choice:focus { background: #ffffff20; border: 2px var(--accent); }
button:active { background: #ffffff33; }
button:disabled, slider:disabled, toggle:disabled, choice:disabled { opacity: 0.4; }
button.primary { background: var(--accent); color: var(--on-accent); font-weight: bold; text-shadow: transparent; }
button.primary:focus { background: #ffc877; border: 2px #ffffff; }
.bare { background: transparent; border: 0px transparent; padding: 0px; min-height: 0px; border-radius: 0px;
        transition: 0ms; }
button.bare:hover, button.bare:focus, button.bare:active { background: transparent; border: 0px transparent; }
.menu { width: 100%; height: 100%; flex-direction: column; justify-content: center; align-items: flex-start;
        padding: 40px 40px 40px 110px; background: linear-gradient(90deg, #05070ef2, #05070e50); transition: 180ms; }
.menu-panel { gap: 18px; }
.menu-list { gap: 4px; width: 660px; align-items: stretch; max-height: 800px; }
button.menu-row { align-items: flex-start; }
.goal { font-size: 24px; color: #ffffffe0; }
.hint { align-items: center; gap: 10px; }
.key-cap { color: var(--accent); font-weight: bold; }
.captions { align-items: center; gap: 6px; margin: 0px 40px 52px 40px; }
progress { height: 10px; width: 240px; border-radius: 5px; background: #00000080; }
.plate { background: #101218b8; border-radius: 12px; padding: 10px 18px; gap: 6px; align-items: center; }
.caption { background: #07090ec8; border-radius: 10px; padding: 8px 18px; gap: 12px; max-width: 1200px; }
.caption-text { font-size: 28px; }
.speaker { font-size: 28px; font-weight: bold; color: var(--accent); }
.note { background: #efe6d0f6; color: #2a2318; border-radius: 6px; padding: 34px 44px; max-width: 760px;
        box-shadow: 0px 10px 36px #000000b0; transition: 180ms; rise: 18px; }
.note-text { font-size: 30px; text-shadow: transparent; line-height: 1.45; }
)FSS"
