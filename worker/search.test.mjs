// Which questions search, which free sources answer them, caching, and what happens when search runs out.
import assert from 'node:assert/strict';
import { currencyQuestion, needsWebSearch, normalizeQuery, searchKind, CACHE_SECONDS } from './search-rules.js';
import { wikipediaTopic } from './free-sources.js';
import { searchWeb } from './search.js';
import { handleChat, OFFLINE_NOTE } from './chat-api.js';

const SEARCH = [
  'What is the latest cricket score?', 'Who is the prime minister of India?', 'Today news in Hyderabad', "What's the news?",
  'Give me the latest news', 'Tell me today\'s headlines', 'Hey Kuku, any news about Telangana?', 'Who won the match yesterday?',
  'What happened in Hyderabad today?', 'Is the bank open today?', 'What is the gold rate today?', 'petrol price in Hyderabad',
  'What is the share price of Infosys?', 'How much does an iPhone cost?', 'What is the exchange rate for dollars?',
  '100 dollars in rupees', 'How many rupees is one euro?', 'What is the latest iPhone?', 'Who is the CEO of Microsoft?',
  'What is the population of India?', 'When is the next Avengers movie releasing?', 'Search for good restaurants near Madhapur',
  'Look it up please', 'Who is the current chief minister of Telangana?', 'Election results in Bihar', 'What movies are showing this week?'
];
const NO_SEARCH = [
  'How are you today?', 'What should I cook tonight?', 'I need to finish my homework today', 'What are you doing right now?',
  'Tell me a story about a recent dream', 'Wish me luck, my exam is today', 'What is the current of a circuit?',
  'Good morning, have a nice day this week', 'Who invented the telephone?', 'What is photosynthesis?', 'I have good news!',
  'My score was 90 in the test', 'I am happy today', 'Good night, I am sleepy', 'Tell me about clouds', 'How much is 12 plus 9?',
  'Can you help me with my current project?', 'I love the latest movie we watched', 'What is an electric current?',
  'Let us play a game today', 'Do you like me?', 'I spent 200 rupees on lunch', 'What did I say yesterday?', 'Thank you Kuku',
  'Explain how a rainbow forms', 'What rhymes with orange?', 'How do I feel better after a bad day?',
  'How was your day?', 'I watched a match yesterday', 'We are going to a movie tonight', 'Today is my birthday!', 'Give me a study plan for this week',
  'Let me tell you the news about my school', 'What is a stock market?', 'What should I wear today?', 'Can you stay quiet today?'
];
for (const question of SEARCH) assert.equal(needsWebSearch(question), true, 'should search: ' + question);
for (const question of NO_SEARCH) assert.equal(needsWebSearch(question), false, 'should not search: ' + question);
// A follow-up to a current question searches again; a follow-up to chat does not.
assert.equal(needsWebSearch('What about tomorrow?', [{ role: 'user', content: 'What is the gold rate today?' }]), true);
assert.equal(needsWebSearch('Why?', [{ role: 'user', content: 'I am tired today' }]), false);

// Money questions: which way round, and how much.
const money = question => { const q = currencyQuestion(question); return q && [q.amount, q.base, q.quote].join(' '); };
assert.equal(money('100 dollars in rupees'), '100 USD INR');
assert.equal(money('How many rupees is one euro?'), '1 EUR INR');
assert.equal(money('How much is 2,500 rupees in US dollars?'), '2500 INR USD');
assert.equal(money('What is the dollar rate today?'), '1 USD INR');
assert.equal(money('rupee exchange rate'), '1 USD INR');
assert.equal(money('my rupee rate'), null);
assert.equal(money('What is the rupee exchange rate?'), '1 USD INR');
assert.equal(money('Convert 50 Australian dollars to Singapore dollars'), '50 AUD SGD');
assert.equal(money('What is the dirham value today?'), '1 AED INR');
for (const other of ['I spent 200 rupees on lunch', 'What is the gold price in rupees?', 'How much does it cost in dollars?', 'Who is the prime minister?']) assert.equal(money(other), null, other);

assert.equal(wikipediaTopic('Who is the prime minister of India?'), 'prime minister of India');
assert.equal(wikipediaTopic('who is the current chief minister of Telangana today'), 'chief minister of Telangana');
assert.equal(wikipediaTopic('What is the population of Hyderabad?'), 'population of Hyderabad');
for (const other of ['Who won the match?', 'Who is the captain of India?', 'Who is the prime minister of India\nFollow-up: and his age?']) assert.equal(wikipediaTopic(other), null, other);

assert.equal(searchKind('latest cricket score'), 'live');
assert.equal(searchKind('news in Hyderabad'), 'news');
assert.equal(searchKind('gold price'), 'price');
assert.equal(searchKind('100 dollars in rupees'), 'currency');
assert.equal(searchKind('Who is the prime minister of India?'), 'fact');
assert.equal(searchKind('best restaurants'), 'general');
assert.equal(normalizeQuery('Hey Kuku, can you tell me the Gold Rate today?'), normalizeQuery('the gold rate today'));
assert.notEqual(normalizeQuery('price of 2.5 kg rice'), normalizeQuery('price of 25 kg rice'));

