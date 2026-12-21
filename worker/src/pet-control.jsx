import { Icon } from './icons.jsx';
import { useInstall } from './install.jsx';
import UserGuide from './user-guide.jsx';
import React, { useEffect, useRef, useState } from 'react';
import { Button } from './components/ui/button.jsx';
import './pet-control.css';
import MusicLibrary from './music-player.jsx';
import GotchiDashboard from './gotchi-dashboard.jsx';

const icons = ['star-fill', 'circle-fill', 'heart', 'diamond'];
function Face({ mood, state, onPet }) {
  const emotion = state === 'listening' ? 'curious' : state === 'thinking' ? 'curious' : mood;
  return <button className={'pet-face '+emotion+' '+state} onClick={onPet} aria-label="Pet Kuku" title="Pet Kuku"><span className="pet-antenna left"/><span className="pet-antenna right"/><span className="pet-screen"><span className="pet-eyes"><i/><i/></span><span className="pet-mouth"/></span><span className="pet-cheek c1"/><span className="pet-cheek c2"/></button>;
}
function deviceId() { let id = localStorage.getItem('kuku.deviceId'); if (!id) { id = crypto.randomUUID(); localStorage.setItem('kuku.deviceId', id); } return id; }
function BrowserKuku() {
 const [state,setState]=useState('idle'), [mood,setMood]=useState('neutral'), [notice,setNotice]=useState('Ready to play.'), [answer,setAnswer]=useState(''), [prompt,setPrompt]=useState(''), [game,setGame]=useState(''), [sequence,setSequence]=useState([]), [input,setInput]=useState([]), [flash,setFlash]=useState(-1), [gameText,setGameText]=useState(''), [busyGame,setBusyGame]=useState(false);
 const recorder=useRef(null), stream=useRef(null), chunks=useRef([]), request=useRef(null), operation=useRef(0), timers=useRef([]), history=useRef([]);
 function clearTimers(){timers.current.forEach(clearTimeout);timers.current=[];}
 function later(fn,ms){timers.current.push(setTimeout(fn,ms));}
 function cancel(){operation.current++; request.current?.abort();request.current=null; if(recorder.current && recorder.current.state!=='inactive'){recorder.current.onstop=null;recorder.current.stop();}stream.current?.getTracks().forEach(t=>t.stop());stream.current=null;clearTimers();setBusyGame(false);setFlash(-1);setState('idle');setNotice('Cancelled.');}
 useEffect(()=>()=>{operation.current++;request.current?.abort();if(recorder.current?.state!=='inactive')recorder.current?.stop();stream.current?.getTracks().forEach(t=>t.stop());clearTimers();},[]);
 // Replies on the website are text only; the voice is for the AI Pet.
 async function send(body, voice=false){ const token=++operation.current; const controller=new AbortController(); request.current=controller;setState('thinking');setNotice('Kuku is thinking…');try{const res=await fetch(voice?'/v1/voice?text_only=1':'/v1/chat',{method:'POST',headers:{'X-Device-Id':deviceId(),...(!voice?{'Content-Type':'application/json'}:{})},body,signal:controller.signal});const data=await res.json();if(token!==operation.current)return;if(!res.ok)throw Error(data.text_out||data.error||'Request failed');setAnswer(data.text_out||'');setMood(data.emotion||'neutral');if(voice && data.text_in) history.current=[...history.current,{role:'user',content:data.text_in},{role:'assistant',content:data.text_out}].slice(-8);else if(!voice){const p=JSON.parse(body).prompt;history.current=[...history.current,{role:'user',content:p},{role:'assistant',content:data.text_out}].slice(-8);}setState('idle');setNotice('Answer ready.');}catch(e){if(token===operation.current){setState('idle');setNotice(e.name==='AbortError'?'Cancelled.':e.message);}}finally{if(token===operation.current)request.current=null;}}
 async function record(){if(state==='listening'){if(recorder.current?.state==='recording')recorder.current.stop();return;}if(state!=='idle')return;const token=++operation.current;try{setState('opening');setNotice('Opening microphone…');const s=await navigator.mediaDevices.getUserMedia({audio:true});if(token!==operation.current){s.getTracks().forEach(t=>t.stop());return;}stream.current=s;const r=new MediaRecorder(s);recorder.current=r;chunks.current=[];r.ondataavailable=e=>{if(e.data.size)chunks.current.push(e.data)};r.onstop=()=>{s.getTracks().forEach(t=>t.stop());stream.current=null;if(token!==operation.current)return;const form=new FormData();form.append('audio',new Blob(chunks.current,{type:r.mimeType||'audio/webm'}),'recording.webm');form.append('mode','pet');form.append('history',JSON.stringify(history.current));send(form,true);};r.start();setState('listening');setNotice('Listening on this phone. Tap Done when finished.');}catch(e){if(token===operation.current){setState('idle');setNotice('Microphone unavailable. Check browser permission.');}}}
 function ask(e){e.preventDefault();if(!prompt.trim()||state!=='idle')return;const text=prompt.trim();setPrompt('');send(JSON.stringify({prompt:text,mode:'pet',history:history.current}));}
 function pet(){if(state!=='idle')return;setMood('happy');setNotice('Kuku likes that!');later(()=>{setMood('neutral');setNotice('Ready to play.');},2200);}
 function showSequence(seq){clearTimers();setBusyGame(true);setInput([]);setGameText('Watch Kuku’s sequence');seq.forEach((n,i)=>{later(()=>setFlash(n),650+i*800);later(()=>setFlash(-1),1150+i*800);});later(()=>{setBusyGame(false);setGameText('Your turn: tap the same sequence');},650+seq.length*800);}
 function startGame(name){cancel();setNotice('Let’s play!');setGame(name);setMood('playful');if(name==='copy'){const seq=[Math.floor(Math.random()*4)];setSequence(seq);showSequence(seq);}else setGameText('Choose your move.');}
 function chooseCopy(n){if(busyGame)return;const next=[...input,n];if(sequence[next.length-1]!==n){setMood('surprised');setGameText('Good try! Start a new round.');setBusyGame(true);return;}setInput(next);if(next.length===sequence.length){setMood('happy');setGameText('Nice! One more…');setBusyGame(true);const seq=[...sequence,Math.floor(Math.random()*4)];setSequence(seq);later(()=>showSequence(seq),1100);}}
 function rps(choice){const options=['Rock','Paper','Scissors'];const theirs=options[Math.floor(Math.random()*3)];const a=options.indexOf(choice),b=options.indexOf(theirs);const result=a===b?'A tie!':(a-b+3)%3===1?'You win!':'Kuku wins!';setGameText(`You: ${choice} · Kuku: ${theirs}. ${result}`);setMood('happy');}
 return <div className="pet-layout"><section className="pet-hero"><div className="pet-copy"><span className="pet-kicker">YOUR LITTLE DESK COMPANION</span><h1>Meet your<br/><em>playful sidekick.</em></h1><p>Talk, play, and spend a little time with Kuku.</p></div><div className="pet-stage"><div className="stage-glow"/><Face mood={mood} state={state} onPet={pet}/><div className="pet-shadow"/><span className="stage-caption">Tap Kuku to give a little pet</span></div><div className="pet-status" role="status" aria-live="polite"><span className={'status-dot '+state}/>{notice}</div>{answer&&<div className="pet-answer"><span>KUKU SAID</span><p>{answer}</p></div>}</section><section className="pet-panel"><div className="panel-heading"><div><span className="pet-kicker">YOUR CONTROL ROOM</span><h2>Time with Kuku</h2></div><span className="panel-sparkle"><Icon name="bolt"/></span></div><div className="prototype-note"><strong>Preview on this browser</strong><p>The controls here drive the on-screen Kuku, using this device’s microphone; replies are shown as text. To control your physical AI Pet, open My AI Pet at the top.</p></div><div className="control-section"><div className="section-heading"><h3>Talk together</h3><span>SPEAK OR TYPE</span></div><div className="pet-actions"><Button className="pet-primary" onClick={record} disabled={!['idle','listening'].includes(state)}>{state==='listening'?<><Icon name="stop"/> Done recording</>:<><Icon name="mic"/> Talk to Kuku</>}</Button><Button variant="outline" onClick={cancel} disabled={state==='idle'}><Icon name="close"/> Cancel</Button></div><form className="pet-form" onSubmit={ask}><label htmlFor="pet-prompt">Or send a message</label><div><input id="pet-prompt" value={prompt} onChange={e=>setPrompt(e.target.value)} maxLength={5000} placeholder="Ask Kuku something…"/><Button className="pet-send" disabled={state!=='idle'||!prompt.trim()}>Send</Button></div></form></div><div className="control-section"><div className="section-heading"><h3>Play a little</h3><span>NO AI REQUIRED</span></div><div className="game-picks"><Button variant="outline" onClick={()=>startGame('copy')}><Icon name="robot"/> Copy Kuku</Button><Button variant="outline" onClick={()=>startGame('rps')}><Icon name="pat"/> Rock paper scissors</Button></div>{game&&<div className="game-area"><div className="game-title"><strong>{game==='copy'?'Copy Kuku':'Rock paper scissors'}</strong><button onClick={()=>{clearTimers();setGame('');setBusyGame(false);setMood('neutral')}} aria-label="Close game"><Icon name="close"/></button></div><p aria-live="polite">{gameText}</p>{game==='copy'?<div className="game-grid">{icons.map((icon,i)=><button type="button" key={i} className={'game-tile tile-'+i+(flash===i?' lit':'')} onClick={()=>chooseCopy(i)} disabled={busyGame} aria-label={'Pattern '+(i+1)}><Icon name={icon}/></button>)}</div>:<div className="game-picks">{['Rock','Paper','Scissors'].map(x=><Button key={x} variant="outline" onClick={()=>rps(x)}>{x}</Button>)}</div>}{game==='copy'&&busyGame&&gameText.startsWith('Good')&&<Button variant="outline" onClick={()=>startGame('copy')}>Play again</Button>}</div>}</div><p className="pet-footnote">The games and face run locally in this browser. Voice and text use the Kuku API.</p></section></div>
}

