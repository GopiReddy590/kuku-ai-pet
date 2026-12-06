import { Icon } from './icons.jsx';
// Live control of the paired AI Pet, laid out for a phone first.
import MusicLibrary from './music-player.jsx';
import React, { useEffect, useRef, useState } from 'react';
import './gotchi.css';

const REFRESH_MS = 2000;
const MAX_CHARS = 400;
const DOZE = [1, 2, 5, 10, 0];
const ACTIVITY = { idle: 'Resting', listening: 'Listening', thinking: 'Thinking', speaking: 'Speaking' };
const when = value => value ? new Date(value).toLocaleString() : 'not yet';

async function request(path, body) {
  try {
    const response = await fetch(path, body && { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) });
    const data = await response.json();
    return response.ok ? { ok: true, data } : { ok: false, error: data.error || 'Request failed' };
  } catch { return { ok: false, error: 'No connection. Check your internet and try again.' }; }
}

function Hero({ device, name, latest, onUpdate }) {
  const { online, state } = device;
  const mood = online ? state.activity : 'offline';
  return <section className="g-card g-hero">
    <div className={'g-screen ' + mood} aria-hidden="true"><i/><i/></div>
    <div className="g-who">
      <h2>{name}</h2>
      <p className={'g-status' + (online ? ' on' : '')}>{online ? 'Online · ' + ACTIVITY[state.activity] : 'Not connected'}</p>
      {online ? <ul className="g-chips">
        {state.battery !== null && <li className={state.battery <= 20 ? 'low' : ''}>Battery {state.battery}%</li>}
        {state.version && <li>Software {state.version}</li>}
        {latest && state.version && isNewer(latest.version, state.version) && <li className="new"><button type="button" onClick={onUpdate}>Update available: {latest.version}</button></li>}
        <li>{state.wifi || 'Wi-Fi unknown'}{state.signal && ' · ' + state.signal}</li>
      </ul> : <p className="g-muted">Last seen {when(device.last_seen)}</p>}
    </div>
    {!online && <p className="g-tip">To control it here, swipe down on your AI Pet and turn <b>Web</b> on.</p>}
  </section>;
}

function Composer({ device, send }) {
  const { online, state } = device;
  const [text, setText] = useState('');
  const [mode, setMode] = useState('text');
  const [sending, setSending] = useState(false);
  const [result, setResult] = useState(null);
  const [long, setLong] = useState(false);
  const preview = useRef(null);
  const ready = online && state.messages;
  const voiceBlocked = !ready || mode !== 'voice' ? '' : state.volume === 0 ? 'Unmute your AI Pet to speak a message.' : state.activity !== 'idle' ? 'Your AI Pet is busy. Wait a moment.' : '';
  const canSend = ready && !sending && !voiceBlocked && text.trim() !== '';

  useEffect(() => {
    const box = preview.current;
    setLong(Boolean(box) && box.scrollHeight > box.clientHeight + 2);
  }, [text, mode]);

  async function submit(event) {
    event?.preventDefault();
    if (!canSend) return;
    setSending(true);
    setResult(null);
    const sent = await send('message', { mode, text });
    setSending(false);
    if (sent.ok) {
      setResult({ ok: true, text: mode === 'voice' ? 'Sent. Your AI Pet is saying it now.' : 'Sent. It is on your AI Pet’s screen.' });
      setText('');
    } else setResult({ ok: false, text: sent.error });
  }

  return <form className="g-card" onSubmit={submit}>
    <h3><label htmlFor="g-message">Send a message</label></h3>
    <textarea id="g-message" rows={3} maxLength={MAX_CHARS} value={text} placeholder="Dinner is ready!"
      onChange={e => { setText(e.target.value); setResult(null); }}
      onKeyDown={e => { if (e.key === 'Enter' && (e.metaKey || e.ctrlKey)) submit(e); }}/>
    <div className="g-count">{text.length}/{MAX_CHARS}</div>
    <div className="g-segment" role="group" aria-label="How to deliver the message">
      <button type="button" aria-pressed={mode === 'text'} onClick={() => setMode('text')}><b>Text</b><small>Large letters on screen</small></button>
      <button type="button" aria-pressed={mode === 'voice'} onClick={() => setMode('voice')}><b>Voice</b><small>Kuku reads it aloud</small></button>
    </div>
    {mode === 'text' && text.trim() && <figure className="g-preview">
      <div className="g-preview-screen"><div ref={preview}><span>{text}</span></div></div>
      <figcaption>{long ? 'Long message: scroll here to read it. On the AI Pet it scrolls by itself, and you can drag it with a finger.' : 'Preview'}</figcaption>
    </figure>}
    <button className="g-primary" disabled={!canSend}>{sending ? (mode === 'voice' ? 'Preparing the voice…' : 'Sending…') : mode === 'voice' ? 'Speak on AI Pet' : 'Show on AI Pet'}</button>
    {online && !state.messages && <p className="g-note bad">Your AI Pet needs the latest update to receive messages.</p>}
    {!online && <p className="g-note">Connect your AI Pet to send messages.</p>}
    {voiceBlocked && text.trim() && <p className="g-note">{voiceBlocked}</p>}
    <p className={'g-note ' + (result?.ok ? 'good' : 'bad')} role="status" aria-live="polite">{result?.text}</p>
  </form>;
}

