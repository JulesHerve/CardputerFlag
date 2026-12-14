// Runs the app's TypeScript on many inputs and writes what it answers, for test_core.cpp to
// compare against. Usage: node --experimental-transform-types gen_vectors.mjs <out-file>
//
// Format: one case per line, fields split by TAB, lists inside a field split by "\x1f".
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

import { loadApp } from "../tools/app_hooks.mjs";

const here = path.dirname(fileURLToPath(import.meta.url));
const { json, catalog, directory, load } = loadApp(path.join(process.env.FLAGAPP || path.join(here, "..", "..", "flagapp"), "flaggapp"));
const { AnswerMatcher, fold, levenshtein, tolerance } = await load("lib/answerMatcher.ts");
const { review, initialReviewState, masteryOf } = await load("lib/srs.ts");
const quiz = await load("lib/quiz.ts");
const { seededRandom, dayNumber } = await load("lib/random.ts");
const { AdaptiveDaily, streakSummary } = await load("lib/daily.ts");
const { computeStats, ACHIEVEMENTS } = await load("lib/achievements.ts");
const { NicheIndex } = await load("lib/niche.ts");

const out = [];
const list = (items) => items.join("\x1f");
const emit = (...fields) => {
  for (const f of fields) if (/[\t\n\r]/.test(String(f))) throw new Error(`separator in ${JSON.stringify(f)}`);
  out.push(fields.join("\t"));
};

// A repeatable generator for choosing test inputs.
const pick = seededRandom(20261213n);
const int = (n) => Math.floor(pick() * n);
const oneOf = (items) => items[int(items.length)];

const packs = catalog.sections.flatMap((s) => s.packs.map((e) => json(`${e.id}.json`)));
const places = packs.flatMap((p) => p.regions.map((r) => ({ pack: p, region: r })));
const namesOf = (r) => [r.name, ...(r.aliases ?? [])];
const clean = (s) => s.replace(/[\t\n\r\x1f]/g, " ");

// Every name in the app, folded and normalised.
for (const { pack, region } of places) {
  for (const name of namesOf(region)) {
    const m = new AnswerMatcher(pack.ignoredWords);
    emit("N", list(pack.ignoredWords), clean(name), fold(name), m.normalize(name), m.full(name), tolerance(m.normalize(name)));
  }
}

// Typed answers with typos, missing accents, other places' names.
const letters = "abcdefghijklmnopqrstuvwxyz ";
function mangle(text) {
  let s = [...text];
  for (let k = int(4); k > 0 && s.length; k--) {
    const at = int(s.length);
    const what = int(5);
    if (what === 0) s.splice(at, 1);
    else if (what === 1) s.splice(at, 0, letters[int(27)]);
    else if (what === 2) s[at] = letters[int(27)];
    else if (what === 3 && at + 1 < s.length) [s[at], s[at + 1]] = [s[at + 1], s[at]];
    else s[at] = s[at].toUpperCase();
  }
  s = s.join("");
  if (int(5) === 0) s = fold(s);
  if (int(8) === 0) s = `The ${s} of`;
  if (int(10) === 0) s = s.replace(/ /g, "-") + ".";
  if (int(12) === 0) s = s.replace(/Saint/g, "St.").replace(/ and /g, " & ");
  return s;
}
for (let i = 0; i < 4000; i++) {
  const { pack, region } = oneOf(places);
  const names = namesOf(region).map(clean);
  const others = pack.regions.filter((r) => r.id !== region.id).slice(0, 60).flatMap(namesOf).map(clean);
  const source = int(4) === 0 && others.length ? oneOf(others) : oneOf(names);
  const input = clean(mangle(source));
  const v = new AnswerMatcher(pack.ignoredWords).check(input, names, others);
  emit("M", list(pack.ignoredWords), input, list(names), list(others), v.kind, v.spelling ?? "", levenshtein(input, names[0]));
}

// Spaced repetition: long random sequences of grades.
for (let i = 0; i < 300; i++) {
  let state = initialReviewState(1_700_000_000_000);
  let now = 1_700_000_000_000;
  const steps = [];
  for (let k = 0; k < 14; k++) {
    const grade = oneOf([1, 3, 4, 4, 4, 5]);
    const typed = int(3) === 0;
    now += int(5_000_000);
    state = review(state, grade, now, typed);
    steps.push([grade, typed ? 1 : 0, now, state.ease, state.intervalDays, state.repetitions, state.lapses, state.due, masteryOf(state)].join(","));
  }
  emit("R", list(steps));
}