// The AI Pet's own key, separate from the chat key. Shown until it is entered (when the server has one).
function PetKey({ onUnlocked }) {
  const [key, setKey] = useState(''), [busy, setBusy] = useState(false), [error, setError] = useState('');
  async function submit(event) {
    event.preventDefault(); setBusy(true); setError('');
    try {
      const response = await fetch('/api/pet/unlock', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ petKey: key }) });
      const data = await response.json().catch(() => ({}));
      if (response.ok) { setKey(''); onUnlocked(); } else setError(data.error || 'That did not work.');
    } catch { setError('No connection. Try again.'); }
    setBusy(false);
  }
  return <div className="gotchi"><div className="g-single"><form className="g-card g-lock" onSubmit={submit}>
    <h3>Pet key</h3>
    <p className="g-note">Your AI Pet has its own key, different from the chat key. Enter it to see and control your pet.</p>
    <input type="password" autoComplete="off" value={key} onChange={event => setKey(event.target.value)} placeholder="Pet key" aria-label="Pet key" autoFocus/>
    <button className="g-primary" disabled={!key || busy}>{busy ? 'Checking…' : 'Unlock'}</button>
    <p className="g-note bad" role="alert">{error}</p>
  </form></div></div>;
}

// Your AI Pet comes first; the on-screen Kuku keeps its own tab.
export default function PetControl() {
  const [tab, setTab] = useState(() => window.location.hash === '#browser' ? 'browser' : window.location.hash === '#music' ? 'music' : window.location.hash === '#guide' ? 'guide' : 'gotchi');
  const [lock, setLock] = useState(null);  // null while checking
  const install = useInstall();
  // The phone's own setting, until the owner picks one here.
  const [dark, setDark] = useState(() => { const kept = localStorage.getItem('kuku.petTheme'); return kept ? kept === 'dark' : window.matchMedia('(prefers-color-scheme: dark)').matches; });
  function switchTheme() { localStorage.setItem('kuku.petTheme', dark ? 'light' : 'dark'); setDark(!dark); }
  useEffect(() => {
    fetch('/api/pet/status').then(response => response.json()).then(setLock).catch(() => setLock({ required: false, unlocked: true }));
  }, []);
  async function lockAgain() {
    await fetch('/api/pet/lock', { method: 'POST' }).catch(() => {});
    setLock({ required: true, unlocked: false });
  }
  const choose = name => { setTab(name); window.history.replaceState(null, '', name === 'gotchi' ? window.location.pathname : '#' + name); };
  return <main className={'pet-page' + (tab !== 'browser' ? ' gotchi-mode' + (dark ? ' g-dark' : '') : '')}>
    <header className="pet-nav"><a href="/" className="pet-back"><Icon name="back"/><span>Chat</span></a>
      <div className="pet-tabs" role="tablist">
        <button type="button" role="tab" aria-selected={tab === 'gotchi'} onClick={() => choose('gotchi')}><Icon name="robot"/><span>My AI Pet</span></button>
        <button type="button" role="tab" aria-selected={tab === 'music'} onClick={() => choose('music')}><Icon name="music"/><span>Music</span></button>
        <button type="button" role="tab" aria-selected={tab === 'browser'} onClick={() => choose('browser')}><Icon name="chat"/><span>Browser Kuku</span></button>
        <button type="button" role="tab" aria-selected={tab === 'guide'} onClick={() => choose('guide')}><Icon name="help"/><span>Guide</span></button>
      </div>
      {tab !== 'browser' && <button type="button" className="pet-lock pet-theme" onClick={switchTheme} aria-label={dark ? 'Use light theme' : 'Use dark theme'} title={dark ? 'Use light theme' : 'Use dark theme'}><Icon name={dark ? 'sun' : 'moon'}/></button>}
      {lock?.required && lock.unlocked && <button type="button" className="pet-lock" onClick={lockAgain}><Icon name="lock"/> <span>Lock</span></button>}
      {!install.installed && tab !== 'guide' && <button type="button" className="pet-lock pet-install" onClick={() => choose('guide')} aria-label="Install app"><Icon name="install"/><span>Install</span></button>}
    </header>
    {(tab === 'gotchi' || tab === 'music') && (lock === null || (lock.required && !lock.unlocked)) ? (lock === null ? null : <PetKey onUnlocked={() => setLock({ required: true, unlocked: true })}/>)
      : tab === 'gotchi' ? <GotchiDashboard onMusic={() => choose('music')}/> : tab === 'music' ? <div className="gotchi"><div className="g-single"><MusicLibrary/></div></div> : tab === 'guide' ? <UserGuide install={install}/> : <BrowserKuku/>}
  </main>;
}
