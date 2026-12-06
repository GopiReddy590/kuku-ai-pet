import { freeAnswer } from './free-sources.js';
import { CACHE_SECONDS, normalizeQuery, searchKind } from './search-rules.js';

export async function searchWeb(query, env) {
  const bytes = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(normalizeQuery(query)));
  const cacheKey = 'search-v3:' + Array.from(new Uint8Array(bytes), x => x.toString(16).padStart(2, '0')).join('');
  if (env.SEARCH_KV) {
    try { const cached = await env.SEARCH_KV.get(cacheKey, 'json'); if (cached && cached.results && cached.results.length) return cached; }
    catch (e) { console.warn('Search cache read failed:', e.message); }
  }
  const save = async found => {
    if (env.SEARCH_KV) {
      try { await env.SEARCH_KV.put(cacheKey, JSON.stringify(found), { expirationTtl: CACHE_SECONDS[searchKind(query)] }); }
      catch (e) { console.warn('Search cache write failed:', e.message); }
    }
    return found;
  };
  // Free sources first, to save the monthly search allowance.
  try { const free = await freeAnswer(query, env); if (free) return await save(free); }
  catch (e) { console.warn('Free source failed:', e.message); }
  const providers = [
    { name: 'exa', key: env.EXA_API_KEY, url: 'https://api.exa.ai/search', headers: { 'x-api-key': env.EXA_API_KEY }, body: { query, type: 'lite', numResults: 5, contents: { highlights: true } } },
    { name: 'tavily', key: env.TAVILY_API_KEY, url: 'https://api.tavily.com/search', headers: { Authorization: 'Bearer ' + env.TAVILY_API_KEY }, body: { query, search_depth: 'basic', topic: 'general', max_results: 5 } }
  ];
  for (const p of providers) {
    if (!p.key) { console.warn(p.name + ' key not configured'); continue; }
    try {
      const response = await fetch(p.url, { method: 'POST', headers: { 'Content-Type': 'application/json', ...p.headers }, body: JSON.stringify(p.body), signal: AbortSignal.timeout(8000) });
      if (!response.ok) throw new Error('HTTP ' + response.status);
      const data = await response.json();
      const results = (Array.isArray(data.results) ? data.results : []).slice(0, 5).map(r => ({
        title: String(r.title || r.url || 'Source').slice(0, 200),
        url: String(r.url || ''),
        content: (p.name === 'exa' ? (Array.isArray(r.highlights) ? r.highlights.join(' ') : r.text || '') : r.content || '').slice(0, 1800),
        publishedDate: r.publishedDate || r.published_date || null
      })).filter(r => /^https?:\/\//i.test(r.url));
      if (!results.length) throw new Error('No usable results');
      return await save({ provider: p.name, results });
    } catch(e) { console.warn(p.name + ' search failed:', e.message); }
  }
  throw new Error('Search providers unavailable');
}