// A picture message: shrunk here to the AI Pet's screen size (296 x 240) so it is small and quick to send.
async function shrink(file) {
  const bitmap = await createImageBitmap(file);
  const canvas = document.createElement('canvas');
  canvas.width = 296; canvas.height = 240;
  const context = canvas.getContext('2d');
  context.fillStyle = '#0b1026';
  context.fillRect(0, 0, 296, 240);
  const scale = Math.min(296 / bitmap.width, 240 / bitmap.height);
  const w = Math.round(bitmap.width * scale), h = Math.round(bitmap.height * scale);
  context.drawImage(bitmap, Math.round((296 - w) / 2), Math.round((240 - h) / 2), w, h);
  for (const quality of [0.85, 0.7, 0.5, 0.35]) {
    const blob = await new Promise(resolve => canvas.toBlob(resolve, 'image/jpeg', quality));
    if (blob && blob.size <= 90 * 1024) return { blob, url: canvas.toDataURL('image/jpeg', quality) };
  }
  throw new Error('That picture is too detailed. Try another.');
}

function PictureCard({ device }) {
  const { online, state } = device;
  const [picture, setPicture] = useState(null);
  const [sending, setSending] = useState(false);
  const [result, setResult] = useState(null);
  const ready = online && state.pictures;
  async function choose(event) {
    const file = event.target.files?.[0];
    event.target.value = '';
    if (!file) return;
    setResult(null);
    try { setPicture(await shrink(file)); } catch (e) { setPicture(null); setResult({ ok: false, text: e.message || 'Could not read that picture.' }); }
  }
  async function send() {
    setSending(true); setResult(null);
    try {
      const response = await fetch('/api/devices/picture?id=' + encodeURIComponent(device.id), { method: 'POST', headers: { 'Content-Type': 'image/jpeg' }, body: picture.blob });
      const data = await response.json().catch(() => ({}));
      setResult(response.ok ? { ok: true, text: 'Sent. It is on your AI Pet’s screen. Tap it there to close.' } : { ok: false, text: data.error || 'That did not work.' });
    } catch { setResult({ ok: false, text: 'That did not work.' }); }
    setSending(false);
  }
  return <section className="g-card">
    <h3>Send a picture</h3>
    <label className="g-choose"><Icon name="picture" size="24px"/><span>{picture ? 'Choose a different picture' : 'Choose a picture'}</span><input type="file" accept="image/*" onChange={choose} aria-label="Choose a picture"/></label>
    {picture && <figure className="g-preview"><img className="g-picture" src={picture.url} alt="Picture to send"/><figcaption>This is how it will look on the AI Pet.</figcaption></figure>}
    <button className="g-primary" disabled={!ready || !picture || sending} onClick={send}>{sending ? 'Sending…' : 'Show on AI Pet'}</button>
    {online && !state.pictures && <p className="g-note bad">Your AI Pet needs the latest update to show pictures.</p>}
    {!online && <p className="g-note">Connect your AI Pet to send pictures.</p>}
    <p className={'g-note ' + (result?.ok ? 'good' : 'bad')} role="status" aria-live="polite">{result?.text}</p>
  </section>;
}

