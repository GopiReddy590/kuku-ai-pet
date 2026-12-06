const CONDITIONS = {
  0: 'clear sky', 1: 'mainly clear', 2: 'partly cloudy', 3: 'overcast',
  45: 'fog', 48: 'rime fog', 51: 'light drizzle', 53: 'moderate drizzle', 55: 'dense drizzle',
  56: 'light freezing drizzle', 57: 'dense freezing drizzle', 61: 'slight rain', 63: 'moderate rain',
  65: 'heavy rain', 66: 'light freezing rain', 67: 'heavy freezing rain', 71: 'slight snowfall',
  73: 'moderate snowfall', 75: 'heavy snowfall', 77: 'snow grains', 80: 'slight rain showers',
  81: 'moderate rain showers', 82: 'violent rain showers', 85: 'slight snow showers',
  86: 'heavy snow showers', 95: 'thunderstorm', 96: 'thunderstorm with hail',
  97: 'heavy thunderstorm', 99: 'thunderstorm with heavy hail'
};

export function isWeatherQuestion(question) {
  return /\b(weather|wheather|wheater|weater|wether|whether|forecast|temperature|humidity)\b/i.test(question) && !(/\bwhether\b/i.test(question) && !/\b(weather|wheather|wheater|weater|wether|forecast|temperature|humidity)\b/i.test(question));
}

function askedForLocation(text) {
  return /which city should i check|i could not find .*please include the city|(?:tell|provide|share|give) (?:me |us )?(?:your |the )?(?:city|location|zip|postal)|(?:which|what) (?:city|location)/i.test(text || '');
}

export function isWeatherFollowUp(prompt, history = []) {
  if (!history.length) return false;
  const recent = history.slice(-4);
  const previousUser = [...recent].reverse().find(message => message.role === 'user');
  const lastAnswer = [...recent].reverse().find(message => message.role === 'assistant')?.content || '';
  const previousWeatherQuestion = previousUser && (isWeatherQuestion(previousUser.content) || (askedForLocation(lastAnswer) && recent.some(m => m.role === 'user' && isWeatherQuestion(m.content))));
  if (!previousWeatherQuestion) return false;
  if (/^(?:(?:and|what|how)\s+(?:about\s+)?)?(?:tomorrow|today|tonight|this evening|this afternoon|right now)\s*[?.!]*$/i.test(prompt.trim())) return true;
  if (askedForLocation(lastAnswer)) return prompt.length <= 100 && !/[?]/.test(prompt) && !/^(?:tell|give|write|explain|show|help|make|play|say)\b/i.test(prompt.trim());
  return Boolean(extractLocation(prompt)) && /\b(?:is the (?:city|area|state|country)|city|area|state|country|in india)\b/i.test(prompt);
}

