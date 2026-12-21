import React from 'react';
import { Icon } from './icons.jsx';
import { InstallCard } from './install.jsx';

const SECTIONS = [
  ['Getting started', [
    ['Switch on', 'Press and hold the power key. Kuku shows its face. Hold the power key about 2 seconds and let go to switch off.'],
    ['Connect to Wi-Fi', 'On first start the AI Pet asks you to set up Wi-Fi from your phone. Later, swipe down from the top to open the control panel and pick a saved network, scan for one, or forget one.'],
    ['Pair with this website', 'The AI Pet shows a 6-digit code. Enter it on the My AI Pet tab. If you remove the AI Pet from the website, it shows a new code by itself.'],
    ['Pet key', 'The website can ask for a second key before it shows your AI Pet or Music, so having the chat key is not enough. It is set once on the server (a secret named PET_KEY). The Lock button at the top locks the pet pages again.'],
    ['Turn on Web', 'Open the control panel and switch Web on. Without it the website cannot send messages, widgets or music. It is remembered.'],
  ]],
  ['Talking to Kuku', [
    ['Start', 'Tap the screen (or the BOOT button) once. Kuku listens.'],
    ['Send', 'Stop talking for about 1.5 seconds and it sends by itself, or tap again to send at once.'],
    ['Stop a reply', 'Tap while Kuku is speaking. The Cancel button works while listening, waiting or talking. Repeat plays the last answer again for 20 seconds.'],
    ['Say it to Kuku', '“Play music”, “next song” and “stop the music” work by voice with no AI.'],
  ]],
  ['Playing with the face', [
    ['Slide a finger', 'Heart eyes.'],
    ['Hold a finger', 'Kuku laughs.'],
    ['Shake', 'Kuku gets dizzy.'],
    ['Tilt', 'The eyes follow.'],
    ['Left alone', 'After 2 minutes (you can change this) Kuku dozes and the screen dims. Face down also makes it doze. Touch to wake it.'],
  ]],
  ['Widgets on the AI Pet', [
    ['Open', 'Swipe up from the bottom edge, or swipe sideways (left opens Timer, right opens Dino run). A list of tiles appears.'],
    ['Timer', 'Big countdown, +1, +5 and +10 minutes, Start/Pause and Reset. It rings with a flashing red screen and beeps. Tap to stop.'],
    ['Alarms', 'Three alarms. Each has a time, +1h and +5m buttons, and Off, Once or Daily.'],
    ['Dino run', 'A touch game that works with no Wi-Fi. It keeps your best score.'],
    ['Pet', 'The Pet page shows Kuku’s own face and a Fun bar that runs down with time. Play and Pat fill it, and the face reacts with a different look each time. When Fun is low the face looks bored or sad and Kuku asks for company. The website’s Widgets tab can play and pat too.'],
    ['Music', 'Prev, Play/Pause, Next and Stop for the songs you uploaded. The page does not open by itself.'],
    ['Lock', 'Press and hold the screen for 1.5 seconds to lock widgets (only the face shows) and again to unlock.'],
  ]],
  ['Control panel', [
    ['Open and close', 'Swipe down from the top. Swipe up or tap the cross to close.'],
    ['What is in it', 'Volume, mute, brightness, Wi-Fi, doze time, restart and power off.'],
  ]],
  ['Music', [
    ['Add songs', 'On the Music tab, add MP3 files. They are kept online, not on the AI Pet, so reloading the page or closing it does not stop them.'],
    ['Music note', 'While a song plays, a small green music note bobs beside Kuku’s eyes.'],
    ['Talking during music', 'One touch only wakes the screen. Touch twice quickly to talk to Kuku (or press BOOT). The song waits where it is and goes on by itself when Kuku has finished, or if you cancel.'],
    ['Radio', 'On the Music tab, paste the link of an internet radio stream (MP3 streams only) and press its name. It plays live on the AI Pet and keeps Wi-Fi busy, so it uses more battery than songs.'],
    ['Play', 'Press Play on the website or the buttons on the AI Pet, or say “play music”. The AI Pet needs Wi-Fi.'],
    ['Loop', 'Songs play round and round. One song repeats itself.'],
    ['Stops by itself', 'An alarm or timer stops the music. A conversation only pauses it.'],
    ['Battery', 'The screen dims after 20 seconds while music plays.'],
  ]],
  ['This website', [
    ['Home', 'Send a message to the screen as large text, or as voice that Kuku reads aloud, or send a picture. See its status and battery, and use Repeat, Cancel, Mute and Restart.'],
    ['Long messages', 'A long message scrolls by itself on the AI Pet. Drag it up or down with a finger to read at your own pace; a small bar on the right shows where you are. Tap to close.'],
    ['Pictures', 'On Home, tap Picture and choose one. It is shrunk to the screen’s size and shown on the AI Pet. Tap it to close.'],
    ['Widgets', 'Control Timer and Alarms, open any widget screen on the AI Pet, lock widgets, and see best scores.'],
    ['Settings', 'About you, volume, brightness, doze time, Wi-Fi and software updates. Tap a row to open it.'],
    ['Browser Kuku', 'Chat with Kuku on screen without the AI Pet.'],
  ]],
  ['If something is wrong', [
    ['“Not connected”', 'Switch Web on in the control panel and check the Wi-Fi.'],
    ['Needs the latest update', 'The AI Pet’s software is older than the website. Ask the owner to update it.'],
    ['Screen is dark', 'It is dozing. Touch it.'],
    ['Battery', 'There is no charge indicator. At 15% (and again at 5%) the screen wakes and says the battery is low: charge it.'],
  ]],
];