// A slider that follows the AI Pet, except while it is being dragged; sends on release.
function Level({ label, value, min, onSet }) {
  const [draft, setDraft] = useState(null);
  useEffect(() => { setDraft(null); }, [value]);
  const shown = draft ?? value;
  const release = () => { if (draft !== null && draft !== value) onSet(draft); };
  return <label className="g-level">
    <span>{label}<b>{shown}%</b></span>
    <input type="range" min={min} max="100" value={shown} style={{ '--fill': (shown - min) / (100 - min) * 100 + '%' }}
      onChange={e => setDraft(Number(e.target.value))} onPointerUp={release} onKeyUp={release} onBlur={release}/>
  </label>;
}

const mmss = seconds => String(Math.floor(seconds / 60)).padStart(2, '0') + ':' + String(seconds % 60).padStart(2, '0');
const TIMER_STATUS = { idle: 'Ready', running: 'Running', paused: 'Paused', done: 'Time is up!' };
const ALARM_MODES = [['off', 'Off'], ['once', 'Once'], ['daily', 'Daily']];

// A countdown that keeps ticking between the page's refreshes.
function TimerCard({ state, send }) {
  const timer = state.timer;
  const [base, setBase] = useState({ at: Date.now(), remaining: timer?.remaining ?? 0 });
  const [now, setNow] = useState(Date.now());
  useEffect(() => { setBase({ at: Date.now(), remaining: timer?.remaining ?? 0 }); }, [timer?.state, timer?.remaining]);
  const running = timer?.state === 'running';
  useEffect(() => {
    if (!running) return;
    const tick = setInterval(() => setNow(Date.now()), 500);
    return () => clearInterval(tick);
  }, [running]);
  const shown = running ? Math.max(0, base.remaining - Math.floor((now - base.at) / 1000)) : base.remaining;
  const status = timer?.state || 'idle';
  const act = (action, seconds) => send('timer', seconds ? { action, seconds } : { action });
  return <section className="g-card">
    <h3>Timer</h3>
    <div className={'g-clock' + (status === 'done' ? ' done' : '')} role="timer" aria-label="Timer">{mmss(shown)}</div>
    <p className="g-clock-state">{TIMER_STATUS[status]}</p>
    <div className="g-pills" role="group" aria-label="Start a timer">
      {[5, 10, 25].map(m => <button type="button" key={m} onClick={() => act('set', m * 60)}>{m} min</button>)}
    </div>
    <div className="g-tiles g-timer-tiles">
      <button type="button" onClick={() => act(running ? 'pause' : 'start')} disabled={!running && shown === 0}><i><Icon name={running ? 'pause' : 'play'}/></i>{running ? 'Pause' : status === 'paused' ? 'Resume' : 'Start'}</button>
      <button type="button" onClick={() => act('add', 60)}><i><Icon name="plus"/></i>1 min</button>
      <button type="button" onClick={() => act('reset')}><i><Icon name="reset"/></i>Reset</button>
    </div>
  </section>;
}

