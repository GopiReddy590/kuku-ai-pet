export const VOICE_CSS = `
[hidden]{display:none!important}
.mic{flex:none;display:grid;place-items:center;width:40px;height:40px;border:0;border-radius:12px;background:#eeeafb;color:#4d3e83;font-size:1.15rem;cursor:pointer;transition:background .2s,transform .2s}
.mic:hover{background:#ded5fb;transform:translateY(-1px)}.mic:disabled{opacity:.5;cursor:default}
.voice-capture{max-width:760px;margin:0 auto;display:flex;align-items:center;gap:18px;border:1px solid #d8dce7;border-radius:20px;background:#fff;padding:13px 15px;box-shadow:0 8px 28px #1b244014}
.voice-live{display:flex;align-items:center;gap:9px;white-space:nowrap;color:#49516a;font-size:.88rem}.voice-live strong{font-variant-numeric:tabular-nums;color:#252838}
.live-dot{width:10px;height:10px;border-radius:50%;background:#d53b52;box-shadow:0 0 0 4px #d53b5222;animation:live-pulse 1.5s infinite}
.voice-wave{height:35px;min-width:85px;flex:1;display:flex;align-items:center;justify-content:center;gap:3px;overflow:hidden}
.voice-wave i{display:block;width:3px;height:6px;border-radius:4px;background:#846bd6;animation:wave 1s ease-in-out infinite alternate}
.voice-actions{display:flex;gap:8px}.voice-actions button{border:0;border-radius:11px;padding:10px 13px;font:inherit;font-size:.85rem;cursor:pointer;white-space:nowrap}
.voice-cancel{background:#f1f2f6;color:#51586c}.voice-send{background:#7157c8;color:#fff;font-weight:650}
.pending .bubble{display:flex;align-items:center;gap:10px;color:#7b8294;min-height:36px}.thinking-label{font-size:.9rem}.thinking-dots{display:inline-flex;gap:4px;align-items:center}
.thinking-dots i{width:6px;height:6px;border-radius:50%;background:#866fd8;animation:dot-bounce 1s ease-in-out infinite}.thinking-dots i:nth-child(2){animation-delay:.15s}.thinking-dots i:nth-child(3){animation-delay:.3s}
.audio-loading{font-size:.8rem;color:#7b8294;margin:9px 0 0}.bubble audio{display:block;width:min(290px,70vw);max-width:100%;margin-top:10px}
@keyframes wave{from{height:6px;opacity:.55}to{height:30px;opacity:1}}@keyframes dot-bounce{50%{transform:translateY(-4px);opacity:.45}}@keyframes live-pulse{50%{box-shadow:0 0 0 8px #d53b5217}}
html[data-theme="dark"] .mic{background:#394666;color:#f0eaff}html[data-theme="dark"] .mic:hover{background:#4c5b80}
html[data-theme="dark"] .voice-capture{background:#1b2639;border-color:#3d4a61;box-shadow:0 8px 28px #0005}
html[data-theme="dark"] .voice-live,html[data-theme="dark"] .voice-live strong{color:#edf1f8}html[data-theme="dark"] .voice-cancel{background:#303d56;color:#edf1f8}
html[data-theme="dark"] .pending .bubble,html[data-theme="dark"] .audio-loading{color:#a8b2c6}
@media(max-width:700px){.composer{gap:4px}.composer textarea{padding:8px 5px}.mic,.send{width:40px;height:40px}.voice-capture{flex-wrap:wrap;gap:8px 12px;padding:13px}.voice-wave{order:3;flex-basis:100%;height:24px}.voice-actions{margin-left:auto}.voice-actions button{padding:9px 11px}}
@media(prefers-reduced-motion:reduce){.voice-wave i,.thinking-dots i,.live-dot{animation:none}}
`;
