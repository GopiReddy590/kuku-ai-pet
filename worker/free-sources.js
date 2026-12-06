// Free, permitted sources tried before the paid search allowance.
// Each returns { provider, results } or null when the question is not one it can answer.
import { currencyQuestion } from './search-rules.js';

const TIMEOUT_MS = 4000;

export async function freeAnswer(query, env) {
  return await exchangeRate(query) || await wikipedia(query, env);
}

// Frankfurter: central bank reference rates, free with no key (https://frankfurter.dev/).
async function exchangeRate(query) {
  const asked = currencyQuestion(query);
  if (!asked) return null;
  const { base, quote, amount } = asked;
  const url = 'https://api.frankfurter.dev/v2/rate/' + base.toLowerCase() + '/' + quote.toLowerCase();
  const response = await fetch(url, { signal: AbortSignal.timeout(TIMEOUT_MS) });
  if (!response.ok) throw new Error('Frankfurter HTTP ' + response.status);
  const data = await response.json();
  if (!Number.isFinite(data.rate) || data.rate <= 0) throw new Error('Frankfurter returned no rate');
  const round = value => Number(value.toFixed(value < 1 ? 5 : 2));
  let content = '1 ' + base + ' = ' + round(data.rate) + ' ' + quote + ' on ' + data.date + ' (daily reference rate, not a bank or card rate).';
  if (amount !== 1) content += ' ' + amount + ' ' + base + ' = ' + round(amount * data.rate) + ' ' + quote + '.';
  return { provider: 'frankfurter', results: [{ title: 'Frankfurter exchange rate ' + base + ' to ' + quote, url: 'https://frankfurter.dev/', content, publishedDate: data.date || null }] };
}

const OFFICE = /\b(?:who(?:'s| is| are|’s)?(?: the)?(?: current| new| present| incumbent)?|current) (president|prime minister|chief minister|deputy chief minister|governor|mayor|ceo|chairman|chief justice|finance minister) of ([^?.!\n]{2,60})/i;
const POPULATION = /\bpopulation of ([^?.!\n]{2,60})/i;

export function wikipediaTopic(query) {
  if (query.includes('\n')) return null;  // a follow-up needs the wider search
  const tidy = place => place.replace(/\b(?:today|now|currently|right now|please|at present)\b.*$/i, '').replace(/[,\s]+$/, '').trim();
  const office = query.match(OFFICE);
  if (office && tidy(office[2])) return office[1] + ' of ' + tidy(office[2]);
  const population = query.match(POPULATION);
  if (population && tidy(population[1])) return 'population of ' + tidy(population[1]);
  return null;
}

// Wikipedia asks automated callers to say who to contact, so it is used only once the
// owner has set WIKIPEDIA_CONTACT (a web address or email they are happy to share).
async function wikipedia(query, env) {
  const contact = String(env.WIKIPEDIA_CONTACT || '').replace(/[^\x20-\x7E]/g, '').trim();
  const topic = contact && wikipediaTopic(query);
  if (!topic) return null;
  const url = new URL('https://en.wikipedia.org/w/api.php');
  const params = { action: 'query', generator: 'search', gsrsearch: topic, gsrlimit: '3', prop: 'extracts|info', exintro: '1', explaintext: '1', exlimit: '3', inprop: 'url', format: 'json', formatversion: '2' };
  for (const [name, value] of Object.entries(params)) url.searchParams.set(name, value);
  const response = await fetch(url, { headers: { 'User-Agent': 'PersonalAssistantBot/1.0 (' + contact.slice(0, 200) + ')' }, signal: AbortSignal.timeout(TIMEOUT_MS) });
  if (!response.ok) throw new Error('Wikipedia HTTP ' + response.status);
  const pages = (await response.json()).query?.pages;
  const results = (Array.isArray(pages) ? pages : []).sort((a, b) => a.index - b.index)
    .filter(page => page.extract && page.fullurl)
    .map(page => ({ title: 'Wikipedia: ' + page.title, url: page.fullurl, content: page.extract.slice(0, 1800), publishedDate: null }));
  return results.length ? { provider: 'wikipedia', results } : null;
}
