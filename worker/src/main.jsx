import React, { useEffect, useId, useRef, useState } from 'react';
import { createRoot } from 'react-dom/client';
import ReactMarkdown from 'react-markdown';
import remarkGfm from 'remark-gfm';
import { Suggestion } from './components/ai-elements/suggestion.jsx';
import { HugeiconsIcon } from '@hugeicons/react';
import { ArrowUp01Icon, AudioLinesIcon, Tick01Icon, ChevronDownIcon, HelpCircleIcon, CloudIcon, CommandIcon, Loading03Icon, Logout01Icon, Menu01Icon, Mic01Icon, Moon01Icon, PlusSignIcon, Search01Icon, SparklesIcon, Sun01Icon, Cancel01Icon, PanelLeftCloseIcon, PanelLeftOpenIcon, UserCircleIcon, BubbleChatIcon, Refresh01Icon, Copy01Icon, ThumbsUpIcon, ThumbsDownIcon, Share01Icon, MoreHorizontalIcon } from '@hugeicons/core-free-icons';
import { Button } from './components/ui/button.jsx';
import { Textarea } from './components/ui/textarea.jsx';
import { DropdownMenu, DropdownMenuTrigger, DropdownMenuContent, DropdownMenuItem, DropdownMenuLabel } from './components/ui/dropdown-menu.jsx';
import { Sheet, SheetTrigger, SheetContent, SheetTitle } from './components/ui/sheet.jsx';
import { Input } from './components/ui/input.jsx';
import { Avatar, AvatarFallback } from './components/ui/avatar.jsx';
import { Breadcrumb, BreadcrumbList, BreadcrumbItem, BreadcrumbPage, BreadcrumbSeparator } from './components/ui/breadcrumb.jsx';
import { Tooltip, TooltipTrigger, TooltipContent, TooltipProvider } from './components/ui/tooltip.jsx';
import './style.css';
import PetControl from './pet-control.jsx';

const makeIcon = icon => function HugeIcon({ size = 18, className }) { return <HugeiconsIcon icon={icon} size={size} className={className} strokeWidth={1.8}/>; };
const ArrowUp = makeIcon(ArrowUp01Icon), AudioLines = makeIcon(AudioLinesIcon), Check = makeIcon(Tick01Icon), ChevronDown = makeIcon(ChevronDownIcon), CircleHelp = makeIcon(HelpCircleIcon), Cloud = makeIcon(CloudIcon), Command = makeIcon(CommandIcon), LoaderCircle = makeIcon(Loading03Icon), LogOut = makeIcon(Logout01Icon), Menu = makeIcon(Menu01Icon), Mic = makeIcon(Mic01Icon), Moon = makeIcon(Moon01Icon), Plus = makeIcon(PlusSignIcon), Search = makeIcon(Search01Icon), Send = makeIcon(ArrowUp01Icon), Sparkles = makeIcon(SparklesIcon), Sun = makeIcon(Sun01Icon), X = makeIcon(Cancel01Icon);