function AlarmRow({ index, alarm, send }) {
  const [draft, setDraft] = useState(null);
  useEffect(() => { setDraft(null); }, [alarm.time, alarm.mode]);
  const shown = draft ?? alarm;
  const change = patch => {
    const next = { ...shown, ...patch };
    setDraft(next);
    if (/^\d\d:\d\d$/.test(next.time)) send('alarm', { slot: index, time: next.time, mode: next.mode });
  };
  return <li>
    <input type="time" aria-label={'Alarm ' + (index + 1) + ' time'} value={shown.time} onChange={e => change({ time: e.target.value })}/>
    <select aria-label={'Alarm ' + (index + 1) + ' repeat'} value={shown.mode} onChange={e => change({ mode: e.target.value })}>
      {ALARM_MODES.map(([value, label]) => <option key={value} value={value}>{label}</option>)}
    </select>
  </li>;
}

function AlarmCard({ state, send }) {
  return <section className="g-card">
    <h3>Alarms</h3>
    <ul className="g-alarms">{state.alarms.map((alarm, i) => <AlarmRow key={i} index={i} alarm={alarm} send={send}/>)}</ul>
    <p className="g-muted">Once rings one time, then turns itself off. Tap the AI Pet’s face to stop a ringing alarm.</p>
  </section>;
}


const TOYS = [['dino', 'Dino run', 'game']];
const SCREENS = [['list', 'Widget list', 'widgets'], ['timer', 'Timer', 'timer'], ['alarms', 'Alarms', 'alarm'], ['pet', 'Pet', 'heart'], ['music', 'Music', 'music']];

// Offline toys and the lock. They run on the AI Pet without Wi-Fi; this page only starts them.
function ToysCard({ state, send }) {
  return <section className="g-card">
    <h3>Toys</h3>
    <p className="g-muted">These run on the AI Pet itself, with or without Wi-Fi. Touch to play.</p>
    <div className="g-tiles">
      {TOYS.map(([name, label, icon]) => <button type="button" key={name} onClick={() => send('widget', name)}><i><Icon name={icon}/></i>{label}</button>)}
    </div>
    <div className="g-label">Best scores</div>
    <p className="g-muted">Dino run: {state.scores.dino}</p>
  </section>;
}

// The pet's needs, and the three ways to care for it from here.
function PetCard({ state, send }) {
  const pet = state.pet;
  const low = value => value < 25;
  return <section className="g-card">
    <h3>Pet care</h3>
    {pet ? <>
      <p className="g-muted">{pet.fun < 10 ? 'Sad: it misses you' : pet.fun < 25 ? 'Bored' : 'Happy'}</p>
      <div className="g-label">Fun {pet.fun}%</div>
      <progress className={low(pet.fun) ? 'g-low' : ''} max="100" value={pet.fun}/>
    </> : <p className="g-muted">Needs update to show the pet’s fun.</p>}
    <div className="g-tiles g-tiles-2">
      <button type="button" onClick={() => send('pet', { action: 'play' })}><i><Icon name="game"/></i>Play</button>
      <button type="button" onClick={() => send('pet', { action: 'pat' })}><i><Icon name="pat"/></i>Pat</button>
    </div>
  </section>;
}

function WidgetsCard({ state, send }) {
  const locked = state.widgets_locked;
  return <section className="g-card">
    <h3>Widgets on the AI Pet</h3>
    <div className="g-tiles g-tiles-3" role="group" aria-label="Open on the AI Pet">
      {SCREENS.map(([name, label, icon]) => <button type="button" key={name} onClick={() => send('widget', name)}><i><Icon name={icon}/></i>{label}</button>)}
      <button type="button" onClick={() => send('widget', 'close')}><i><Icon name="face"/></i>Back to face</button>
    </div>
    <div className="g-label">Widget lock</div>
    <div className="g-pills" role="group" aria-label="Widget lock">
      <button type="button" aria-pressed={!locked} onClick={() => send('widgets_lock', false)}>Unlocked</button>
      <button type="button" aria-pressed={locked} onClick={() => send('widgets_lock', true)}>Locked</button>
    </div>
    <p className="g-muted">Locked: the AI Pet shows only its face. Press and hold the screen for 1.5 seconds to lock or unlock. Unlocked: swipe up from the bottom, or left and right, to open widgets.</p>
  </section>;
}