// searchWeb with stand-ins for the network and the cache.
const calls = [];
let broken = new Set();
globalThis.fetch = async (input, init = {}) => {
  const url = new URL(input);
  calls.push({ host: url.host, url: String(url), headers: init.headers || {} });
  if (broken.has(url.host)) return new Response('no', { status: 429 });
  if (url.host === 'api.frankfurter.dev') return Response.json({ date: '2026-12-01', base: 'USD', quote: 'INR', rate: 92.36 });
  if (url.host === 'en.wikipedia.org') return Response.json({ query: { pages: [{ index: 2, title: 'Second', extract: 'Other', fullurl: 'https://en.wikipedia.org/wiki/Second' }, { index: 1, title: 'Prime Minister of India', extract: 'The current holder is named here.', fullurl: 'https://en.wikipedia.org/wiki/PM' }] } });
  if (url.host === 'api.exa.ai') return Response.json({ results: [{ title: 'Exa result', url: 'https://example.com/a', highlights: ['text'] }] });
  if (url.host === 'api.tavily.com') return Response.json({ results: [{ title: 'Tavily result', url: 'https://example.com/b', content: 'text' }] });
  throw new Error('Unexpected network request: ' + url);
};
const saved = new Map();
const env = {
  EXA_API_KEY: 'x', TAVILY_API_KEY: 't',
  SEARCH_KV: { get: async key => saved.get(key)?.value || null, put: async (key, value, options) => { saved.set(key, { value: JSON.parse(value), ttl: options.expirationTtl }); } }
};
const hosts = () => calls.splice(0).map(c => c.host);
const lastTtl = () => [...saved.values()].at(-1).ttl;

let found = await searchWeb('100 dollars in rupees', env);
assert.equal(found.provider, 'frankfurter');
assert.match(found.results[0].content, /1 USD = 92\.36 INR on 2026-12-01.*100 USD = 9236 INR/);
assert.deepEqual(hosts(), ['api.frankfurter.dev']);
assert.equal(lastTtl(), CACHE_SECONDS.currency);
await searchWeb('Hey Kuku, 100 dollars in rupees?', env);
assert.deepEqual(hosts(), [], 'the same question again costs nothing');
// A failing free source falls back to the paid ones.
broken = new Set(['api.frankfurter.dev']);
assert.equal((await searchWeb('200 dollars in rupees', env)).provider, 'exa');
assert.deepEqual(hosts(), ['api.frankfurter.dev', 'api.exa.ai']);
broken = new Set();
// Wikipedia only with a contact set, and then it is sent with the request.
assert.equal((await searchWeb('Who is the prime minister of India?', env)).provider, 'exa');
assert.deepEqual(hosts(), ['api.exa.ai']);
assert.equal(lastTtl(), CACHE_SECONDS.fact);
saved.clear();
found = await searchWeb('Who is the prime minister of India?', { ...env, WIKIPEDIA_CONTACT: 'https://example.org/contact' });
assert.equal(found.provider, 'wikipedia');
assert.equal(found.results[0].title, 'Wikipedia: Prime Minister of India');
assert.equal(calls[0].headers['User-Agent'], 'PersonalAssistantBot/1.0 (https://example.org/contact)');
assert.deepEqual(hosts(), ['en.wikipedia.org']);
await searchWeb('latest cricket score', env);
assert.equal(lastTtl(), CACHE_SECONDS.live);
broken = new Set(['api.exa.ai']);
assert.equal((await searchWeb('news in Hyderabad', env)).provider, 'tavily');
assert.equal(lastTtl(), CACHE_SECONDS.news);

// When every source fails, Kuku still answers and says it may be out of date.
broken = new Set(['api.exa.ai', 'api.tavily.com']);
let sentToModel;
const chatEnv = { ...env, AI: { run: async (_model, payload) => { sentToModel = payload.messages; return { response: 'I cannot check the score right now.' }; } } };
const ask = async prompt => (await handleChat(new Request('https://kuku.test/api/chat', { method: 'POST', body: JSON.stringify({ prompt, petMode: true }) }), chatEnv)).json();
let reply = await ask('What is the latest football score?');
assert.equal(reply.success, true);
assert.equal(reply.searched, false);
assert.equal(reply.search_unavailable, true);
assert.equal(reply.response, OFFLINE_NOTE + ' I cannot check the score right now.');
assert.ok(sentToModel.some(m => m.role === 'system' && /Live search is unavailable/.test(m.content)));
calls.length = 0;
reply = await ask('How are you today?');
assert.equal(reply.search_unavailable, undefined);
assert.equal(reply.response, 'I cannot check the score right now.');
assert.deepEqual(hosts(), [], 'everyday chat uses no search');

console.log('search checks passed');