// The AI Pet's real screen (drawn by the same code as the device), with a finger or arrow showing the move.
const GESTURES = {
  tap: { label: 'Tap', note: 'Tap once' },
  hold: { label: 'Hold', note: 'Hold 1.5 s' },
  'swipe-up': { label: 'Swipe up', note: 'From the bottom edge' },
  'swipe-down': { label: 'Swipe down', note: 'From the top edge' },
  'swipe-side': { label: 'Swipe sideways', note: 'Left or right' },
  slide: { label: 'Slide a finger', note: 'Across the face' },
  shake: { label: 'Shake', note: 'Give it a shake' },
  tilt: { label: 'Tilt', note: 'Eyes follow' },
};
function Gesture({ kind, face = 'neutral' }) {
  const g = GESTURES[kind];
  const arrow = 'M0 0';
  return <figure className="g-gesture">
    <svg viewBox="0 0 200 170" role="img" aria-label={g.label}>
      <defs><marker id={'ah-' + kind} viewBox="0 0 10 10" refX="7" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse"><path d="M0 0 10 5 0 10z" fill="#ffd166"/></marker></defs>
      <rect x="24" y="14" width="152" height="124" rx="22" fill="#1a2447" stroke="#36457f" strokeWidth="3"/>
      <image href={'/guide/face-' + face + '.png'} x="30" y="20" width="140" height="112" preserveAspectRatio="xMidYMid slice"/>
      {kind === 'swipe-up' && <path d="M100 160V92" stroke="#ffd166" strokeWidth="5" strokeLinecap="round" fill="none" markerEnd={'url(#ah-' + kind + ')'}/>}
      {kind === 'swipe-down' && <path d="M100 6V68" stroke="#ffd166" strokeWidth="5" strokeLinecap="round" fill="none" markerEnd={'url(#ah-' + kind + ')'}/>}
      {kind === 'swipe-side' && <path d="M52 76H148" stroke="#ffd166" strokeWidth="5" strokeLinecap="round" fill="none" markerStart={'url(#ah-' + kind + ')'} markerEnd={'url(#ah-' + kind + ')'}/>}
      {kind === 'slide' && <path d="M50 90C80 60 120 60 150 90" stroke="#ffd166" strokeWidth="5" strokeLinecap="round" fill="none" strokeDasharray="1 10" markerEnd={'url(#ah-' + kind + ')'}/>}
      {(kind === 'tap' || kind === 'hold') && <><circle cx="100" cy="82" r={kind === 'hold' ? 26 : 16} fill="#ffd16655" stroke="#ffd166" strokeWidth="4"/><circle cx="100" cy="82" r="6" fill="#ffd166"/></>}
      {kind === 'shake' && <><path d="M8 60q-6 22 0 44M0 70q-5 14 0 28" stroke="#ffd166" strokeWidth="4" strokeLinecap="round" fill="none"/><path d="M192 60q6 22 0 44M200 70q5 14 0 28" stroke="#ffd166" strokeWidth="4" strokeLinecap="round" fill="none"/></>}
      {kind === 'tilt' && <path d="M40 158Q100 128 160 158" stroke="#ffd166" strokeWidth="5" strokeLinecap="round" fill="none" markerEnd={'url(#ah-' + kind + ')'}/>}
    </svg>
    <figcaption><b>{g.label}</b><span>{g.note}</span></figcaption>
  </figure>;
}
function Gestures({ items }) { return <div className="g-gestures">{items.map(([kind, face]) => <Gesture key={kind} kind={kind} face={face}/>)}</div>; }