const isNewer = (a, b) => { const x = a.split('.').map(Number), y = b.split('.').map(Number); for (let i = 0; i < 3; i++) if (x[i] !== y[i]) return x[i] > y[i]; return false; };

const UPDATE_PATIENCE_MS = 5 * 60 * 1000;   // after this long without the new version, say it did not finish

// What an update in progress looks like. `updating` is {to, id, started, offline}; kept so a reload does not lose it.
function updateStage(updating, device) {
  const done = device?.online && device.state?.version === updating.to;
  const failed = !done && Date.now() - updating.started > UPDATE_PATIENCE_MS;
  return { done, failed, restarted: Boolean(updating.offline) || done };
}

function UpdateProgress({ updating, device, onDismiss }) {
  const { done, failed, restarted } = updateStage(updating, device);
  if (done) return null;
  const steps = ['Waiting for your AI Pet to restart', 'Downloading and installing', 'Starting the new software'];
  const now = restarted ? 1 : 0;
  return <section className={'g-card g-progress' + (failed ? ' failed' : '')} role="status" aria-live="polite">
    {failed ? <>
      <h3><Icon name="alert"/> The update did not finish</h3>
      <p className="g-muted">Your AI Pet is still on {device?.state?.version ? 'version ' + device.state.version : 'its old software'}, which keeps working. Check that:</p>
      <ul className="g-reasons">
        <li>It has more than 30% battery. Charge it and try again.</li>
        <li>Web is switched on in its control panel, and Wi-Fi is connected.</li>
        <li>The approval lasts 10 minutes. If your AI Pet took longer to restart, press Update again.</li>
      </ul>
      <button type="button" onClick={onDismiss}>OK</button>
    </> : <>
      <h3><Icon name="install"/> Updating to {updating.to}</h3>
      <ol className="g-stages">{steps.map((text, i) => <li key={text} className={i < now ? 'done' : i === now ? 'now' : ''}><Icon name={i < now ? 'check' : i === now ? 'bolt' : 'dot'}/> {text}</li>)}</ol>
      <p className="g-muted">This takes a few minutes. Keep your AI Pet switched on.</p>
    </>}
  </section>;
}

