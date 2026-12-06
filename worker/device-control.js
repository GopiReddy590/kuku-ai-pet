// Website control of a paired device. The device keeps a second socket open while its
// "Web" switch is on, reports its settings on it, and receives commands from the owner.
export const ONLINE_MS = 60 * 1000;
const MAX_STATE_BYTES = 1800;  // a socket attachment holds 2 KB
const DOZE_MINUTES = [0, 1, 2, 5, 10];

const MAX_TIMER_SECONDS = 99 * 60;
const TIMER_STATES = ['idle', 'running', 'paused', 'done'];
const ALARM_MODES = ['off', 'once', 'daily'];
const ALARM_SLOTS = 3;
const WIDGET_NAMES = ['list', 'timer', 'alarms', 'dino', 'pet', 'music', 'close'];
const clockTime = value => typeof value === 'string' && /^([01]\d|2[0-3]):[0-5]\d$/.test(value);

const whole = (value, low, high) => Number.isInteger(value) && value >= low && value <= high;
const text = (value, limit) => typeof value === 'string' ? value.slice(0, limit) : '';

// Keeps only the fields the website shows, whatever the device sends.
export function readState(message) {
  if (typeof message !== 'string' || message.length > 4000) return null;
  let data;
  try { data = JSON.parse(message); } catch { return null; }
  if (data?.type !== 'state') return null;
  const state = {
    volume: whole(data.volume, 0, 100) ? data.volume : 0,
    brightness: whole(data.brightness, 0, 100) ? data.brightness : 0,
    doze: DOZE_MINUTES.includes(data.doze) ? data.doze : 2,
    battery: whole(data.battery, 0, 100) ? data.battery : null,
    version: /^\d+\.\d+\.\d+$/.test(data.version) ? data.version : '',   // the software on the device
    wifi: text(data.wifi, 32),
    signal: ['strong', 'fair', 'weak'].includes(data.signal) ? data.signal : '',
    saved: Array.isArray(data.saved) ? data.saved.slice(0, 10).map(name => text(name, 32)).filter(Boolean) : [],
    activity: ['idle', 'listening', 'thinking', 'speaking'].includes(data.activity) ? data.activity : 'idle',
    can_repeat: data.can_repeat === true,
    messages: data.messages === true,  // older firmware cannot show or speak messages
    widgets: data.widgets === true,    // ... or run a timer and alarms
    widgets_locked: data.widgets_locked === true,
    pictures: data.pictures === true,     // ... or show a picture sent from the website
    music: data.music === true,           // ... or play songs streamed from the website
    pet: whole(data.pet?.fun, 0, 100) ? { fun: data.pet.fun } : null,  // older firmware also sent food
    scores: { dino: whole(data.scores?.dino, 0, 99999) ? data.scores.dino : 0 },
    timer: TIMER_STATES.includes(data.timer?.state) && whole(data.timer.left, 0, MAX_TIMER_SECONDS)
      ? { state: data.timer.state, left: data.timer.left, v: whole(data.timer.v, 0, 65535) ? data.timer.v : 0 } : null,
    alarms: Array.isArray(data.alarms) && data.alarms.length === ALARM_SLOTS && data.alarms.every(a => clockTime(a?.time) && ALARM_MODES.includes(a?.mode))
      ? data.alarms.map(a => ({ time: a.time, mode: a.mode })) : []
  };
  while (state.saved.length && new TextEncoder().encode(JSON.stringify(state)).length > MAX_STATE_BYTES) state.saved.pop();
  return state;
}

// The timer as the website needs it: the seconds left now, counted from when the device last described it.
export function withTimerNow(state, now = Date.now()) {
  const { timer } = state;
  const result = { ...state };
  if (timer) {
    const passed = timer.state === 'running' ? Math.floor((now - (timer.at || now)) / 1000) : 0;
    result.timer = { state: timer.state, remaining: Math.max(0, timer.left - passed) };
  }
  return result;
}