function KukuIcon({ size = 34, emotion = 'neutral' }) {
  const gradient = useId();
  const state = ({ playful: 'happy', caring: 'sad', concerned: 'sad', curious: 'surprised' })[emotion] || emotion;
  const happy = state === 'happy', sad = state === 'sad', sleepy = state === 'sleepy', surprised = state === 'surprised';
  return <svg width={size} height={size} viewBox="0 0 48 48" fill="none" aria-hidden="true">
    <rect x="4" y="7" width="40" height="36" rx="15" fill={`url(#${gradient})`}/>
    <path d="M13 8 10 3M35 8l3-5" stroke="#9C8BEE" strokeWidth="3" strokeLinecap="round"/>
    <rect x="10" y="13" width="28" height="22" rx="10" fill="#211A43"/>
    {sleepy ? <g stroke="#BDEFFF" strokeWidth="2.1" strokeLinecap="round"><path d="M16 24q3 2 6 0"/><path d="M26 24q3 2 6 0"/></g> : happy ? <g stroke="#BDEFFF" strokeWidth="2.4" strokeLinecap="round"><path d="M16 24q3-4 6 0"/><path d="M26 24q3-4 6 0"/></g> : <><ellipse className="kuku-eye" cx="19" cy={sad ? 24 : 23} rx={surprised ? 3 : 2.5} ry={surprised ? 4.8 : sad ? 3 : 4} fill="#BDEFFF"/><ellipse className="kuku-eye" cx="29" cy={sad ? 24 : 23} rx={surprised ? 3 : 2.5} ry={surprised ? 4.8 : sad ? 3 : 4} fill="#BDEFFF"/>{sad && <g stroke="#BDEFFF" strokeWidth="1.2" strokeLinecap="round"><path d="M16 19l5 1"/><path d="M27 20l5-1"/></g>}</>}
    {surprised ? <ellipse cx="24" cy="30" rx="2" ry="2.4" fill="#E6CFFF"/> : <path d={sad ? 'M21 31q3-2 6 0' : sleepy ? 'M22 30h4' : happy ? 'M20 29q4 4 8 0' : 'M21 29q3 2 6 0'} stroke="#E6CFFF" strokeWidth="1.7" strokeLinecap="round"/>}
    <circle cx="13" cy="29" r="2" fill="#F3A4D7" opacity=".7"/><circle cx="35" cy="29" r="2" fill="#F3A4D7" opacity=".7"/>
    <defs><linearGradient id={gradient} x1="6" y1="7" x2="43" y2="45"><stop stopColor="#B8A9FF"/><stop offset="1" stopColor="#6D5BD4"/></linearGradient></defs>
  </svg>;
}
const Retry = makeIcon(Refresh01Icon);
const Copy = makeIcon(Copy01Icon), ThumbsUp = makeIcon(ThumbsUpIcon), ThumbsDown = makeIcon(ThumbsDownIcon), Share = makeIcon(Share01Icon), More = makeIcon(MoreHorizontalIcon);
const PanelClose = makeIcon(PanelLeftCloseIcon), PanelOpen = makeIcon(PanelLeftOpenIcon), UserAvatar = makeIcon(UserCircleIcon), ChatIcon = makeIcon(BubbleChatIcon);
const STORE = 'kuku.chats';
const readChats = () => { try { const v = JSON.parse(localStorage.getItem(STORE) || '[]'); return Array.isArray(v) ? v : []; } catch { return []; } };
const makeId = () => crypto.randomUUID();
function getDeviceId() { let id = localStorage.getItem('kuku.deviceId'); if (!id || !/^[A-Za-z0-9_-]{8,100}$/.test(id)) { id = makeId(); localStorage.setItem('kuku.deviceId', id); } return id; }