// Whole quiz rounds with a seeded random generator.
const modes = ["flagToName", "nameToFlag", "typeName", "hunt", "findOnMap"];
for (let i = 0; i < 250; i++) {
  const pack = oneOf(packs);
  const mode = oneOf(modes);
  const isSprint = int(6) === 0;
  const config = quiz.defaultQuizConfig({ mode, questionCount: oneOf([10, 20, null, 3]), isSprint, retryMistakes: int(2) === 0 });
  const now = 1_700_000_000_000;
  const states = {};
  for (const r of pack.regions) {
    if (int(3) === 0) states[r.id] = { ...initialReviewState(now), lastReviewed: now - 1000, due: now + (int(2001) - 1000) * 1000 };
  }
  const seed = BigInt(int(1_000_000_000));
  const random = seededRandom(seed);
  let state = quiz.createQuiz(pack, pack.regions, config, states, now, random);
  const index = new Map(pack.regions.map((r, k) => [r.id, k]));
  const steps = [];
  for (let k = 0; k < 40 && !state.isFinished; k++) {
    const q = quiz.currentQuestion(state);
    let reviewed = null;
    let action;
    if (mode === "flagToName" || mode === "nameToFlag") {
      const choice = int(3) === 0 ? oneOf(q.options) : q.answer;
      action = `c${index.get(choice.id)}`;
      [state, reviewed] = quiz.answerChoice(state, choice, random);
    } else if (mode === "findOnMap") {
      const tap = int(3) === 0 ? oneOf(pack.regions) : q.answer;
      action = `m${index.get(tap.id)}`;
      [state, reviewed] = quiz.answerTapped(state, tap, random);
    } else {
      const what = int(6);
      const text = clean(what === 0 ? oneOf(pack.regions).name : what === 1 ? mangle(q.answer.name) : what === 2 ? "zzzz" : q.answer.name);
      if (what === 5) {
        action = "g";
        [state, reviewed] = quiz.giveUp(state, random);
      } else {
        action = `t${text}`;
        [state, reviewed] = (mode === "hunt" ? quiz.answerHunt : quiz.answerTyped)(state, text, random);
      }
    }
    steps.push([
      index.get(q.answer.id), q.options.map((o) => index.get(o.id)).join("."), q.tileOrder.join("."), q.isRetry ? 1 : 0,
      action, state.outcome?.kind ?? "", reviewed ? reviewed.grade : 0, state.streak, state.guesses.length,
    ].join(","));
    if (state.outcome) state = quiz.advance(state, now + k * 100, random);
    if (steps[steps.length - 1].includes("\x1f")) throw new Error("separator");
  }
  const known = Object.entries(states).map(([id, s]) => `${index.get(id)}:${s.due}`);
  emit("Q", pack.id, modes.indexOf(mode), config.questionCount ?? 0, isSprint ? 1 : 0, config.retryMistakes ? 1 : 0, seed,
    list(known), list(steps), `${quiz.correctCount(state)},${quiz.answeredCount(state)},${state.bestStreak}`);
}

// Hunt suggestions.
for (let i = 0; i < 300; i++) {
  const pack = oneOf(packs);
  const state = quiz.createQuiz(pack, pack.regions, quiz.defaultQuizConfig({ mode: "hunt", questionCount: 1 }), {}, 0, seededRandom(1n));
  const name = fold(oneOf(pack.regions).name);
  const at = int(Math.max(1, name.length - 2));
  const text = clean(name.slice(int(2) ? 0 : at, (int(2) ? 0 : at) + 1 + int(4)));
  emit("H", pack.id, text, list(quiz.huntSuggestions(state, text).map(clean)));
}

// The daily challenge: which ten flags, at many depths and days.
const flagNumber = new Map(directory.flags.map((f, i) => [f.a, i]));
for (let i = 0; i < 400; i++) {
  const date = new Date(2026, 0, 1 + int(900), 12);
  const depth = 5 + int(91);
  const { asked, pool } = AdaptiveDaily.pick(directory.flags, depth, date);
  // The card numbers its first flags in the directory's order.
  emit("D", dayNumber(date), depth, list(asked.map((f) => flagNumber.get(f.a))), list(pool.map((f) => flagNumber.get(f.a))),
    AdaptiveDaily.mode(date));
}