function Faces({ items }) {
  return <div className="g-faces">{items.map(([name, label]) => <figure key={name}><img src={'/guide/face-' + name + '.png'} alt={label + ' face'} width="296" height="240" loading="lazy"/><figcaption>{label}</figcaption></figure>)}</div>;
}

function Steps({ items }) {
  return <ol className="g-flow">{items.map(([icon, title, text]) => <li key={title}><span className="g-flow-icon"><Icon name={icon} size="22px"/></span><div><b>{title}</b><p>{text}</p></div></li>)}</ol>;
}

function Tabs() {
  return <div className="g-tabsample" aria-label="The website's tabs">
    {[['robot', 'My AI Pet', 'Home, Widgets and Settings'], ['music', 'Music', 'Songs and radio'], ['chat', 'Browser Kuku', 'Chat on screen'], ['help', 'Guide', 'This page']].map(([icon, name, text]) =>
      <div key={name}><Icon name={icon} size="22px"/><b>{name}</b><span>{text}</span></div>)}
  </div>;
}

const VISUALS = {
  'Getting started': () => <><Steps items={[
    ['power', '1. Switch on', 'Hold the power key until the face appears.'],
    ['wifi', '2. Wi-Fi', 'Join from your phone the first time, or swipe down for the control panel.'],
    ['key', '3. Pair', 'Enter the 6-digit code on My AI Pet.'],
    ['bolt', '4. Web on', 'Switch Web on in the control panel so the website can reach it.'],
  ]}/></>,
  'Talking to Kuku': () => <><Gestures items={[['tap', 'listening']]}/><Steps items={[
    ['mic', 'Tap and talk', 'The face looks up and listens.'],
    ['send', 'Pause to send', 'After 1.5 seconds of quiet it sends by itself. Tap again to send at once.'],
    ['stop', 'Tap to stop', 'Tap while Kuku is speaking to stop the reply.'],
  ]}/></>,
  'Playing with the face': () => <><Gestures items={[['slide', 'loving'], ['hold', 'laughing'], ['shake', 'dizzy'], ['tilt', 'neutral']]}/>
    <Faces items={[['neutral', 'Calm'], ['happy', 'Happy'], ['laughing', 'Laughing'], ['loving', 'Loving'], ['wink', 'Wink'], ['cool', 'Cool'], ['shy', 'Shy'], ['excited', 'Excited'], ['surprised', 'Surprised'], ['sad', 'Sad'], ['angry', 'Angry'], ['bored', 'Bored'], ['confused', 'Confused'], ['dizzy', 'Dizzy'], ['sleeping', 'Asleep'], ['thinking', 'Thinking'], ['listening', 'Listening'], ['speaking', 'Speaking']]}/></>,
  'Widgets on the AI Pet': () => <Gestures items={[['swipe-up', 'neutral'], ['swipe-side', 'neutral'], ['hold', 'neutral']]}/>,
  'Control panel': () => <Gestures items={[['swipe-down', 'neutral'], ['swipe-up', 'neutral']]}/>,
  'This website': () => <Tabs/>,
};

export default function UserGuide({ install }) {
  return <div className="gotchi"><div className="g-single">
    <section className="g-card"><h2>How your AI Pet works</h2>
      <p className="g-muted">A short guide for new users, with pictures. The faces and moves below are drawn the way the AI Pet shows them.</p></section>
    {install && <section className="g-card"><h3>Install on your phone</h3>
      <p className="g-muted">Put Kuku on your home screen so it opens like an app, full screen.</p>
      <InstallCard install={install}/></section>}
    {SECTIONS.map(([title, rows]) => <section className="g-card" key={title}>
      <h3>{title}</h3>
      {VISUALS[title]?.()}
      <dl className="g-guide">{rows.map(([term, text]) => <div key={term}><dt>{term}</dt><dd>{text}</dd></div>)}</dl>
    </section>)}
  </div></div>;
}
