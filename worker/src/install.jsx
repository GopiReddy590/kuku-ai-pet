import React, { useEffect, useState } from 'react';
import { Icon } from './icons.jsx';

// "Install app": Chrome and Android offer a real prompt; iPhone and iPad only have Share > Add to Home Screen.
export function useInstall() {
  const [prompt, setPrompt] = useState(null);
  const [installed, setInstalled] = useState(() => window.matchMedia?.('(display-mode: standalone)').matches || window.navigator.standalone === true);
  useEffect(() => {
    if ('serviceWorker' in navigator) navigator.serviceWorker.register('/sw.js').catch(() => {});
    const before = event => { event.preventDefault(); setPrompt(event); };
    const done = () => { setInstalled(true); setPrompt(null); };
    window.addEventListener('beforeinstallprompt', before);
    window.addEventListener('appinstalled', done);
    return () => { window.removeEventListener('beforeinstallprompt', before); window.removeEventListener('appinstalled', done); };
  }, []);
  const apple = /iphone|ipad|ipod/i.test(navigator.userAgent) || (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1);
  async function install() {
    if (!prompt) return false;
    prompt.prompt();
    await prompt.userChoice.catch(() => {});
    setPrompt(null);
    return true;
  }
  return { installed, canPrompt: Boolean(prompt), apple, install };
}

// A card with the install button, or the steps for iPhone, or nothing once installed.
export function InstallCard({ install }) {
  const [help, setHelp] = useState(false);
  if (install.installed) return <p className="g-note good"><Icon name="check"/> Installed. Open Kuku from your home screen.</p>;
  return <div className="g-install">
    <button type="button" className="g-primary" onClick={async () => { if (!(await install.install())) setHelp(true); }}><Icon name="install"/> Install Kuku on this phone</button>
    {(help || install.apple) && <ol className="g-steps">
      {install.apple
        ? <><li>Open this page in <b>Safari</b>.</li><li>Tap the <b>Share</b> button <Icon name="share"/>.</li><li>Choose <b>Add to Home Screen</b>, then <b>Add</b>.</li></>
        : <><li>Open the browser menu <Icon name="menu"/>.</li><li>Choose <b>Install app</b> or <b>Add to Home screen</b>.</li><li>Confirm. Kuku appears with the other apps.</li></>}
    </ol>}
  </div>;
}
