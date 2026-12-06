import { Icon } from './icons.jsx';
import React, { useEffect, useRef, useState } from 'react';

// Songs are uploaded once to your AI Pet's online storage (not to the AI Pet itself). Playing happens on the
// AI Pet's speaker, from there, so this page can be closed or minimised.
const PIECE = 120 * 1000;
const megabytes = bytes => (bytes / 1048576).toFixed(1) + ' MB';
const post = (path, body, init = {}) => fetch(path, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body), ...init });

export default function MusicLibrary() {
  const [pet, setPet] = useState(null);       // the AI Pet: { id, online, state, music }
  const [loaded, setLoaded] = useState(false);
  const [busy, setBusy] = useState('');
  const [message, setMessage] = useState('');
  const [bad, setBad] = useState(false);
  const [stationName, setStationName] = useState('');
  const [stationUrl, setStationUrl] = useState('');
  const input = useRef(null);

  async function load() {
    try {
      const data = await (await fetch('/api/devices')).json();
      setPet(data.devices?.[0] || null);
    } catch { /* keeps what it has */ }
    setLoaded(true);
  }
  useEffect(() => {
    load();
    const timer = setInterval(load, 3000);
    return () => clearInterval(timer);
  }, []);

  const say = (text, isBad = false) => { setMessage(text); setBad(isBad); };
  async function send(action, extra = {}) {
    const response = await post('/api/devices/command', { id: pet.id, name: 'music', value: { action, ...extra } });
    const data = await response.json().catch(() => ({}));
    if (!response.ok) say(data.error || 'That did not work.', true); else say('');
    load();
  }

  async function upload(event) {
    const files = [...(event.target.files || [])];
    event.target.value = '';
    for (const file of files) {
      try {
        setBusy(`Uploading ${file.name}…`);
        const begin = await (await post('/api/devices/music/begin', { id: pet.id, name: file.name, size: file.size })).json();
        if (begin.error) throw new Error(begin.error);
        for (let offset = 0, n = 0; offset < file.size; offset += PIECE, n++) {
          const response = await fetch(`/api/devices/music/chunk?id=${pet.id}&song=${begin.id}&n=${n}`, { method: 'POST', headers: { 'Content-Type': 'application/octet-stream' }, body: await file.slice(offset, offset + PIECE).arrayBuffer() });
          const data = await response.json();
          if (!response.ok) throw new Error(data.error || 'Upload failed.');
          setBusy(`Uploading ${file.name}… ${Math.min(100, Math.round(((offset + PIECE) / file.size) * 100))}%`);
        }
        const done = await (await post('/api/devices/music/finish', { id: pet.id, song: begin.id })).json();
        if (done.error) throw new Error(done.error);
        say('');
      } catch (e) { say(e.message, true); break; }
    }
    setBusy('');
    load();
  }

  async function remove(song) {
    if (!window.confirm(`Remove “${song.name}”?`)) return;
    const response = await post('/api/devices/music/delete', { id: pet.id, song: song.id });
    const data = await response.json().catch(() => ({}));
    if (!response.ok) say(data.error || 'Could not remove it.', true);
    load();
  }

  async function addStation(event) {
    event.preventDefault();
    const response = await post('/api/devices/music/station', { id: pet.id, name: stationName, url: stationUrl });
    const data = await response.json().catch(() => ({}));
    if (!response.ok) { say(data.error || 'Could not add the station.', true); return; }
    setStationName(''); setStationUrl(''); say('');
    load();
  }
  async function removeStation(station) {
    if (!window.confirm(`Remove “${station.name}”?`)) return;
    await post('/api/devices/music/station-delete', { id: pet.id, station: station.id });
    load();
  }

  if (!loaded) return <section className="g-card"><h3>Music</h3><p className="g-muted">Looking for your AI Pet…</p></section>;
  if (!pet) return <section className="g-card"><h3>Music</h3><p className="g-muted">Pair your AI Pet first (My AI Pet tab).</p></section>;
  const music = pet.music || { songs: [], index: -1, state: 'stopped' };
  const ready = pet.online && pet.state?.music;
  const playing = music.state === 'playing', paused = music.state === 'paused';
  return <section className="g-card g-music">
    <h3>Music</h3>
    <p className="g-muted">Songs play on your AI Pet’s speaker, even when this page is closed. They are kept online, not on the AI Pet. MP3 files only. Songs play in a loop (one song repeats itself). Say “play music”, “next song” or “stop the music” to your AI Pet.</p>
    {!ready && <p className="g-note bad">{pet.online ? 'Your AI Pet needs the latest update for music.' : 'Your AI Pet is offline. Turn on Web on its panel to play songs.'}</p>}
    <div className="g-tiles g-music-controls">
      <button type="button" onClick={() => send('prev')} disabled={!ready || music.state === 'stopped'} aria-label="Previous song"><i><Icon name="prev"/></i>Prev</button>
      <button type="button" onClick={() => send(playing ? 'pause' : paused ? 'resume' : 'play', playing || paused ? {} : { index: Math.max(0, music.index) })} disabled={!ready || !music.songs.length}><i><Icon name={playing ? 'pause' : 'play'}/></i>{playing ? 'Pause' : paused ? 'Resume' : 'Play'}</button>
      <button type="button" onClick={() => send('next')} disabled={!ready || music.state === 'stopped'} aria-label="Next song"><i><Icon name="next"/></i>Next</button>
      <button type="button" onClick={() => send('stop')} disabled={!ready || music.state === 'stopped'}><i><Icon name="stop"/></i>Stop</button>
    </div>
    <ul className="g-songs">
      {music.songs.map((song, i) => <li key={song.id} aria-current={i === music.index && music.state !== 'stopped'}>
        <button type="button" onClick={() => send('play', { index: i })} disabled={!ready}>{i === music.index && music.state !== 'stopped' ? <Icon name={paused ? 'pause' : 'music'}/> : null}{song.name}<small>{megabytes(song.size)}</small></button>
        <button type="button" className="quiet" onClick={() => remove(song)} aria-label={'Remove ' + song.name}>{<Icon name="close"/>}</button>
      </li>)}
    </ul>
    {!music.songs.length && !busy && <p className="g-muted">No songs yet.</p>}
    <h4 className="g-sub">Radio</h4>
    <p className="g-muted">Paste the link of an internet radio stream (MP3 streams only). It plays live on your AI Pet and uses Wi-Fi the whole time.</p>
    <ul className="g-songs">
      {(music.stations || []).map(station => <li key={station.id} aria-current={music.radio === station.id && music.state !== 'stopped'}>
        <button type="button" onClick={() => send('radio', { id: station.id })} disabled={!ready}>{music.radio === station.id && music.state !== 'stopped' ? <Icon name="radio"/> : null}{station.name}</button>
        <button type="button" className="quiet" onClick={() => removeStation(station)} aria-label={'Remove ' + station.name}>{<Icon name="close"/>}</button>
      </li>)}
    </ul>
    <form className="g-station-form" onSubmit={addStation}>
      <input value={stationName} onChange={e => setStationName(e.target.value)} placeholder="Station name" maxLength={40} aria-label="Station name"/>
      <input value={stationUrl} onChange={e => setStationUrl(e.target.value)} placeholder="https://… stream link" aria-label="Stream link" type="url" required/>
      <button type="submit" disabled={!stationUrl}>Add station</button>
    </form>
    <label className="music-upload">{busy || <><Icon name="plus"/> Add songs</>}<input ref={input} type="file" accept="audio/mpeg,.mp3" multiple onChange={upload} disabled={Boolean(busy)} aria-label="Choose MP3 files"/></label>
    {message && <p className={bad ? 'g-note bad' : 'g-muted'} role={bad ? 'alert' : 'status'}>{message}</p>}
  </section>;
}
