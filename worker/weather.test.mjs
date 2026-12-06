import assert from 'node:assert/strict';
import { getWeatherAnswer, isWeatherFollowUp } from './weather.js';
import { handleChat } from './chat-api.js';

const originalFetch = globalThis.fetch;
const requestedCoordinates = [];
globalThis.fetch = async input => {
  const url = new URL(input);
  if (url.hostname === 'geocoding-api.open-meteo.com') {
    const name = url.searchParams.get('name');
    const results = name === 'Hyderabad'
      ? [{ name, country: 'India', country_code: 'IN', admin1: 'Telangana', latitude: 17.38405, longitude: 78.45636 }]
      : name === 'Madhapur'
        ? [
          { name, country: 'India', country_code: 'IN', admin1: 'Rajasthan', latitude: 28.07, longitude: 76.81 },
          { name, country: 'India', country_code: 'IN', admin1: 'Telangana', latitude: 17.44106, longitude: 78.38849 }
        ] : [];
    return Response.json({ results });
  }
  if (url.hostname === 'api.open-meteo.com') {
    requestedCoordinates.push([url.searchParams.get('latitude'), url.searchParams.get('longitude')]);
    return Response.json({ timezone: 'Asia/Kolkata', daily: { time: ['2026-11-29', '2026-11-30'], temperature_2m_max: [25, 26], temperature_2m_min: [18, 19], weather_code: [3, 2], precipitation_probability_max: [0, 10] }, current: {
      time: '2026-11-29T19:45', temperature_2m: 22.3, weather_code: 3,
      apparent_temperature: 21.2, relative_humidity_2m: 47, wind_speed_10m: 8.5, precipitation: 0
    } });
  }
  throw new Error('Unexpected URL: ' + url);
};

try {
  const initial = await getWeatherAnswer('What is the current temperature and weather report in Hyderabad, Madhapur area?');
  assert.equal(initial.found, true);
  assert.match(initial.response, /Madhapur, Hyderabad, Telangana, India/);
  assert.match(initial.response, /22\.3°C, overcast/);
  assert.deepEqual(requestedCoordinates[0], ['17.44106', '78.38849']);

  const cityOnly = await getWeatherAnswer('What is the weather in Hyderabad right now?');
  assert.match(cityOnly.response, /Hyderabad, Telangana, India/);
  assert.deepEqual(requestedCoordinates[1], ['17.38405', '78.45636']);

  const history = [
    { role: 'user', content: 'What is the current temperature and weather report in Hyderabad, Madhapur area?' },
    { role: 'assistant', content: 'I could not find Hyderabad, Madhapur area. Please include the city and country.' }
  ];
  const clarification = 'Hyderabad in India in India state Telangana Hyderabad is the city Madhapur is the area';
  assert.equal(isWeatherFollowUp(clarification, history), true);
  const response = await handleChat(new Request('https://kuku.test/api/chat', {
    method: 'POST', body: JSON.stringify({ prompt: clarification, history })
  }), {});
  const answer = await response.json();
  assert.equal(response.status, 200);
  assert.equal(answer.provider, 'open-meteo');
  assert.match(answer.response, /Madhapur, Hyderabad, Telangana, India/);
  assert.deepEqual(requestedCoordinates[2], ['17.44106', '78.38849']);
  assert.equal(isWeatherFollowUp('Tell me a joke', history), false);
  const tomorrowHistory = [history[0], { role: 'assistant', content: initial.response }];
  assert.equal(isWeatherFollowUp('What about tomorrow?', tomorrowHistory), true);
  const tomorrow = await handleChat(new Request('https://kuku.test/api/chat', { method: 'POST', body: JSON.stringify({ prompt: 'What about tomorrow?', history: tomorrowHistory }) }), {});
  const tomorrowData = await tomorrow.json();
  assert.match(tomorrowData.response, /Forecast for Madhapur, Hyderabad, Telangana, India on 2026-11-30/);
  const question = 'whats the wheather tomorrow in my location';
  const initialLocation = await handleChat(new Request('https://kuku.test/api/chat', { method: 'POST', body: JSON.stringify({ prompt: question }) }), {});
  const initialData = await initialLocation.json();
  assert.match(initialData.response, /Which city/);
  const locationHistory = [{ role: 'user', content: question }, { role: 'assistant', content: initialData.response }];
  const locationReply = await handleChat(new Request('https://kuku.test/api/chat', { method: 'POST', body: JSON.stringify({ prompt: 'Madhapur', history: locationHistory }) }), {});
  const locationData = await locationReply.json();
  assert.match(locationData.response, /more than one place/);
  const detailedHistory = [...locationHistory, { role: 'user', content: 'Madhapur' }, { role: 'assistant', content: locationData.response }];
  const detailedReply = await handleChat(new Request('https://kuku.test/api/chat', { method: 'POST', body: JSON.stringify({ prompt: 'Madhapur Hyderabad, Telangana 500081', history: detailedHistory }) }), {});
  const detailedData = await detailedReply.json();
  assert.match(detailedData.response, /Forecast for Madhapur, Hyderabad, Telangana, India on 2026-11-30/);
  assert.deepEqual(requestedCoordinates.at(-1), ['17.44106', '78.38849']);
  assert.equal(isWeatherFollowUp('Tell me a joke', locationHistory), false);
  for (const petMode of [false, true]) {
    const combined = await handleChat(new Request('https://kuku.test/api/chat', {
      method: 'POST', body: JSON.stringify({ prompt: 'What is the weather in Madhapur Hyderabad?', petMode })
    }), {});
    const result = await combined.json();
    assert.equal(result.provider, 'open-meteo');
    assert.match(result.response, petMode ? /In Madhapur, it is 22 degrees/ : /Madhapur, Hyderabad, Telangana, India/);
    assert.deepEqual(requestedCoordinates.at(-1), ['17.44106', '78.38849']);
    if (petMode) assert.equal(result.display_text, 'Madhapur: 22°C · overcast');
  }
  const missing = await getWeatherAnswer('What is the weather in Unknownplace Hyderabad?');
  assert.equal(missing.found, false);
  const petWeather = await handleChat(new Request('https://kuku.test/api/chat', { method: 'POST', body: JSON.stringify({ prompt: 'What is the weather in Hyderabad, Madhapur area?', petMode: true }) }), {});
  const petData = await petWeather.json();
  assert.equal(petData.provider, 'open-meteo');
  assert.equal(petData.response, 'In Madhapur, it is 22 degrees Celsius and overcast.');
  assert.equal(petData.display_text, 'Madhapur: 22°C · overcast');
  assert.equal(petData.sources.results.length, 1);
  console.log('Madhapur weather and clarification checks passed');
} finally {
  globalThis.fetch = originalFetch;
}
