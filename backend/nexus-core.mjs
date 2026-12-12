const STOP_WORDS = new Set([
  "the","a","an","and","or","to","of","in","on","for","with","is","are","was","were",
  "do","did","what","how","when","where","why","can","could","would","should","my","me",
  "i","you","your","we","they","it","that","this","about","please","help","tell","show",
  "من","في","على","الى","عن","مع","هو","هي","انا","انت","ما","ماذا","كيف","هل","لي",
  "لك","هذا","هذه","كان","تكون","اريد","عندي","عندك","و","او"
]);

function memoryTokens(value) {
  return String(value || "").normalize("NFKC").toLowerCase()
    .replace(/[\\u064B-\\u065F\\u0670\\u0640]/g, "")
    .replace(/[أإآ]/g, "ا").replace(/ى/g, "ي").replace(/ؤ/g, "و").replace(/ئ/g, "ي")
    .split(/[^\\p{L}\\p{N}]+/u)
    .map(word => {
      if (word.startsWith("ال") && word.length > 4) word = word.slice(2);
      if (word.length > 4 && word.endsWith("s")) word = word.slice(0, -1);
      return word;
    })
    .filter(word => word.length > 1 && !STOP_WORDS.has(word));
}

export function chooseMemories(memories, query) {
  const terms = new Set(memoryTokens(query));
  const ranked = memories.map((memory, index) => {
    const textWords = new Set(memoryTokens(memory.text));
    const categoryWords = new Set(memoryTokens(memory.category));
    let textMatches = 0, categoryMatches = 0;
    for (const term of terms) {
      if (textWords.has(term)) textMatches++;
      if (categoryWords.has(term)) categoryMatches++;
    }
    const score = textMatches * 2 + categoryMatches * 3 +
      (terms.size > 0 && textMatches === terms.size ? 1.5 : 0);
    return { memory, index, score };
  }).sort((a, b) => b.score - a.score || a.index - b.index);

  const relevant = ranked.filter(item => item.score > 0).slice(0, 10);
  const chosen = relevant.length ? relevant : ranked.slice(0, 2);
  const seen = new Set();
  return chosen.filter(item => {
    const id = item.memory.id;
    if (seen.has(id)) return false;
    seen.add(id);
    return true;
  }).map(item => item.memory);
}

export function compactHistory(history, maxChars = 30000) {
  let remaining = maxChars;
  const out = [];
  for (let i = history.length - 1; i >= 0 && remaining > 0; i--) {
    const message = history[i], content = String(message.content || "");
    const clipped = content.length > remaining ? content.slice(-remaining) : content;
    out.unshift({ role: message.role, content: clipped });
    remaining -= clipped.length;
  }
  return out;
}

export function normalizeTracks(input) {
  if (!Array.isArray(input)) return [];
  return input.slice(0, 200).filter(x => x && typeof x.id === "string" && /^[A-Za-z0-9_-]{6,20}$/.test(x.id))
    .map(x => ({ id: x.id, title: String(x.title || "Untitled").slice(0, 180), channel: String(x.channel || "").slice(0, 120), thumbnail: String(x.thumbnail || "").slice(0, 600) }));
}

export function normalizePlaylists(input) {
  if (!Array.isArray(input)) return [];
  return input.slice(0, 50).filter(p => p && typeof p.id === "string" && p.id.length > 0 && p.id.length <= 80)
    .map(p => ({ id: p.id, title: String(p.title || "Untitled playlist").trim().slice(0, 100), updatedAt: new Date().toISOString(), tracks: normalizeTracks(p.tracks) }));
}