// Daily depth and streaks from random histories.
for (let i = 0; i < 300; i++) {
  const today = 9000 + int(400);
  const at = (day) => new Date(2001, 0, 1 + day, 12).getTime();
  const results = [];
  for (let k = int(30); k > 0; k--) {
    const day = today - int(20);
    const total = int(11);
    results.push({ day, correct: int(total + 1), total, isDaily: int(4) !== 0, isHard: int(5) === 0 });
  }
  const depth = AdaptiveDaily.depth(results.map((r) => ({ ...r, date: at(r.day) })), new Date(at(today)));
  const streak = streakSummary(results.map((r) => at(r.day)), new Date(at(today)));
  emit("S", today, list(results.map((r) => [r.day, r.correct, r.total, r.isDaily ? 1 : 0, r.isHard ? 1 : 0].join(","))),
    depth, streak.current, streak.longest, streak.practisedToday ? 1 : 0);
}

// Achievement stats from random progress.
const niche = json("niche.json");
const index = new NicheIndex(niche);
const sizes = Object.fromEntries(catalog.sections.flatMap((s) => s.packs.map((e) => [e.id, e.regionCount])));
const studyModes = [...modes, "study"];
for (let i = 0; i < 60; i++) {
  const reviews = [];
  const small = packs.filter((p) => p.regions.length < 12);
  const full = oneOf(small);
  const chosen = new Map();
  for (const r of full.regions) chosen.set(`${full.id}/${r.id}`, { pack: full, region: r });
  for (let k = int(300); k > 0; k--) {
    const p = oneOf(places);
    chosen.set(`${p.pack.id}/${p.region.id}`, p);
  }
  for (const [key, { pack, region }] of chosen) {
    const mastery = i % 2 && pack === full ? 2 : int(4);
    const state = [
      { intervalDays: 0, lastReviewed: null }, { intervalDays: 1, lastReviewed: 1 },
      { intervalDays: 6, lastReviewed: 1 }, { intervalDays: 30, lastReviewed: 1, typed: true },
    ][mastery];
    const identity = int(10) === 0 ? "shared" + int(5) : key;
    reviews.push({ packID: pack.id, regionID: region.id, ...state, mastery, identity });
  }
  const results = [];
  const today = 9500;
  for (let k = int(40); k > 0; k--) {
    const total = int(21);
    results.push({
      packID: oneOf([oneOf(packs).id, "daily"]), mode: oneOf(studyModes), total, correct: int(total + 1), bestStreak: int(15),
      day: today - int(40), isDaily: int(4) === 0, isSprint: int(5) === 0,
    });
  }
  const stats = computeStats({
    reviews, favourites: int(5), packSizes: sizes, niche: index,
    results: results.map((r) => ({ ...r, date: new Date(2001, 0, 1 + r.day, 12).getTime() })),
    now: new Date(2001, 0, 1 + today, 12),
    identity: (p, r) => reviews.find((x) => x.packID === p && x.regionID === r).identity,
  });
  emit("A", today, stats.favourites,
    list(reviews.map((r) => {
      const entry = niche.flags[`${r.packID}/${r.regionID}`] ?? [0, 0];
      return [r.packID, r.regionID, r.identity, r.mastery, entry[0], entry[1]].join(",");
    })),
    list(results.map((r) => [r.packID, modes.indexOf(r.mode), r.correct, r.total, r.bestStreak, r.day, r.isDaily ? 1 : 0, r.isSprint ? 1 : 0].join(","))),
    list(ACHIEVEMENTS.map((a) => a.value(stats))));
}
for (const a of ACHIEVEMENTS) emit("G", a.id, a.title, a.detail, a.goal);

// Niches: each pack's, and Today's picks.
const { packNiches, nichePacks, nicheFeed, NICHES } = await load("lib/niches.ts");
for (const section of catalog.sections) {
  for (const e of section.packs) emit("P", e.id, list(packNiches(e.id, e.title, section.id)));
}
const byNiche = nichePacks(catalog);
for (let i = 0; i < 80; i++) {
  const chosen = NICHES.filter(() => int(4) === 0).map((n) => n.id);
  const day = 9000 + int(600);
  emit("F", day, list(chosen), list(nicheFeed(chosen, byNiche, directory, day).map((f) => flagNumber.get(f.a))));
}

fs.writeFileSync(process.argv[2], out.join("\n") + "\n");
console.log(`wrote ${out.length} cases`);