export async function getWeatherAnswer(prompt, history = []) {
  let location = extractLocation(prompt);
  const clarification = isWeatherFollowUp(prompt, history) && askedForLocation([...history].reverse().find(m => m.role === 'assistant')?.content);
  if (!location && clarification) {
    const candidate = cleanPlace(prompt).replace(/\b\d{4,10}\b/g, '').trim();
    const parts = candidate.split(',').map(s => s.trim()).filter(Boolean);
    const nearby = parts[0]?.match(/^(.+?)\s+(Hyderabad)$/i);
    if (nearby) location = { area: nearby[1], city: nearby[2], countryCode: 'IN' };
    else if (/^[a-z][a-z .,'-]{1,79}$/i.test(candidate)) location = { city: parts[0], area: null, countryCode: /\b(?:india|telangana)\b/i.test(candidate) || /\b\d{6}\b/.test(prompt) ? 'IN' : null };
  }
  if (!location) {
    for (const message of [...history].reverse()) {
      if (message.role === 'user') location = extractLocation(message.content);
      if (location) break;
    }
  }
  if (!location) return { response: 'Which city should I check the weather for?', found: false, sources: null };

  let { area, city, countryCode } = location;
  let [cityPlaces, areaPlaces] = await Promise.all([
    city ? geocode(city, countryCode) : Promise.resolve([]),
    area ? geocode(area, countryCode) : Promise.resolve([])
  ]);
  // Some geocoders do not understand a neighbourhood and city in one query.
  // Keep exact multi-word place names first, then try geographically verified splits.
  if (!area && !cityPlaces.length && city) {
    const words = city.split(/\s+/);
    if (words.length >= 2 && words.length <= 4) {
      const candidates = await Promise.all(words.slice(1).map(async (_, i) => {
        const areaName = words.slice(0, i + 1).join(' ');
        const cityName = words.slice(i + 1).join(' ');
        const [areas, cities] = await Promise.all([geocode(areaName, countryCode), geocode(cityName, countryCode)]);
        const pairs = cities.flatMap(c => areas.filter(a => a.country_code === c.country_code && distanceKm(a, c) <= 75)
          .map(a => ({ areaName, cityName, areaPlace: a, cityPlace: c, distance: distanceKm(a, c) })));
        return pairs;
      }));
      const matches = candidates.flat().sort((a, b) => a.distance - b.distance);
      if (matches.length) {
        const match = matches[0];
        area = match.areaName;
        city = match.cityName;
        cityPlaces = [match.cityPlace];
        areaPlaces = [match.areaPlace];
      }
    }
  }
  if (clarification && !area && cityPlaces.length > 1 && new Set(cityPlaces.map(p => [p.admin1, p.country].filter(Boolean).join(', '))).size > 1 && !/\b(?:india|telangana|\d{5,})\b/i.test(prompt)) {
    return { response: 'I found more than one place called ' + city + '. Which city and state is it in?', found: false, sources: null };
  }
  const cityPlace = cityPlaces[0];
  const nearbyArea = areaPlaces
    .filter(place => !cityPlace || (place.country_code === cityPlace.country_code && distanceKm(place, cityPlace) <= 75))
    .sort((a, b) => cityPlace ? distanceKm(a, cityPlace) - distanceKm(b, cityPlace) : 0)[0];
  const place = nearbyArea || cityPlace || (!city ? areaPlaces[0] : null);
  if (!place) {
    return { response: 'I could not find ' + [area, city].filter(Boolean).join(', ') + '. Please include the city and country.', found: false, sources: null };
  }
  const placeName = nearbyArea && city
    ? [nearbyArea.name, city, nearbyArea.admin1, nearbyArea.country].filter(Boolean).join(', ')
    : [place.name, place.admin1, place.country].filter(Boolean).join(', ');
  const approximate = area && !nearbyArea && cityPlace ? 'I could not pinpoint ' + area + ', so this uses nearby ' + cityPlace.name + '. ' : '';

  const forecastUrl = new URL('https://api.open-meteo.com/v1/forecast');
  forecastUrl.searchParams.set('latitude', String(place.latitude));
  forecastUrl.searchParams.set('longitude', String(place.longitude));
  forecastUrl.searchParams.set('current', 'temperature_2m,relative_humidity_2m,apparent_temperature,precipitation,weather_code,wind_speed_10m');
  forecastUrl.searchParams.set('daily', 'weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max');
  forecastUrl.searchParams.set('forecast_days', '2');
  forecastUrl.searchParams.set('timezone', 'auto');
  const forecastResponse = await fetch(forecastUrl, { signal: AbortSignal.timeout(10000) });
  if (!forecastResponse.ok) throw new Error('Weather HTTP ' + forecastResponse.status);
  const data = await forecastResponse.json();
  const previousWeather = [...history].reverse().find(m => m.role === 'user' && isWeatherQuestion(m.content));
  const tomorrow = /\btomorrow\b/i.test(prompt) || (clarification && !/\b(?:today|tonight|now)\b/i.test(prompt) && /\btomorrow\b/i.test(previousWeather?.content || ''));
  let response;
  let petResponse;
  let displayText;
  let observedAt;
  if (tomorrow) {
    const daily = data.daily;
    if (!daily || !Number.isFinite(daily.temperature_2m_max?.[1])) throw new Error('Tomorrow forecast missing');
    const condition = CONDITIONS[daily.weather_code?.[1]] || 'conditions unavailable';
    response = approximate + 'Forecast for ' + placeName + ' on ' + daily.time[1] + ' (' + data.timezone + '): ' + condition +
      ', high ' + daily.temperature_2m_max[1].toFixed(1) + '°C and low ' + daily.temperature_2m_min[1].toFixed(1) + '°C.';
    if (Number.isFinite(daily.precipitation_probability_max?.[1])) response += ' Peak rain chance: ' + daily.precipitation_probability_max[1] + '%.';
    observedAt = daily.time[1];
    petResponse = approximate + 'Tomorrow in ' + place.name + ': ' + condition + ', with a high of ' + daily.temperature_2m_max[1].toFixed(0) + ' and a low of ' + daily.temperature_2m_min[1].toFixed(0) + ' degrees Celsius.';
    displayText = 'Tomorrow: ' + daily.temperature_2m_max[1].toFixed(0) + '° / ' + daily.temperature_2m_min[1].toFixed(0) + '° · ' + condition;
  } else {
    const current = data.current;
    if (!current || !Number.isFinite(current.temperature_2m) || !current.time) throw new Error('Current conditions missing');
    const condition = CONDITIONS[current.weather_code] || 'conditions unavailable';
    response = approximate + 'Current weather in ' + placeName + ' as of ' + current.time + ' (' + data.timezone + '): ' +
      current.temperature_2m.toFixed(1) + '°C, ' + condition + '.';
    if (Number.isFinite(current.apparent_temperature)) response += ' Feels like ' + current.apparent_temperature.toFixed(1) + '°C.';
    if (Number.isFinite(current.relative_humidity_2m)) response += ' Humidity: ' + current.relative_humidity_2m + '%.';
    if (Number.isFinite(current.wind_speed_10m)) response += ' Wind: ' + current.wind_speed_10m + ' km/h.';
    if (Number.isFinite(current.precipitation)) response += ' Precipitation: ' + current.precipitation + ' mm.';
    observedAt = current.time;
    petResponse = approximate + 'In ' + place.name + ', it is ' + current.temperature_2m.toFixed(0) + ' degrees Celsius and ' + condition + '.';
    displayText = place.name + ': ' + current.temperature_2m.toFixed(0) + '°C · ' + condition;
  }
  response += '\nWeather data: Open-Meteo (model-based current conditions and forecast).';
  return {
    response,
    petResponse,
    displayText,
    found: true,
    provider: 'open-meteo',
    sources: { provider: 'open-meteo', results: [{ title: 'Open-Meteo weather for ' + placeName, url: forecastUrl.toString(), publishedDate: observedAt }] }
  };
}

function extractLocation(question) {
  const areaClause = question.match(/\b([a-z][a-z'-]*(?:\s+[a-z][a-z'-]*){0,2})\s+is\s+the\s+(?:area|neighbou?rhood|locality)\b/i);
  const cityClause = question.match(/\b([a-z][a-z'-]*(?:\s+[a-z][a-z'-]*){0,2})\s+is\s+the\s+city\b/i);
  const phrase = question.match(/\b(?:in|at|for|near)\s+([a-z][a-z\s,.'-]{1,90})/i)?.[1];
  const parts = phrase?.split(',').filter(Boolean) || [];
  const areaPart = parts.find(part => /\b(?:area|neighbou?rhood|locality)\b/i.test(part));
  const area = areaClause ? cleanPlace(areaClause[1].split(/\s+/).at(-1)) : areaPart ? cleanPlace(areaPart) : null;
  const city = cityClause ? cleanPlace(cityClause[1].split(/\s+/).at(-1)) : cleanPlace(parts.find(part => part !== areaPart) || '');
  if (/^(?:my|current|your|the)\s+(?:current\s+)?location$/i.test(city)) return null;
  if (!area && !city) return null;
  return { area, city, countryCode: /\bindia\b/i.test(question) || /^hyderabad$/i.test(city) ? 'IN' : null };
}

function cleanPlace(value) {
  return value.replace(/\b(?:today|tomorrow|tonight|now|currently|please|this week|right now|is the city|is the area)\b[\s\S]*$/i, '')
    .replace(/\b(?:area|neighbou?rhood|locality)\b\s*$/i, '')
    .replace(/[?.!,\s]+$/, '').trim();
}

async function geocode(name, countryCode) {
  const url = new URL('https://geocoding-api.open-meteo.com/v1/search');
  url.searchParams.set('name', name);
  url.searchParams.set('count', '10');
  url.searchParams.set('language', 'en');
  if (countryCode) url.searchParams.set('countryCode', countryCode);
  const response = await fetch(url, { signal: AbortSignal.timeout(10000) });
  if (!response.ok) throw new Error('Geocoding HTTP ' + response.status);
  const results = (await response.json()).results;
  return Array.isArray(results) ? results : [];
}

function distanceKm(a, b) {
  const radians = Math.PI / 180;
  const lat = (a.latitude - b.latitude) * radians;
  const lon = (a.longitude - b.longitude) * radians;
  const h = Math.sin(lat / 2) ** 2 + Math.cos(a.latitude * radians) * Math.cos(b.latitude * radians) * Math.sin(lon / 2) ** 2;
  return 12742 * Math.asin(Math.sqrt(h));
}