// Software updates over Wi-Fi. The file is signed on the owner's computer; the AI Pet checks the signature itself and
// only updates when the owner presses the button here.
function UpdateCard({ device, send, setToast, latest, reloadLatest, onStart, updating }) {
  const [busy, setBusy] = useState('');
  const { online, state } = device;
  async function upload(event) {
    const file = event.target.files?.[0];
    event.target.value = '';
    if (!file) return;
    setBusy('Uploading…');
    try {
      const response = await fetch('/api/firmware', { method: 'POST', headers: { 'Content-Type': 'application/octet-stream' }, body: file });
      const data = await response.json().catch(() => ({}));
      setToast(response.ok ? { text: 'Update ' + data.version + ' is ready.' } : { text: data.error || 'That did not work.', bad: true });
      reloadLatest();
    } catch { setToast({ text: 'No connection. Try again.', bad: true }); }
    setBusy('');
  }
  async function install() {
    if (!window.confirm('Update the AI Pet to ' + latest.version + '? It restarts, downloads the update and restarts again. Keep it on and do not switch it off for a few minutes.')) return;
    setBusy('Starting…');
    const approved = await request('/api/firmware/approve', { id: device.id });
    if (!approved.ok) { setToast({ text: approved.error, bad: true }); setBusy(''); return; }
    onStart(latest.version);
    await send('restart');
    setBusy('');
  }
  const current = state?.version;
  const available = latest && online && !updating && (!current || isNewer(latest.version, current));
  const versions = [...(device.versions || [])].reverse();
  return <section className="g-card">
    <h3>Software update</h3>
    <p className="g-muted">{online ? (current ? 'On your AI Pet: version ' + current + '.' : 'Your AI Pet will show its version after its next software update.') : 'Your AI Pet is offline.'}</p>
    {latest ? <p className="g-muted">Update ready to install: version {latest.version}.</p> : latest === null && <p className="g-muted">No update file uploaded yet.</p>}
    {available && <button type="button" className="g-primary" onClick={install} disabled={Boolean(busy)}><Icon name="install"/> {busy || 'Update AI Pet to ' + latest.version}</button>}
    {latest && online && current && !available && !updating && <p className="g-note good"><Icon name="check"/> Up to date.</p>}
    <label className="g-choose g-upload"><Icon name="plus" size="20px"/><span>{busy || 'Upload update file (.kfw)'}</span><input type="file" accept=".kfw" onChange={upload} disabled={Boolean(busy)} aria-label="Upload update file"/></label>
    {versions.length > 0 && <>
      <div className="g-label">Versions installed</div>
      <ul className="g-history">{versions.map((entry, i) => <li key={entry.at}><b>{entry.version}</b><span>{i === 0 ? 'Now · ' : ''}{new Date(entry.at).toLocaleDateString(undefined, { day: 'numeric', month: 'short', year: 'numeric' })}</span></li>)}</ul>
    </>}
    <p className="g-note">Signed on your computer with your own key, so only your updates can be installed. If something goes wrong, the AI Pet goes back to the old software by itself.</p>
  </section>;
}

function Controls({ state, send }) {
  const muted = state.volume === 0;
  return <>
    <section className="g-card">
      <h3>Quick actions</h3>
      <div className="g-actions">
        <button type="button" className="a-repeat" onClick={() => send('repeat')} disabled={state.activity !== 'idle' || !state.can_repeat}><i><Icon name="repeat" size="22px"/></i><b>Repeat</b><small>{state.can_repeat ? 'Say the last answer again' : 'Nothing to repeat yet'}</small></button>
        <button type="button" className="a-cancel" onClick={() => send('cancel')} disabled={state.activity === 'idle'}><i><Icon name="close" size="22px"/></i><b>Cancel</b><small>{state.activity === 'idle' ? 'Nothing is happening' : 'Stop what it is doing'}</small></button>
        <button type="button" className="a-mute" onClick={() => send('mute', !muted)} aria-pressed={muted}><i><Icon name={muted ? 'mute' : 'sound'} size="22px"/></i><b>{muted ? 'Unmute' : 'Mute'}</b><small>{muted ? 'Sound is off' : 'Silence the speaker'}</small></button>
        <button type="button" className="a-restart" onClick={() => window.confirm('Restart your AI Pet?') && send('restart')}><i><Icon name="power" size="22px"/></i><b>Restart</b><small>Switch off and on again</small></button>
      </div>
    </section>
    <section className="g-card">
      <h3>Sound and screen</h3>
      <Level label="Volume" min={0} value={state.volume} onSet={v => send('volume', v)}/>
      <Level label="Brightness" min={10} value={state.brightness} onSet={v => send('brightness', v)}/>
      <div className="g-label">Doze after</div>
      <div className="g-pills" role="group" aria-label="Doze after">
        {DOZE.map(m => <button type="button" key={m} aria-pressed={state.doze === m} onClick={() => send('doze', m)}>{m ? m + ' min' : 'Never'}</button>)}
      </div>
    </section>
    <section className="g-card">
      <h3>Wi-Fi</h3>
      <ul className="g-networks">
        {state.wifi && <li><span><b>{state.wifi}</b><small>In use{state.signal && ' · ' + state.signal + ' signal'}</small></span></li>}
        {state.saved.filter(n => n !== state.wifi).map(network => <li key={network}>
          <span><b>{network}</b><small>Saved</small></span>
          <button type="button" onClick={() => window.confirm('Switch your AI Pet to ' + network + '? It disconnects for a moment.') && send('wifi_connect', network)}>Switch</button>
          <button type="button" className="quiet" onClick={() => window.confirm('Forget ' + network + '? You would need its password to add it again.') && send('wifi_forget', network)}>Forget</button>
        </li>)}
      </ul>
      <p className="g-muted">Add new networks on the AI Pet itself.</p>
    </section>
  </>;
}

