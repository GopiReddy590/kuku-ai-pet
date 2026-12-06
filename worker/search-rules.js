// Decides which questions are worth a web search, and how long their results stay useful.

// A question or a request, as opposed to someone telling Kuku about their day.
const ASKS = /\?\s*$|^(?:what|who|when|where|which|how|why|is|are|was|were|will|did|does|do|has|have|any|tell|give|show|find|check|search|list|update)\b/i;
// Greetings and polite openings, which say nothing about the topic.
const OPENING = /^(?:\W*(?:hey|hi|hello|ok|okay|so|and|kuku|cuckoo|please|can you|could you|would you|will you|do you know|i (?:want|would like|need) to know)\b)+\W*/i;
const REQUEST = /^(?:(?:tell|give|show|find|check|get|read) (?:me |us )?)/i;
const SELF = /\b(?:i|i'm|i’m|i've|i’ve|i'll|i’ll|me|my|mine|we|our|you|your)\b/i;

const EXPLICIT = /\b(?:search (?:for|the (?:web|internet)|online)|search online|look (?:it |this |that )?up|google (?:it|this|that|for)|browse the (?:web|internet))\b/i;
const NEWS = /\bheadlines\b|\b(?:latest|today'?s|today’s|any|top|breaking|local|world|national|tech(?:nology)?|sports?|business) news\b|\bnews (?:today|now|about|in|from|on|of|for)\b/i;
const OWN_NEWS = /\b(?:i have|i've|i’ve|i got|we have|here is|here's|tell you) (?:the |some |a bit of |really )?(?:good |bad |great |big |exciting )?news\b|\bnews (?:about|on|of|from) (?:my|our)\b/i;
const SPORT = /\b(?:who (?:won|is winning|will win|is playing|plays)|(?:election|match|game|race|poll|exam) results?|results? of (?:the )?[\w ]*?(?:election|match|game|race|exam))\b|\b(?:live|latest|cricket|football|ipl|match|game|tennis) scores?\b|\bscores? (?:of|in) the\b|\bwhat(?:'s| is|’s) the score\b/i;
const MARKET = /\b(?:stock|share) (?:price|market)s?\b|\b(?:sensex|nifty|nasdaq|dow jones)\b|\bhow (?:did|are|is) the markets?\b|\bexchange rates?\b|\b(?:gold|silver|petrol|diesel|fuel|gas|bitcoin|ethereum|crypto) (?:price|rate)s?\b|\b(?:price|rate) of\b|\b(?:price|rate) (?:today|now)\b|\bhow much (?:does|do|will) .+ cost\b|\bwhat does .+ cost\b/i;
const OFFICE = /\bwho(?:'s| is| are|’s)? (?:the )?(?:current |new |present |incumbent )?(?:president|prime minister|chief minister|deputy chief minister|governor|mayor|ceo|chairman|chief justice|finance minister|captain|speaker)\b/i;
const FACT = /\b(?:population of|release date|opening (?:hours|times)|when (?:does|is|will) .+ (?:releas(?:e|ed|ing)|launch(?:ed|ing)?|come out|coming out)|is .+ open (?:today|now|tonight|tomorrow))\b/i;
const NEWEST = /\b(?:latest|newest|upcoming)\b/i;
const CURRENT = /\bcurrent (?:[\w-]+ )?(?:team|squad|champion|leader|rate|price)\b|\bcurrent (?:president|prime minister|chief minister|governor|mayor|ceo|chairman|captain|champion|price|rate|score|status|situation|version|news|affairs|events|population|record|ranking)s?\b/i;
const CURRENTLY = /\bcurrently\b/i;
const WHEN_NOW = /\b(?:today|tonight|tomorrow|now|this morning|this afternoon|this evening|this week|this weekend|this month|this year|today's|yesterday|recently|recent|live|breaking)\b/i;
// Things that change, even when no time is mentioned.
const CHANGING = /\b(?:trending|updates? (?:on|about)|what happened (?:in|at|to|with)|who is (?:leading|winning)|(?:has|have) .+ been (?:released|launched|announced)|top of the (?:table|charts?)|any new [\w ]{0,30}?(?:rules?|laws?|models?)|who (?:got|became|received) [\w ]{0,40}?(?:this year|recently)|next [\w ]{0,30}?(?:date|match|election|holiday|eclipse|episode|season)|when is the next|(?:richest|top[- ]ranked|number one) (?:person|man|woman|player|team|company)|did \w+ (?:win|beat|lose)|(?:vs\.?|versus) [\w ]+ (?:result|score))\b/i;
// Made up on the spot, so nothing needs looking up.
const CREATIVE = /\b(?:story|poem|joke|song|riddle|rhymes?|dream|recipe|study plan)\b/i;
// "Can you stay quiet today?" is a request of Kuku, not a question about the world.
const FOR_KUKU = /^(?:\W*(?:hey |hi |ok |okay )?(?:kuku\W+)?)(?:can|could|will|would|shall|should) (?:you|we) (?!(?:please )?(?:tell|find|check|search|show|look|get|give|read)\b)/i;
// "What is a stock market?" asks what something means, which does not change.
const MEANING = /^what(?:'s| is| are|’s) an? [\w -]+\??$/i;

export const CURRENCIES = [
  ['AUD', /\baustralian dollars?\b|\baud\b/i], ['CAD', /\bcanadian dollars?\b|\bcad\b/i], ['SGD', /\bsingapore dollars?\b|\bsgd\b/i],
  ['USD', /\b(?:us |american )?dollars?\b|\busd\b|\$/i], ['INR', /\brupees?\b|\binr\b|₹/i], ['EUR', /\beuros?\b|\beur\b|€/i],
  ['GBP', /\bpounds? sterling\b|\bbritish pounds?\b|\bgbp\b|\bpounds?\b|£/i], ['JPY', /\byen\b|\bjpy\b/i], ['AED', /\bdirhams?\b|\baed\b/i],
  ['CNY', /\byuan\b|\bcny\b|\brenminbi\b/i], ['SAR', /\briyals?\b|\bsar\b/i]
];

// The currencies named, in the order they appear. "Australian dollar" is not also a US dollar.
export function currenciesIn(text) {
  let rest = text;
  const found = [];
  for (const [code, pattern] of CURRENCIES) {
    const match = rest.match(pattern);
    if (!match) continue;
    found.push({ code, at: match.index });
    rest = rest.slice(0, match.index) + ' '.repeat(match[0].length) + rest.slice(match.index + match[0].length);
  }
  return found.sort((a, b) => a.at - b.at).map(c => c.code);
}

// Returns { base, quote, amount } for a question about exchanging money, otherwise null.
export function currencyQuestion(question) {
  const text = question.trim();
  const codes = currenciesIn(text);
  if (!codes.length) return null;
  const exchanging = /\b(?:exchange|convert|conversion|rate|worth|value|price|equals?)\b/i.test(text);
  const converting = codes.length > 1 && (ASKS.test(strip(text)) || exchanging || /\b(?:in|to|into)\b/i.test(text));
  // "Dollar rate" on its own is a question too.
  const brief = text.split(/\s+/).length <= 4 && /\brate\b/i.test(text) && !SELF.test(text);
  if (!converting && !(exchanging && (ASKS.test(strip(text)) || brief))) return null;
  // Buying something "in rupees" is a price question, not an exchange.
  if (codes.length === 1 && !/\b(?:exchange rate|rate|value|price|worth|convert)\b/i.test(text)) return null;
  if (/\b(?:gold|silver|petrol|diesel|stock|share|bitcoin|crypto|cost)\b/i.test(text)) return null;
  let [base, quote] = codes;
  if (!quote) [base, quote] = base === 'INR' ? ['USD', 'INR'] : [base, 'INR'];
  else if (/\bhow (?:many|much)\b[^?]*?\b(?:is|are|for|in|equals?|make)\b/i.test(text) && /^\W*(?:\w+\W+){0,3}?how (?:many|much) (?:indian |us |american )?(?:rupees?|dollars?|euros?|pounds?|yen|dirhams?|yuan|riyals?)\b/i.test(text)) [base, quote] = [quote, base];
  const number = text.match(/\d[\d,]*(?:\.\d+)?/);
  const amount = number ? Number(number[0].replace(/,/g, '')) : 1;
  return { base, quote, amount: amount > 0 && amount <= 1e12 ? amount : 1 };
}

function strip(question) {
  return question.trim().replace(OPENING, '');
}

export function needsWebSearch(question, history = []) {
  if (asksForCurrentFacts(question)) return true;
  const previous = [...history].reverse().find(m => m.role === 'user');
  return Boolean(previous && isContextualFollowUp(question) && asksForCurrentFacts(previous.content));
}

function asksForCurrentFacts(question) {
  const text = strip(question);
  if (EXPLICIT.test(text)) return true;
  if (FOR_KUKU.test(question.trim())) return false;
  if (OWN_NEWS.test(text)) return false;
  if (currencyQuestion(question)) return true;
  if (MEANING.test(text) && !WHEN_NOW.test(text)) return false;
  if (OFFICE.test(text) || CURRENT.test(text) || MARKET.test(text) || FACT.test(text)) return true;
  const asks = ASKS.test(text);
  // "My score was 90" is not a sports question.
  if (SPORT.test(text) && !/\b(?:my|our|i)\b/i.test(text)) return true;
  if (/\bnews\b|\bheadlines\b/i.test(text) && (NEWS.test(text) || asks)) return true;
  // What is left depends on who is being talked about: "What should I cook tonight?" needs no search.
  const about = text.replace(REQUEST, '');
  if (SELF.test(about) || CREATIVE.test(about)) return false;
  if (NEWEST.test(about) || CHANGING.test(about)) return true;
  if (!asks && !REQUEST.test(text)) return false;
  return CURRENTLY.test(about) || WHEN_NOW.test(about);
}

export function isContextualFollowUp(question) {
  return /^(?:and |what about |how about |what is |who is |where is |when is |what are |how much |tell me more|what happened|why|where|when|who won|is it|does it|what's|what’s)/i.test(question.trim()) && question.length < 120;
}

// How long, in seconds, a result stays useful.
export const CACHE_SECONDS = { live: 300, news: 900, price: 1800, general: 3600, currency: 21600, fact: 43200 };

export function searchKind(query) {
  if (/\b(?:scores?|who (?:won|is winning|is playing)|live|breaking|right now|results?|stock|share|market|bitcoin|ethereum|crypto)\b/i.test(query)) return 'live';
  if (/\b(?:news|headlines|happen\w*|updates?|today|tonight|yesterday)\b/i.test(query)) return 'news';
  if (currencyQuestion(query)) return 'currency';
  if (/\b(?:price|rate|cost)s?\b/i.test(query)) return 'price';
  if (OFFICE.test(query) || /\b(?:current (?:president|prime minister|chief minister|governor|mayor|ceo|chairman)|population of|release date|opening (?:hours|times))\b/i.test(query)) return 'fact';
  return 'general';
}

// Small differences in wording share one saved result.
export function normalizeQuery(query) {
  const text = query.toLowerCase().replace(/[?!.,;:"“”]+(?=\s|$)/g, ' ').replace(/\s+/g, ' ').trim();
  return strip(text).replace(REQUEST, '').trim() || text;
}