function App() {
  const isLogin = window.location.pathname === '/login';
  const [dark, setDark] = useState(() => localStorage.getItem('kuku.theme') === 'dark');
  const [chats, setChats] = useState(readChats);
  const [activeId, setActiveId] = useState(() => readChats()[0]?.id || null);
  const [prompt, setPrompt] = useState('');
  const [busy, setBusy] = useState(false);
  const [mobileOpen, setMobileOpen] = useState(false);
  const [sidebarCollapsed, setSidebarCollapsed] = useState(() => localStorage.getItem('kuku.sidebarCollapsed') === 'true');
  const [query, setQuery] = useState('');
  const [voiceError, setVoiceError] = useState('');
  const [quota, setQuota] = useState(null);
  const [quotaUnavailable, setQuotaUnavailable] = useState(false);
  const [actionNotice, setActionNotice] = useState({});
  const recordStarted = useRef(0);
  const [recording, setRecording] = useState(false);
  const [elapsed, setElapsed] = useState(0);
  const [loginError, setLoginError] = useState('');
  const [loginBusy, setLoginBusy] = useState(false);
  const listRef = useRef(null);
  const recorderRef = useRef(null);
  const streamRef = useRef(null);
  const chunksRef = useRef([]);
  const stopWanted = useRef(false);
  const inputRef = useRef(null);
  const requestRef = useRef(null);  // the question being answered, so it can be stopped
  const chatsRef = useRef(chats);
  chatsRef.current = chats;

  async function refreshQuota() {
    try {
      const response = await fetch('/v1/usage', { headers: { 'X-Device-Id': getDeviceId() }, cache: 'no-store' });
      if (response.status === 401) { location.href = '/login'; return; }
      const data = await response.json();
      if (!response.ok || !Number.isInteger(data.remaining) || !Number.isInteger(data.limit)) throw new Error('Usage unavailable');
      setQuota(data); setQuotaUnavailable(false);
    } catch { setQuotaUnavailable(true); }
  }
  function updateQuota(data) {
    if (Number.isInteger(data?.remaining)) {
      setQuota(prev => ({ limit: prev?.limit || 250, reset_at: prev?.reset_at, remaining: data.remaining }));
      setQuotaUnavailable(false);
    } else { refreshQuota(); }
  }
  useEffect(() => {
    if (isLogin) return;
    refreshQuota();
    const onVisible = () => { if (document.visibilityState === 'visible') refreshQuota(); };
    document.addEventListener('visibilitychange', onVisible);
    const timer = window.setInterval(() => { if (document.visibilityState === 'visible') refreshQuota(); }, 60000);
    return () => { document.removeEventListener('visibilitychange', onVisible); window.clearInterval(timer); };
  }, [isLogin]);
  useEffect(() => {
    document.documentElement.classList.toggle('dark', dark);
    localStorage.setItem('kuku.theme', dark ? 'dark' : 'light');
  }, [dark]);
  useEffect(() => { localStorage.setItem(STORE, JSON.stringify(chats.slice(0, 50).map(c => ({ ...c, messages: c.messages.map(({ audio, audioParts, ...m }) => m) })))); }, [chats]);
  useEffect(() => { const list = listRef.current; if (!list) return; const current = chats.find(c => c.id === activeId); list.scrollTop = current?.messages.length ? list.scrollHeight : 0; }, [chats, busy, activeId]);
  useEffect(() => { if (!recording) return; const t = setInterval(() => setElapsed(n => n + 1), 1000); return () => clearInterval(t); }, [recording]);

  useEffect(() => { localStorage.setItem('kuku.sidebarCollapsed', String(sidebarCollapsed)); }, [sidebarCollapsed]);
  const active = chats.find(c => c.id === activeId);
  const currentEmotion = [...(active?.messages || [])].reverse().find(m => m.role === 'assistant' && !m.pending)?.emotion || 'neutral';
  useEffect(() => { const handler = e => { if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'k') { e.preventDefault(); newChat(); } }; window.addEventListener('keydown', handler); return () => window.removeEventListener('keydown', handler); }, []);
  function newChat() { setActiveId(null); setMobileOpen(false); inputRef.current?.focus(); }
  function patchChat(id, fn) { setChats(prev => prev.map(c => c.id === id ? fn(c) : c)); }
  function ensureChat(text) {
    let c = chatsRef.current.find(item => item.id === activeId);
    if (!c) { c = { id: makeId(), title: text.slice(0, 42), messages: [] }; setChats(prev => [c, ...prev]); setActiveId(c.id); }
    return c;
  }
  const recent = messages => messages.slice(-10).map(({ role, content }) => ({ role, content }));
  async function postText(value = prompt) {
    const text = value.trim(); if (!text || busy) return;
    const c = ensureChat(text); const history = recent(c.messages);
    const user = { role: 'user', content: text };
    patchChat(c.id, prev => ({ ...prev, title: prev.messages.length ? prev.title : text.slice(0, 42), messages: [...prev.messages, user] }));
    setPrompt(''); setMobileOpen(false);
    await ask(c.id, text, history);
  }
  async function ask(chatId, text, history) {
    const controller = new AbortController(); requestRef.current = { controller, chatId }; setBusy(true);
    const reply = fields => patchChat(chatId, prev => ({ ...prev, messages: [...prev.messages, { id: makeId(), createdAt: Date.now(), role: 'assistant', ...fields }] }));
    try {
      const device = getDeviceId();
      const response = await fetch('/v1/chat', { method: 'POST', headers: { 'Content-Type': 'application/json', 'X-Device-Id': device }, body: JSON.stringify({ prompt: text, history }), signal: controller.signal });
      if (response.status === 401) { location.href = '/login'; return; }
      const data = await response.json(); updateQuota(data);
      reply({ content: data.text_out || 'Kuku could not answer just now.', emotion: data.emotion || 'neutral', sources: data.sources?.results || [] });
    } catch {
      if (controller.signal.aborted) { reply({ content: 'Stopped.' }); refreshQuota(); }
      else reply({ content: 'I couldn’t reach Kuku right now. Check your connection and try again.' });
    }
    finally { requestRef.current = null; setBusy(false); }
  }
  function stopReply() { requestRef.current?.controller.abort(); }
  // A voice message that was never turned into text cannot be asked again.
  const canRetry = question => question?.role === 'user' && !question.unheard && question.content !== 'Voice message';
  // Asks the last question again and replaces its answer.
  function retryReply(chat) {
    const question = chat.messages[chat.messages.length - 2];
    if (busy || !canRetry(question)) return;
    patchChat(chat.id, prev => ({ ...prev, messages: prev.messages.slice(0, -1) }));
    ask(chat.id, question.content, recent(chat.messages.slice(0, -2)));
  }
  function renameChat(chat) {
    const title = window.prompt('Rename conversation', chat.title)?.trim();
    if (title) patchChat(chat.id, prev => ({ ...prev, title: title.slice(0, 80) }));
  }
  function deleteChat(chat) {
    if (!window.confirm('Delete "' + chat.title + '"? It is removed from this browser.')) return;
    if (requestRef.current?.chatId === chat.id) stopReply();
    setChats(prev => prev.filter(c => c.id !== chat.id));
    if (activeId === chat.id) setActiveId(null);
  }
  async function submitLogin(e) {
    e.preventDefault(); setLoginBusy(true); setLoginError('');
    try {
      const response = await fetch('/api/login', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ accessKey: e.currentTarget.accessKey.value }) });
      const data = await response.json(); if (!response.ok || !data.success) throw new Error(data.error || 'Could not sign in.');
      location.href = '/';
    } catch (error) { setLoginError(error.message); setLoginBusy(false); }
  }
  async function copyReply(message) {
    try { await navigator.clipboard.writeText(message.content); setActionNotice({ [message.id]: 'Copied' }); }
    catch { setActionNotice({ [message.id]: 'Could not copy. Select the text to copy it.' }); }
  }
  async function shareReply(message) {
    try { if (navigator.share) await navigator.share({ text: message.content }); else { await navigator.clipboard.writeText(message.content); setActionNotice({ [message.id]: 'Copied to share' }); } }
    catch (error) { if (error.name !== 'AbortError') setActionNotice({ [message.id]: 'Could not share this response.' }); }
  }
  function rateReply(chatId, messageId, rating) {
    patchChat(chatId, chat => ({ ...chat, messages: chat.messages.map(message => message.id === messageId ? { ...message, feedback: message.feedback === rating ? null : rating } : message) }));
    setActionNotice({ [messageId]: 'Rating saved on this device' });
  }
  async function logout() { await fetch('/api/logout', { method: 'POST' }); location.href = '/login'; }
  async function beginRecord() {
    setVoiceError('');
    if (!navigator.mediaDevices?.getUserMedia || !window.MediaRecorder) { setVoiceError('Voice recording is unavailable in this browser.'); return; }
    try {
      const stream = await navigator.mediaDevices.getUserMedia({ audio: true }); streamRef.current = stream;
      const mime = ['audio/webm;codecs=opus', 'audio/mp4'].find(t => MediaRecorder.isTypeSupported(t));
      const recorder = new MediaRecorder(stream, mime ? { mimeType: mime } : undefined); recorderRef.current = recorder; chunksRef.current = []; stopWanted.current = false;
      recorder.ondataavailable = e => { if (e.data.size) chunksRef.current.push(e.data); };
      recorder.onstop = async () => {
        stream.getTracks().forEach(t => t.stop()); setRecording(false); setElapsed(0);
        if (!stopWanted.current) return;
        const file = new File(chunksRef.current, 'recording.' + (recorder.mimeType.includes('mp4') ? 'mp4' : 'webm'), { type: recorder.mimeType || 'audio/webm' });
        if (!file.size || file.size > 10 * 1024 * 1024) { setVoiceError('Recording must be under 10 MB. Please try again.'); return; }
        const c = ensureChat('Voice message'); const history = c.messages.slice(-10).map(({ role, content }) => ({ role, content })); const device = getDeviceId();
        const form = new FormData(); form.set('audio', file); form.set('duration_ms', String(Math.max(1, Date.now() - recordStarted.current))); form.set('history', JSON.stringify(history));
        const pendingId = makeId(), voiceId = makeId(); patchChat(c.id, prev => ({ ...prev, messages: [...prev.messages, { id: voiceId, role: 'user', content: 'Voice message', unheard: true }, { id: pendingId, createdAt: Date.now(), role: 'assistant', content: 'Listening to your message…', pending: true }] })); setBusy(true);
        const controller = new AbortController(); requestRef.current = { controller, chatId: c.id };
        try {
          const response = await fetch('/v1/voice?text_only=1', { method: 'POST', headers: { 'X-Device-Id': device }, body: form, signal: controller.signal }); if (response.status === 401) { location.href = '/login'; return; }
          const data = await response.json(); updateQuota(data); patchChat(c.id, prev => ({ ...prev, messages: prev.messages.map(m => m.id === pendingId ? { ...m, content: data.text_out || 'Kuku could not answer just now.', pending: false, emotion: data.emotion || 'neutral', sources: data.sources?.results || [] } : m).map(m => m.id === voiceId && data.text_in ? { ...m, content: data.text_in, unheard: false } : m) }));
        } catch { const content = controller.signal.aborted ? 'Stopped.' : 'Voice request failed. Please try again.'; patchChat(c.id, prev => ({ ...prev, messages: prev.messages.map(m => m.id === pendingId ? { ...m, content, pending: false } : m) })); }
        finally { requestRef.current = null; setBusy(false); }
      };
      recordStarted.current = Date.now(); recorder.start(250); setElapsed(0); setRecording(true);
    } catch (e) { setVoiceError('Microphone unavailable: ' + e.message); }
  }
  function stopRecord(send) { if (!recorderRef.current || recorderRef.current.state === 'inactive') return; stopWanted.current = send; recorderRef.current.stop(); }

  if (isLogin) return <div className="login-page"><div className="login-glow glow-one"/><div className="login-glow glow-two"/><Button variant="ghost" size="icon" className="login-theme" onClick={() => setDark(!dark)} aria-label="Switch theme">{dark ? <Sun/> : <Moon/>}</Button><section className="login-card"><div className="brand-mark login-brand"><KukuIcon size={66}/></div><div className="eyebrow">YOUR PERSONAL AI COMPANION</div><h1>Welcome to <span>Kuku</span></h1><p className="login-copy">A little curious. Always here when you need a hand.</p><form onSubmit={submitLogin} className="login-form"><label htmlFor="accessKey">Access key</label><Input id="accessKey" name="accessKey" aria-invalid={!!loginError} aria-describedby={loginError ? "login-error" : undefined} type="password" autoComplete="current-password" placeholder="Enter your access key" required autoFocus/>{loginError && <div id="login-error" className="login-error" role="alert">{loginError}</div>}<Button className="login-submit" size="lg" disabled={loginBusy}>{loginBusy ? <LoaderCircle className="spin"/> : <>Continue <ArrowUp size={17}/></>}</Button></form><p className="login-foot"><CircleHelp size={14}/> Your key is checked securely by Kuku.</p></section><div className="login-bottom">A softer way to get things done <span>✦</span></div></div>;

  const sidebar = <aside className={'sidebar ' + (mobileOpen ? 'sidebar-open ' : '') + (sidebarCollapsed ? 'sidebar-collapsed' : '')}>
      <div className="sidebar-top"><a className="brand" href="/" aria-label="Kuku home"><span className="brand-mark"><KukuIcon size={38}/></span><span>Kuku</span><span className="brand-dot"/></a><Button variant="ghost" size="icon" className="mobile-close" aria-label="Close sidebar" onClick={() => setMobileOpen(false)}><X size={18}/></Button></div>
      <Button variant="secondary" className="new-chat" aria-label="New chat" title="New chat" onClick={newChat}><Plus size={19}/><span className="new-chat-label">New chat</span><span className="shortcut"><Command size={12}/> K</span></Button>
      <a className="pet-nav-link" href="/pet" title="Pet control"><span>✦</span><span className="pet-nav-label">Pet control</span></a><div className="sidebar-section"><span className="sidebar-caption">YOUR SPACE</span><div className="history-label">Recent conversations <span className="history-count">{chats.length}</span></div><button className="rail-search" aria-label="Expand sidebar to search conversations" title="Search conversations" onClick={() => setSidebarCollapsed(false)}><Search size={20}/></button><button className="rail-conversations" aria-label="Show recent conversations" title="Recent conversations" onClick={() => setSidebarCollapsed(false)}><ChatIcon size={20}/></button><label className="history-search"><Search size={16}/><Input className="search-input" value={query} onChange={e => setQuery(e.target.value)} placeholder="Search conversations" aria-label="Search conversations" /></label><nav className="chat-history" aria-label="Recent conversations">{chats.length === 0 && <p className="history-empty">Your conversations will appear here.</p>}{chats.filter(chat => chat.title.toLowerCase().includes(query.toLowerCase())).map(chat => <div key={chat.id} className="history-row"><button className={'history-item ' + (chat.id === activeId ? 'history-active' : '')} title={chat.title} aria-label={chat.title} onClick={() => {setActiveId(chat.id);setMobileOpen(false);}}><span className="history-spark"><ChatIcon size={18}/></span><span className="history-title">{chat.title}</span></button><DropdownMenu><DropdownMenuTrigger render={<Button type="button" variant="ghost" size="icon" className="history-more" aria-label={'Rename or delete ' + chat.title} title="Rename or delete"/>}><More size={17}/></DropdownMenuTrigger><DropdownMenuContent align="end" className="kuku-menu"><DropdownMenuItem onClick={() => renameChat(chat)}>Rename</DropdownMenuItem><DropdownMenuItem onClick={() => deleteChat(chat)}>Delete</DropdownMenuItem></DropdownMenuContent></DropdownMenu></div>)}</nav></div>
      <div className="sidebar-bottom"><button className="account-row" aria-label="Sign out" title="Sign out" onClick={logout}><Avatar className="account-avatar" aria-label="Account initials GR"><AvatarFallback>GR</AvatarFallback></Avatar><span className="account-name">Sign out</span><LogOut size={16}/></button></div>
    </aside>;
  return <Sheet open={mobileOpen} onOpenChange={setMobileOpen}><div className="app-shell">
    <div id="kuku-sidebar" className="desktop-sidebar">{sidebar}</div>
    <SheetContent side="left" className="mobile-sheet" showCloseButton={false}><SheetTitle className="sr-only">Conversations</SheetTitle>{sidebar}</SheetContent>
    <main className="main-panel">
      <header className="topbar"><div className="top-left"><Button variant="ghost" size="icon" className="desktop-sidebar-toggle" onClick={() => setSidebarCollapsed(!sidebarCollapsed)} aria-label={sidebarCollapsed ? "Expand sidebar" : "Collapse sidebar"} aria-expanded={!sidebarCollapsed} aria-controls="kuku-sidebar" title={sidebarCollapsed ? "Expand sidebar" : "Collapse sidebar"}>{sidebarCollapsed ? <PanelOpen size={20}/> : <PanelClose size={20}/>}</Button><SheetTrigger render={<Button variant="ghost" size="icon" className="mobile-menu" aria-label="Open conversations"/>}><Menu size={20}/></SheetTrigger><Breadcrumb className="kuku-breadcrumb"><BreadcrumbList><BreadcrumbItem className="breadcrumb-brand">Kuku</BreadcrumbItem><BreadcrumbSeparator/><BreadcrumbItem className="breadcrumb-current"><BreadcrumbPage title={active?.title || "New conversation"}>{active?.title || "New conversation"}</BreadcrumbPage></BreadcrumbItem></BreadcrumbList></Breadcrumb></div><div className="top-right"><div className="quota-status" role="status" aria-live="polite" title="Kuku requests remaining for this device. Resets daily at midnight UTC. Provider limits are separate.">{quotaUnavailable ? "Usage unavailable" : quota ? <><strong>{quota.remaining}</strong><span> / {quota.limit} left today</span></> : "Checking usage…"}</div><Button variant="ghost" size="icon" onClick={() => setDark(!dark)} aria-label={dark ? "Switch to light mode" : "Switch to dark mode"} title={dark ? "Switch to light mode" : "Switch to dark mode"} className="theme-button">{dark ? <Sun size={18}/> : <Moon size={18}/>}</Button></div></header>
      <section className="conversation" ref={listRef}>
        {!active?.messages.length ? <div className="welcome-panel"><div className="welcome-orbit orbit-a"/><div className="welcome-orbit orbit-b"/><div className="welcome-icon"><KukuIcon size={70}/></div><div className="welcome-kicker">YOUR DESK COMPANION</div><h1>Hello again.<br/><span>What shall we explore?</span></h1><p className="welcome-desc">Ask a question, explore an idea, or just say hello.</p><div className="suggestion-grid"><Suggestion suggestion="What is the weather in Hyderabad right now?" onClick={setPrompt}><span className="suggestion-icon weather-icon"><Cloud size={17}/></span><span><strong>Check the weather</strong><small>Get the latest conditions</small></span><ArrowUp size={15}/></Suggestion><Suggestion suggestion="Help me brainstorm a new idea" onClick={setPrompt}><span className="suggestion-icon idea-icon"><Sparkles size={17}/></span><span><strong>Brainstorm together</strong><small>Let’s make something good</small></span><ArrowUp size={15}/></Suggestion><Suggestion suggestion="Explain something new to me in simple terms" onClick={setPrompt}><span className="suggestion-icon learn-icon"><CircleHelp size={17}/></span><span><strong>Learn something new</strong><small>Curiosity starts anywhere</small></span><ArrowUp size={15}/></Suggestion></div></div> : <div className="message-list">{active.messages.map((m,i) => <article key={m.id || i} className={'message-row ' + m.role}>{m.role === 'assistant' ? <div className={"assistant-avatar emotion-" + (m.emotion || "neutral")} title={"Kuku: " + (m.emotion || "neutral")}><KukuIcon size={32} emotion={m.emotion}/></div> : <Avatar className="user-avatar" aria-label="Your initials GR"><AvatarFallback>GR</AvatarFallback></Avatar>}<div className="message-content"><div className="message-author">{m.role === 'assistant' ? 'Kuku' : 'You'}{m.role === 'assistant' && <span>✦</span>}</div><div className={'message-text ' + (m.pending ? 'message-pending' : '')}>{m.pending ? <><LoaderCircle className="spin" size={15}/> {m.content}</> : m.role === "assistant" ? <ReactMarkdown remarkPlugins={[remarkGfm]} components={{a: ({node, ...props}) => <a {...props} target="_blank" rel="noopener noreferrer"/>}}>{m.content}</ReactMarkdown> : m.content}</div>{m.role === 'assistant' && !m.pending && m.id && <div className="reply-tools"><div className="reply-action-row" role="group" aria-label="Response actions"><Button type="button" variant="ghost" size="icon" className="reply-icon" onClick={() => copyReply(m)} aria-label="Copy response" title="Copy response"><Copy size={17}/></Button><Button type="button" variant="ghost" size="icon" className="reply-icon" onClick={() => rateReply(active.id, m.id, 'up')} aria-label="Mark response helpful" aria-pressed={m.feedback === 'up'} title="Helpful (saved on this device)"><ThumbsUp size={17}/></Button><Button type="button" variant="ghost" size="icon" className="reply-icon" onClick={() => rateReply(active.id, m.id, 'down')} aria-label="Mark response not helpful" aria-pressed={m.feedback === 'down'} title="Not helpful (saved on this device)"><ThumbsDown size={17}/></Button><Button type="button" variant="ghost" size="icon" className="reply-icon" onClick={() => shareReply(m)} aria-label="Share response" title="Share response"><Share size={17}/></Button>{i === active.messages.length - 1 && canRetry(active.messages[i - 1]) && <Button type="button" variant="ghost" size="icon" className="reply-icon" disabled={busy} onClick={() => retryReply(active)} aria-label="Try again" title="Try again"><Retry size={17}/></Button>}{m.createdAt && <time className="reply-timestamp" dateTime={new Date(m.createdAt).toISOString()}>{new Date(m.createdAt).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' })}</time>}</div><span className="action-notice" role="status">{actionNotice[m.id] || ''}</span></div>}{m.sources?.length > 0 && <div className="sources-list">{m.sources.map((source,j) => <a key={j} href={source.url} target="_blank" rel="noreferrer">{source.title || 'Source'} <ArrowUp size={12}/></a>)}</div>}</div></article>)}{busy && !active.messages.some(m => m.pending) && <div className="message-row assistant"><div className="assistant-avatar"><KukuIcon size={32}/></div><div className="message-content"><div className="message-author">Kuku <span>✦</span></div><div className="thinking" role="status" aria-label="Kuku is thinking"><i/><i/><i/></div></div></div>}</div>}
      </section>
      <div className="composer-area"><div className={"composer-label " + (recording ? "pet-listening" : busy ? "pet-thinking" : "pet-idle")}><span className={"composer-pet expression-" + currentEmotion} aria-hidden="true"><KukuIcon size={28} emotion={recording || busy ? "neutral" : currentEmotion}/></span><span>Talk to Kuku</span><span className="composer-label-note">Your AI companion</span></div><div className={'composer ' + (recording ? 'composer-recording' : '')}>{recording ? <><div className="recording-status" role="status" aria-label="Recording voice in English"><span className="record-dot"/><AudioLines size={18}/><span>Listening in English</span><b>{Math.floor(elapsed/60)}:{String(elapsed%60).padStart(2,'0')}</b></div><Button variant="ghost" className="record-cancel" onClick={() => stopRecord(false)}>Cancel</Button><Button className="send-button" aria-label="Finish and send recording" onClick={() => stopRecord(true)}><Check size={17}/></Button></> : <><Textarea aria-label="Message Kuku" aria-describedby={voiceError ? "voice-error" : "composer-help"} className="composer-input" ref={inputRef} value={prompt} onChange={e => setPrompt(e.target.value)} onKeyDown={e => {if(e.key==='Enter'&&!e.shiftKey){e.preventDefault();postText();}}} placeholder="Ask Kuku anything…" rows={1} maxLength={5000} disabled={busy}/><div className="composer-controls"><div className="composer-tools"><DropdownMenu><DropdownMenuTrigger render={<Button type="button" variant="ghost" size="icon" className="composer-plus" aria-label="Open prompt options" title="Prompt options"/>}><Plus size={20}/></DropdownMenuTrigger><DropdownMenuContent align="start" side="top" className="kuku-menu"><DropdownMenuItem onClick={newChat}><Plus size={16}/> New conversation</DropdownMenuItem><DropdownMenuItem onClick={() => { setPrompt('What is the weather in Hyderabad right now?'); inputRef.current?.focus(); }}><Cloud size={16}/> Check the weather</DropdownMenuItem><DropdownMenuItem onClick={() => { setPrompt('Help me brainstorm an idea'); inputRef.current?.focus(); }}><Sparkles size={16}/> Brainstorm an idea</DropdownMenuItem></DropdownMenuContent></DropdownMenu><span className="composer-hint" id="composer-help">Ask or use <kbd>Shift + Enter</kbd> for a new line</span></div><div className="composer-actions"><span className="composer-model" title="Kuku selects an available AI provider automatically">Kuku <span>Auto</span></span><Button variant="ghost" size="icon" className="mic-button" onClick={beginRecord} disabled={busy} aria-label="Record voice"><Mic size={18}/></Button>{busy ? <Button className="send-button" size="icon" onClick={stopReply} aria-label="Stop reply" title="Stop"><span className="stop-square"/></Button> : <Button className="send-button" size="icon" onClick={() => postText()} disabled={!prompt.trim()} aria-label="Send message"><ArrowUp size={19}/></Button>}</div></div></>}</div>{voiceError && <p id="voice-error" className="voice-inline-error" role="alert">{voiceError}</p>}<div className="composer-disclaimer">Kuku can make mistakes. Check important information.</div></div>
    </main>
  </div></Sheet>;
}

createRoot(document.getElementById('root')).render(<React.StrictMode><TooltipProvider>{window.location.pathname === '/pet' ? <PetControl/> : <App/>}</TooltipProvider></React.StrictMode>);
