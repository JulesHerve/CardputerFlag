// Runs the phone app's own TypeScript (never a copy of it) and prints what export.py needs as
// JSON: search folding, lookalikes, tinctures, ratios, Learn categories, pack places, sort
// orders, the daily order and the daily-challenge pool. Reads flaggapp/, writes nothing.
//
// Usage: node --experimental-transform-types app_logic.mjs <path-to-flaggapp>  (Node 22.15+)
import fs from "node:fs";
import path from "node:path";

import { loadApp } from "./app_hooks.mjs";

const { src, json, catalog, directory, load } = loadApp(process.argv[2]);
const { fold } = await load("lib/answerMatcher.ts");
const { decodeSignature, similarity, COLOUR_NAMES } = await load("lib/flagColours.ts");
const { tincturesOf, flagRatio, placeOf } = await load("lib/specimen.ts");
const { dayNumber, compareTuples } = await load("lib/random.ts");
const { flagOfTheDay } = await load("lib/daily.ts");
const { byNicheness } = await load("lib/quiz.ts");
const { CATEGORIES, categoryPacks, categoryFlags } = await load("data/learnCategories.ts");

const flags = directory.flags;
const colours = json("flag-colours.json");
const shapes = json("flag-shapes.json");
const signatures = Object.fromEntries(Object.entries(colours).map(([a, t]) => [a, decodeSignature(t)]));

// Lookalikes: the same scoring and stable sort as lookalikes() in lib/specimen.ts.
const lookalikes = flags.map((flag) => {
  const own = signatures[flag.a];
  if (!own) throw new Error(`no colour signature for ${flag.a}`);
  const scored = [];
  for (let i = 0; i < flags.length; i++) {
    if (flags[i].a === flag.a) continue;
    const other = signatures[flags[i].a];
    if (other) scored.push({ i, score: similarity(own, other) });
  }
  return scored.sort((a, b) => b.score - a.score).slice(0, 4).map((e) => e.i);
});

// Tinctures: names and swatches as the app defines them, then each image's list.
const tinctureTable = COLOUR_NAMES.map((_, bin) => {
  const histogram = COLOUR_NAMES.map((__, i) => (i === bin ? 1 : 0));
  return tincturesOf({ histogram, grid: [] })[0];
});
const tinctureIndex = new Map(tinctureTable.map((t, i) => [t.name, i]));
const tinctures = Object.fromEntries(
  Object.entries(signatures).map(([a, s]) => [a, tincturesOf(s).map((t) => tinctureIndex.get(t.name))]),
);
const ratios = Object.fromEntries(Object.entries(shapes).map(([a, [w, h]]) => [a, flagRatio(w, h)]));

// Per pack: place wording, and the pack page's Name and Nicheness sort orders.
const packs = {};
for (const section of catalog.sections) {
  for (const entry of section.packs) {
    const pack = json(`${entry.id}.json`);
    const order = (compare) => pack.regions.map((_, i) => i).sort((x, y) => compare(pack.regions[x], pack.regions[y]));
    packs[entry.id] = {
      place: placeOf(pack.title),
      byName: order((a, b) => a.name.localeCompare(b.name)),
      byNiche: order(byNicheness),
    };
  }
}

// Learn: categories, with each category page's packs in screen order (tier, then title).
const purchases = fs.readFileSync(path.join(src, "services", "purchases.ts"), "utf8");
const tierBlock = purchases.slice(purchases.indexOf("export const TIERS"));
const tiers = [...tierBlock.matchAll(/id: '(free|uncommon|niche)',[\s\S]*?niches: \[([^\]]*)\]/g)]
  .map((m) => ({ id: m[1], niches: [...m[2].matchAll(/'([^']+)'/g)].map((n) => n[1]) }));
if (tiers.map((t) => t.id).join() !== "free,uncommon,niche") throw new Error("couldn't read TIERS from purchases.ts");
const { packNiches } = await load("lib/niches.ts");
const packTier = {};
for (const section of catalog.sections) {
  for (const entry of section.packs) {
    const ids = packNiches(entry.id, entry.title, section.id).map((n) => tiers.find((t) => t.niches.includes(n))?.id ?? "niche");
    packTier[entry.id] = ["free", "uncommon", "niche"].findIndex((id) => ids.includes(id));
    if (packTier[entry.id] < 0) packTier[entry.id] = 2;
  }
}
const categories = CATEGORIES.map((c) => ({
  id: c.id,
  title: c.title,
  flags: categoryFlags[c.id].map((f) => f.a),
  packs: [...categoryPacks[c.id]].sort((a, b) => packTier[a.id] - packTier[b.id]).map((e) => e.id),
}));

// Flag of the day: ask the app's own function for one full cycle. Entry i is the flag for
// every date whose dayNumber is i modulo the length.
const daily = json("flag-of-the-day.json");
const dailyOrder = new Array(daily.length);
for (let i = 0; i < daily.length; i++) {
  const date = new Date(2001, 0, 1 + i, 12);
  if (dayNumber(date) !== i) throw new Error("dayNumber doesn't count from 2001-01-01");
  const flag = flagOfTheDay(date, daily);
  dailyOrder[i] = { asset: flag.asset, packID: flag.packID, regionID: flag.regionID };
}

// Search: what the Learn tab matches against, one string per directory flag.
const titles = Object.fromEntries(catalog.sections.flatMap((s) => s.packs.map((p) => [p.id, p.title])));
const search = flags.map((f) => fold(`${f.n} ${titles[f.p] ?? ""}`));

// Daily challenge pool: sorted by (score, asset), one flag per name, as AdaptiveDaily.pick does.
const names = new Set();
const pool = flags
  .map((f, i) => ({ f, i }))
  .sort((a, b) => compareTuples([a.f.s, a.f.a], [b.f.s, b.f.a]))
  .filter(({ f }) => {
    const name = f.n.toLowerCase();
    if (names.has(name)) return false;
    names.add(name);
    return true;
  })
  .map(({ i }) => i);

process.stdout.write(JSON.stringify({
  lookalikes, tinctureTable, tinctures, ratios, packs, packTier, categories, dailyOrder, search, pool,
}));