export const MAX_MESSAGE_CHARS = 400;
const MAX_MESSAGE_LINES = 12;
// The AI Pet's large font and its voice cover English and Western European letters.
const LOOKALIKES = [[/[\u2018\u2019\u201A\u2032]/g, "'"], [/[\u201C\u201D\u201E\u2033]/g, '"'], [/[\u2013\u2014\u2212]/g, '-'], [/\u2026/g, '...'], [/\u2022/g, '*'], [/\t/g, ' ']];

// Tidies a message typed on the website, or explains why it cannot be sent.
export function cleanMessage(value) {
  if (typeof value !== 'string') return { error: 'Type a message first.' };
  let message = value.normalize('NFC').replace(/\r\n?/g, '\n');
  for (const [from, to] of LOOKALIKES) message = message.replace(from, to);
  message = message.replace(/ *\n */g, '\n').replace(/\n{3,}/g, '\n\n').replace(/ {2,}/g, ' ').trim();
  if (!message) return { error: 'Type a message first.' };
  if (message.length > MAX_MESSAGE_CHARS) return { error: 'Keep the message under ' + MAX_MESSAGE_CHARS + ' characters.' };
  if (message.split('\n').length > MAX_MESSAGE_LINES) return { error: 'Use ' + MAX_MESSAGE_LINES + ' lines or fewer.' };
  if (/[^\n\x20-\x7E\xA1-\xFF]/.test(message)) return { error: 'Messages can only use English letters, numbers and punctuation for now (no emoji).' };
  return { text: message };
}

// Returns the message for the device, or an explanation of why the command is refused.
export function checkCommand(name, value, state) {
  const ok = checked => ({ command: { type: 'command', name, ...(checked === undefined ? {} : { value: checked }) } });
  const no = error => ({ error });
  if (name === 'volume') return whole(value, 0, 100) ? ok(value) : no('Volume must be 0 to 100.');
  if (name === 'brightness') return whole(value, 10, 100) ? ok(value) : no('Brightness must be 10 to 100.');
  if (name === 'mute') return typeof value === 'boolean' ? ok(value) : no('Mute must be on or off.');
  if (name === 'doze') return DOZE_MINUTES.includes(value) ? ok(value) : no('Choose one of the listed doze times.');
  if (name === 'wifi_connect' || name === 'wifi_forget') {
    if (!state.saved.includes(value)) return no('That network is not saved on the AI Pet.');
    // Forgetting the network in use would cut the website off.
    if (name === 'wifi_forget' && value === state.wifi) return no('The network in use can only be forgotten on the AI Pet.');
    return ok(value);
  }
  if (name === 'timer') {
    if (!state.widgets) return no('Your AI Pet needs the latest update for the timer.');
    const action = value?.action;
    if (!['set', 'add', 'start', 'pause', 'reset'].includes(action)) return no('Unknown timer action.');
    if (action === 'set' || action === 'add') {
      if (!whole(value.seconds, 1, MAX_TIMER_SECONDS)) return no('The timer can be 1 second to 99 minutes.');
      return ok({ action, seconds: value.seconds });
    }
    return ok({ action });
  }
  if (name === 'pet') {
    if (!state.widgets) return no('Your AI Pet needs the latest update for this widget.');
    return ['play', 'pat'].includes(value?.action) ? ok({ action: value.action }) : no('Choose Play or Pat.');
  }
  if (name === 'widgets_lock') {
    if (!state.widgets) return no('Your AI Pet needs the latest update for widgets.');
    return typeof value === 'boolean' ? ok(value) : no('Lock must be on or off.');
  }
  if (name === 'widget') {
    if (!state.widgets) return no('Your AI Pet needs the latest update for widgets.');
    return WIDGET_NAMES.includes(value) ? ok(value) : no('Unknown widget.');
  }
  if (name === 'alarm') {
    if (!state.widgets) return no('Your AI Pet needs the latest update for alarms.');
    if (!whole(value?.slot, 0, ALARM_SLOTS - 1) || !clockTime(value.time) || !ALARM_MODES.includes(value.mode)) return no('Choose a time and Off, Once or Daily.');
    return ok({ slot: value.slot, time: value.time, mode: value.mode });
  }
  if (['cancel', 'repeat', 'restart'].includes(name)) return ok();
  return no('Unknown command.');
}