function PairForm({ onPaired }) {
  const [code, setCode] = useState('');
  const [message, setMessage] = useState('');
  const [busy, setBusy] = useState(false);
  async function pair(event) {
    event.preventDefault();
    setBusy(true);
    const sent = await request('/api/devices/claim', { code });
    setBusy(false);
    setMessage(sent.ok ? 'Paired. Your AI Pet will be ready in a few seconds.' : sent.error);
    if (sent.ok) { setCode(''); onPaired(); }
  }
  return <form className="g-pair" onSubmit={pair}>
    <label htmlFor="pair-code">Enter the 6-digit code on your AI Pet’s screen</label>
    <div>
      <input id="pair-code" inputMode="numeric" autoComplete="off" maxLength={6} value={code} placeholder="000000" onChange={e => setCode(e.target.value.replace(/\D/g, ''))}/>
      <button className="g-primary" disabled={busy || code.length !== 6}>Pair</button>
    </div>
    <p className="g-note" role="status" aria-live="polite">{message}</p>
  </form>;
}

export default function GotchiDashboard() {
  const [devices, setDevices] = useState(null);
  const [chosen, setChosen] = useState(null);
  const [loadError, setLoadError] = useState('');
  const [toast, setToast] = useState(null);
  const [latest, setLatest] = useState(undefined);   // undefined while loading, null when no update file is uploaded
  const [updating, setUpdating] = useState(() => { try { return JSON.parse(localStorage.getItem('kuku.updating')); } catch { return null; } });
  const reloadLatest = () => request('/api/firmware').then(result => setLatest(result.ok ? result.data.firmware : null));
  const startUpdate = (id, to) => setUpdating({ id, to, started: Date.now(), offline: false });
  useEffect(() => { reloadLatest(); }, []);
  useEffect(() => {
    if (updating) localStorage.setItem('kuku.updating', JSON.stringify(updating)); else localStorage.removeItem('kuku.updating');
  }, [updating]);

  async function load() {
    const reply = await request('/api/devices');
    if (reply.ok) { setDevices(reply.data.devices); setLoadError(''); }
    else setLoadError(reply.error);
  }
  // Keeps the page in step with the AI Pet while it is on screen.
  useEffect(() => {
    load();
    const timer = setInterval(() => { if (!document.hidden) load(); }, REFRESH_MS);
    return () => clearInterval(timer);
  }, []);
  useEffect(() => {
    if (!toast) return;
    const timer = setTimeout(() => setToast(null), 3000);
    return () => clearTimeout(timer);
  }, [toast]);

  const [view, setView] = useState('pet');
  const index = Math.max(0, devices?.findIndex(d => d.id === chosen) ?? 0);
  const device = devices?.[index];
  const mine = updating && device && updating.id === device.id ? updating : null;
  useEffect(() => {
    if (!mine || !device) return;
    if (device.online && device.state?.version === mine.to) { setUpdating(null); setToast({ text: 'Updated to ' + mine.to + '.' }); }
    else if (!device.online && !mine.offline) setUpdating({ ...mine, offline: true });
  }, [devices]);
  const command = async (id, name, value) => {
    const sent = await request('/api/devices/command', { id, name, value });
    if (sent.ok) load();
    return sent;
  };
  const control = async (name, value) => {
    const sent = await command(device.id, name, value);
    setToast(sent.ok ? { text: 'Sent to your AI Pet.' } : { text: sent.error, bad: true });
  };
  async function remove() {
    if (!window.confirm('Remove this AI Pet? It will need a new code to connect again.')) return;
    const sent = await request('/api/devices/revoke', { id: device.id });
    setToast(sent.ok ? { text: 'Removed. Your AI Pet will show a new code.' } : { text: sent.error, bad: true });
    load();
  }

  return <div className="gotchi">
    {loadError && <p className="g-banner" role="alert">{loadError}</p>}
    {devices === null && !loadError && <p className="g-banner">Looking for your AI Pet…</p>}
    {devices?.length === 0 && <div className="g-single">
      <section className="g-card g-welcome">
        <div className="g-screen offline" aria-hidden="true"><i/><i/></div>
        <h2>Pair your AI Pet</h2>
        <PairForm onPaired={load}/>
      </section>
    </div>}
    {device && <>
      {devices.length > 1 && <div className="g-pills g-devices" role="group" aria-label="Choose an AI Pet">
        {devices.map((d, i) => <button type="button" key={d.id} aria-pressed={i === index} onClick={() => setChosen(d.id)}>AI Pet {i + 1}{d.online ? ' ●' : ''}</button>)}
      </div>}
      <div className="g-pills g-views" role="tablist" aria-label="Sections">
        {[['pet', 'Pet'], ['widgets', 'Widgets'], ['settings', 'Settings']].map(([name, label]) =>
          <button type="button" role="tab" key={name} aria-selected={view === name} aria-pressed={view === name} onClick={() => setView(name)}>{label}</button>)}
      </div>
      {/* Keyed so a half-typed message never moves to another AI Pet. */}
      {mine && <div className="g-single g-progress-wrap"><UpdateProgress updating={mine} device={device} onDismiss={() => setUpdating(null)}/></div>}
      <div className="g-grid" key={device.id}>
        {view === 'pet' && <>
          <div className="g-column">
            <Hero device={device} name={'AI Pet ' + (index + 1)} latest={latest} onUpdate={() => setView('settings')}/>
          </div>
          <div className="g-column">
            <Composer device={device} send={(name, value) => command(device.id, name, value)}/>
            <PictureCard device={device}/>
          </div>
        </>}
        {view === 'widgets' && (device.online && device.state.widgets ? <>
          <div className="g-column">
            <TimerCard state={device.state} send={control}/>
            {device.state.alarms.length === 3 && <AlarmCard state={device.state} send={control}/>}
          </div>
          <div className="g-column">
            <WidgetsCard state={device.state} send={control}/>
            <PetCard state={device.state} send={control}/>
            <ToysCard state={device.state} send={control}/>
            <MusicLibrary/>
          </div>
        </> : <div className="g-column"><p className="g-note bad">{device.online ? 'Your AI Pet needs the latest update for widgets.' : 'Your AI Pet is offline. Widgets appear when it connects.'}</p></div>)}
        {view === 'settings' && <>
          <div className="g-column">{device.online && <Controls state={device.state} send={control}/>}</div>
          <div className="g-column">
            <UpdateCard device={device} send={control} setToast={setToast} latest={latest} reloadLatest={reloadLatest} onStart={to => startUpdate(device.id, to)} updating={mine}/>
            <details className="g-card g-more">
              <summary>Pair another AI Pet</summary>
              <PairForm onPaired={load}/>
            </details>
            <details className="g-card g-more g-danger">
              <summary>Remove this AI Pet</summary>
              <p className="g-muted">It stops working with your account until you enter its new code.</p>
              <button type="button" onClick={remove}>Remove AI Pet {index + 1}</button>
            </details>
          </div>
        </>}
      </div>
    </>}
    {toast && <div className={'g-toast' + (toast.bad ? ' bad' : '')} role="status">{toast.text}</div>}
  </div>;
}
