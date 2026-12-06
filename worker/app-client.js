export const APP_CLIENT = `(function () {
  const $ = id => document.getElementById(id);
  let chats = [];
  try { chats = JSON.parse(localStorage.getItem('kuku.chats') || '[]'); if (!Array.isArray(chats)) chats = []; } catch {}
  let id = chats[0]?.id, busy = false, recorder = null, stream = null, started = 0, ticker = null, cancelled = false;
  let device = localStorage.getItem('kuku.deviceId');
  if (!device || !/^[A-Za-z0-9_-]{8,100}$/.test(device)) { device = crypto.randomUUID(); localStorage.setItem('kuku.deviceId', device); }
  $('mic').title = 'Record a voice message';
  const current = () => chats.find(c => c.id === id);
  const save = () => localStorage.setItem('kuku.chats', JSON.stringify(chats.slice(0, 50).map(c => ({
    ...c, messages: c.messages.filter(m => !m.pending).map(({ audio, audioLoading, ...m }) => m)
  }))));
  function status(text, working = false) { busy = working; $('send').disabled = working; $('mic').disabled = working; $('status').textContent = text; }
  function closeMenu() { $('side').classList.remove('open'); $('scrim').classList.remove('open'); }
  function addUser(text) {
    let c = current();
    if (!c) { c = { id: String(Date.now()), title: text.slice(0, 42), messages: [] }; chats.unshift(c); id = c.id; }
    const history = c.messages.filter(m => !m.pending).slice(-10).map(m => ({ role: m.role, content: m.content }));
    c.messages.push({ role: 'user', content: text });
    save(); render(); return { c, history };
  }
  function addPending(c, label) { const m = { role: 'assistant', content: label, pending: true }; c.messages.push(m); render(); return m; }
  function finish(c, m, data) {
    m.pending = false; m.content = String(data.text_out || 'No answer returned.');
    m.sources = data.sources?.results || []; m.audio = data.audio_url || null;
    save(); render();
  }
  function render() {
    const list = $('list'), thread = $('thread'); list.replaceChildren(); thread.replaceChildren();
    chats.forEach(c => {
      const b = document.createElement('button'); b.className = 'item' + (id === c.id ? ' active' : '');
      b.textContent = c.title; b.onclick = () => { id = c.id; render(); closeMenu(); }; list.append(b);
    });
    const c = current(); $('welcome').hidden = !!(c && c.messages.length);
    c?.messages.forEach(m => {
      const row = document.createElement('div'); row.className = 'msg ' + m.role + (m.pending ? ' pending' : '');
      if (m.role === 'assistant') { const a = document.createElement('div'); a.className = 'avatar'; a.textContent = '✦'; row.append(a); }
      const bubble = document.createElement('div'); bubble.className = 'bubble';
      if (m.pending) {
        const label = document.createElement('span'); label.className = 'thinking-label'; label.textContent = m.content;
        const dots = document.createElement('span'); dots.className = 'thinking-dots'; dots.setAttribute('aria-hidden', 'true');
        for (let n = 0; n < 3; n++) dots.append(document.createElement('i'));
        bubble.append(label, dots); row.setAttribute('aria-live', 'polite');
      } else bubble.textContent = m.content;
      if (m.role === 'assistant' && Array.isArray(m.sources)) {
        const links = document.createElement('div'); links.className = 'sources';
        m.sources.forEach(s => { try {
          const u = new URL(s.url); if (!['http:', 'https:'].includes(u.protocol)) return;
          const a = document.createElement('a'); a.href = u.href; a.target = '_blank'; a.rel = 'noopener noreferrer';
          a.textContent = s.title || u.hostname; links.append(a);
        } catch {} }); bubble.append(links);
      }
      if (m.audioLoading) { const p = document.createElement('p'); p.className = 'audio-loading'; p.textContent = 'Preparing voice reply…'; bubble.append(p); }
      if (m.audio) { const player = document.createElement('audio'); player.controls = true; player.src = m.audio; player.setAttribute('aria-label', 'Kuku voice response'); bubble.append(player); }
      row.append(bubble); thread.append(row);
    });
    $('scroll').scrollTop = $('scroll').scrollHeight;
  }

  const panel = document.createElement('div'); panel.className = 'voice-capture'; panel.hidden = true;
  panel.innerHTML = '<div class="voice-live"><span class="live-dot"></span><span>Listening in English</span><strong id="voiceTime">0:00</strong></div><div class="voice-wave" aria-hidden="true"></div><div class="voice-actions"><button type="button" id="voiceCancel" class="voice-cancel">Cancel</button><button type="button" id="voiceSend" class="voice-send">Done · send</button></div>';
  const wave = panel.querySelector('.voice-wave');
  for (let n = 0; n < 23; n++) { const bar = document.createElement('i'); bar.style.animationDelay = (n * 47) + 'ms'; wave.append(bar); }
  $('form').before(panel);
  function showRecording(show) { panel.hidden = !show; $('form').hidden = show; }
  function clock() { const seconds = Math.floor((Date.now() - started) / 1000); $('voiceTime').textContent = Math.floor(seconds / 60) + ':' + String(seconds % 60).padStart(2, '0'); }
  function stopRecording(send) { if (!recorder || recorder.state === 'inactive') return; cancelled = !send; recorder.stop(); }
  $('voiceCancel').onclick = () => stopRecording(false);
  $('voiceSend').onclick = () => stopRecording(true);
  $('mic').onclick = async () => {
    if (busy || recorder) return;
    if (!navigator.mediaDevices?.getUserMedia || !window.MediaRecorder) { $('note').textContent = 'Voice recording is unavailable in this browser.'; return; }
    status('Opening microphone…', true);
    try {
      stream = await navigator.mediaDevices.getUserMedia({ audio: true });
      const chunks = [], type = ['audio/webm;codecs=opus', 'audio/mp4'].find(t => MediaRecorder.isTypeSupported(t));
      recorder = new MediaRecorder(stream, type ? { mimeType: type } : undefined);
      recorder.ondataavailable = e => { if (e.data.size) chunks.push(e.data); };
      recorder.onstop = async () => {
        clearInterval(ticker); stream.getTracks().forEach(t => t.stop()); stream = null;
        const duration = Math.max(1, Date.now() - started), mime = recorder.mimeType || 'audio/webm';
        recorder = null; showRecording(false);
        if (cancelled) { status('Ready to chat'); $('note').textContent = 'Recording cancelled.'; return; }
        const audio = new File(chunks, 'recording.' + (mime.includes('mp4') ? 'mp4' : 'webm'), { type: mime });
        if (!audio.size || audio.size > 10 * 1024 * 1024) { status('Ready to chat'); $('note').textContent = 'Recording must be under 10 MB. Please try a shorter message.'; return; }
        const form = new FormData(); form.set('audio', audio); form.set('duration_ms', String(duration));
        let c = current();
        if (!c) { c = { id: String(Date.now()), title: 'Voice message', messages: [] }; chats.unshift(c); id = c.id; }
        form.set('history', JSON.stringify(c.messages.filter(m => !m.pending).slice(-10).map(m => ({ role: m.role, content: m.content }))));
        const user = { role: 'user', content: 'Voice message' }; c.messages.push(user);
        const pending = addPending(c, 'Processing voice'); status('Processing voice…', true);
        try {
          const r = await fetch('/v1/voice?text_only=1', { method: 'POST', headers: { 'X-Device-Id': device }, body: form });
          if (r.status === 401) { location.href = '/login'; return; }
          const data = await r.json();
          if (data.text_in) { user.content = data.text_in; if (c.title === 'Voice message') c.title = data.text_in.slice(0, 42); }
          finish(c, pending, data); status(r.ok ? 'Ready to chat' : 'Voice request failed');
          if (r.ok && data.text_in && data.text_out && !data.fallback) loadAudio(c, pending, data.text_out.slice(0, 500));
        } catch (err) { finish(c, pending, { text_out: 'Voice request failed: ' + err.message }); status('Connection problem'); }
      };
      cancelled = false; started = Date.now(); recorder.start(250); clock(); ticker = setInterval(clock, 250);
      showRecording(true); status('Listening…', true); $('note').textContent = 'Speak naturally. Select Done when finished.';
    } catch (err) { stream?.getTracks().forEach(t => t.stop()); stream = null; status('Ready to chat'); $('note').textContent = 'Microphone unavailable: ' + err.message; }
  };
  async function loadAudio(c, message, text) {
    message.audioLoading = true; render();
    try {
      const r = await fetch('/v1/tts', { method: 'POST', headers: { 'Content-Type': 'application/json', 'X-Device-Id': device }, body: JSON.stringify({ text }) });
      const data = await r.json(); if (r.ok && data.audio_url) message.audio = data.audio_url;
    } catch {}
    message.audioLoading = false; render();
  }

  $('new').onclick = () => { id = null; render(); closeMenu(); $('prompt').focus(); };
  $('menu').onclick = () => { const open = $('side').classList.toggle('open'); $('scrim').classList.toggle('open', open); };
  $('scrim').onclick = $('closeMenu').onclick = closeMenu;
  $('settings').onclick = async () => { await fetch('/api/logout', { method: 'POST' }); location.href = '/login'; };
  document.querySelectorAll('[data-prompt]').forEach(b => b.onclick = () => { $('prompt').value = b.dataset.prompt; $('prompt').focus(); });
  $('prompt').onkeydown = e => { if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); $('form').requestSubmit(); } };
  $('form').onsubmit = async e => {
    e.preventDefault(); if (busy || recorder) return;
    const prompt = $('prompt').value.trim(); if (!prompt) return;
    const { c, history } = addUser(prompt), pending = addPending(c, 'Thinking');
    $('prompt').value = ''; status('Kuku is thinking…', true);
    try {
      const r = await fetch('/v1/chat', { method: 'POST', headers: { 'Content-Type': 'application/json', 'X-Device-Id': device }, body: JSON.stringify({ prompt, history }) });
      if (r.status === 401) { location.href = '/login'; return; }
      finish(c, pending, await r.json()); status(r.ok ? 'Ready to chat' : 'Request failed');
    } catch (err) { finish(c, pending, { text_out: 'Sorry, I could not answer that. ' + err.message }); status('Connection problem'); }
    $('prompt').focus();
  };
  render();
})();`;
