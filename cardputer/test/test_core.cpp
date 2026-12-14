// Tests for lib/core on the computer: the app's own test cases (src/lib/__tests__), then
// thousands of answers from the app's TypeScript (gen_vectors.mjs) that C++ must reproduce.
//   python cardputer/test/run.py
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

#include "achievements.h"
#include "logic.h"
#include "matcher.h"
#include "quiz.h"
#include "sdformat.h"

using namespace fh;
using std::string;
using std::vector;

static int checks = 0, failures = 0;
#define CHECK(condition)                                                                    \
  do {                                                                                      \
    checks++;                                                                               \
    if (!(condition)) {                                                                     \
      if (++failures <= 30) std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition); \
    }                                                                                       \
  } while (0)

// ---------- helpers ----------
static QRegion region(const string& id, int difficulty = 2, const string& name = "") {
  QRegion r;
  r.id = id;
  r.name = name.empty() ? id : name;
  r.difficulty = difficulty;
  return r;
}
static vector<QRegion> regionsNamed(std::initializer_list<const char*> ids) {
  vector<QRegion> out;
  for (auto id : ids) out.push_back(region(id));
  return out;
}
static QuizConfig config(Mode mode, int count, bool retry = true) {
  QuizConfig c;
  c.mode = mode;
  c.questionCount = count;
  c.retryMistakes = retry;
  return c;
}
static VerdictKind kindOf(const string& input, vector<string> names, vector<string> others = {}, vector<string> ignored = {}) {
  return AnswerMatcher(ignored).check(input, names, others).kind;
}
static const int64_t NOW = 1700000000000LL;

// ---------- answerMatcher.test.ts ----------
static void matcherTests() {
  const auto E = VerdictKind::Exact, C = VerdictKind::Close, W = VerdictKind::Wrong;
  CHECK(kindOf("cote d'ivoire", {"Côte d'Ivoire"}) == E);
  CHECK(kindOf("  SAO TOME & PRINCIPE ", {"São Tomé and Príncipe"}) == E);
  CHECK(kindOf("hokkaido", {"Hokkaidō"}) == E);
  CHECK(kindOf("lodz", {"Łódź"}) == E);
  CHECK(kindOf("Bahamas", {"The Bahamas"}) == E);
  CHECK(kindOf("St Lucia", {"Saint Lucia"}) == E);
  CHECK(kindOf("st. kitts and nevis", {"Saint Kitts and Nevis"}) == E);
  CHECK(kindOf("Ivory Coast", {"Côte d'Ivoire", "Ivory Coast"}) == E);
  Verdict v = AnswerMatcher().check("Phillipines", {"Philippines"});
  CHECK(v.kind == C && v.spelling == "Philippines");
  v = AnswerMatcher().check("Kazakstan", {"Kazakhstan"});
  CHECK(v.kind == C && v.spelling == "Kazakhstan");
  CHECK(kindOf("Pero", {"Peru"}) == W);
  CHECK(kindOf("Iran", {"Iraq"}) == W);
  CHECK(kindOf("Austria", {"Australia"}) == W);
  CHECK(kindOf("", {"France"}) == W);
  CHECK(kindOf("Gambia", {"Zambia"}) == C);
  CHECK(kindOf("Gambia", {"Zambia"}, {"The Gambia"}) == W);
  CHECK(kindOf("Zambia", {"Zambia"}, {"The Gambia"}) == E);
  CHECK(kindOf("Aichi Prefecture", {"Aichi"}, {}, {"prefecture", "ken", "to"}) == E);
  CHECK(kindOf("aichi-ken", {"Aichi"}, {}, {"prefecture", "ken", "to"}) == E);
  CHECK(kindOf("Tokyo-to", {"Tokyo"}, {}, {"prefecture", "ken", "to"}) == E);
  CHECK(levenshtein("kitten", "sitting") == 3);
  CHECK(levenshtein("", "abc") == 3);
  CHECK(levenshtein("same", "same") == 0);
}

// ---------- srs.test.ts ----------
static void srsTests() {
  ReviewState s = review(initialReviewState(NOW), Grade::Good, NOW);
  CHECK(s.intervalDays == 1 && s.repetitions == 1);
  s = review(s, Grade::Good, NOW);
  CHECK(s.intervalDays == 3);
  s = review(s, Grade::Good, NOW);
  CHECK(s.intervalDays > 3);
  CHECK(std::abs(s.intervalDays - int(jsRound(3 * s.ease))) <= 1);
  CHECK(s.due == NOW + s.intervalDays * kDayMs);

  s = initialReviewState(NOW);
  for (int i = 0; i < 4; i++) s = review(s, Grade::Good, NOW);
  double easeBefore = s.ease;
  s = review(s, Grade::Again, NOW);
  CHECK(s.repetitions == 0 && s.lapses == 1 && s.intervalDays == 0);
  CHECK(s.due == NOW + kRelearnDelayMs);
  CHECK(s.ease < easeBefore);

  s = initialReviewState(NOW);
  for (int i = 0; i < 20; i++) s = review(s, Grade::Again, NOW);
  CHECK(s.ease == kMinimumEase);

  CHECK(masteryOf(initialReviewState(NOW)) == Mastery::New);
  ReviewState m;
  m.lastReviewed = NOW;
  m.intervalDays = 1;
  CHECK(masteryOf(m) == Mastery::Learning);
  m.intervalDays = 6;
  CHECK(masteryOf(m) == Mastery::Familiar);
  m.intervalDays = 30;
  m.typed = true;
  CHECK(masteryOf(m) == Mastery::Mastered);

  s = initialReviewState(0);
  for (int i = 0; i < 5; i++) s = review(s, Grade::Good, i);
  CHECK(s.intervalDays >= 21 && masteryOf(s) == Mastery::Familiar);
  s = review(s, Grade::Good, 10, true);
  CHECK(masteryOf(s) == Mastery::Mastered);
  s = review(s, Grade::Again, 11);
  for (int i = 0; i < 6; i++) s = review(s, Grade::Good, 12 + i);
  CHECK(masteryOf(s) == Mastery::Familiar);
}

// ---------- quiz.test.ts ----------
static void quizTests() {
  auto ids = [](const vector<QRegion>& r, const vector<int>& picked) {
    vector<string> out;
    for (int i : picked) out.push_back(r[i].id);
    return out;
  };
  auto has = [](const vector<string>& v, const string& x) { return std::find(v.begin(), v.end(), x) != v.end(); };
  auto all = [](size_t n) {
    vector<int> v(n);
    for (size_t i = 0; i < n; i++) v[i] = int(i);
    return v;
  };
  {  // due regions come before new, and new before later
    auto r = regionsNamed({"A", "B", "C", "D"});
    std::map<string, ReviewState> states;
    states["A"] = initialReviewState(NOW);
    states["A"].due = NOW + kDayMs;
    states["A"].lastReviewed = NOW;
    states["B"] = initialReviewState(NOW);
    states["B"].due = NOW - 60000;
    states["B"].lastReviewed = NOW;
    Random random(1);
    auto picked = ids(r, pickRegions(r, all(4), states, 2, NOW, random));
    CHECK(picked.size() == 2 && has(picked, "B") && !has(picked, "A"));
  }
  {
    vector<QRegion> r{region("HARD", 3), region("EASY", 1), region("MID")};
    Random random(7);
    auto picked = ids(r, pickRegions(r, all(3), {}, 1, NOW, random));
    CHECK(picked == vector<string>{"EASY"});
  }
  {
    vector<QRegion> r;
    for (int i = 0; i < 30; i++) r.push_back(region("R" + std::to_string(i)));
    Random random(3);
    CHECK(pickRegions(r, all(30), {}, 0, NOW, random).size() == 30);
  }
  {
    vector<QRegion> r;
    for (int i = 0; i < 10; i++) r.push_back(region("R" + std::to_string(i)));
    Random random(42);
    for (int answer = 0; answer < 10; answer++) {
      auto options = pickOptions(r, answer, all(10), 4, random);
      CHECK(options.size() == 4);
      CHECK(std::find(options.begin(), options.end(), answer) != options.end());
      CHECK(std::set<int>(options.begin(), options.end()).size() == 4);
    }
    auto two = regionsNamed({"A", "B"});
    CHECK(pickOptions(two, 0, all(2), 4, random).size() == 2);
  }

  auto regions = regionsNamed({"France", "Germany", "Italy", "Spain", "Portugal"});
  {
    Quiz q(regions, {}, config(Mode::FlagToName, 3), {}, NOW, 11);
    CHECK(q.current()->options.size() == 4);
    ReviewOut reviewed = q.answerChoice(q.current()->answer);
    CHECK(q.outcome.kind == OutcomeKind::Correct && q.correctCount() == 1 && q.streak == 1);
    CHECK(reviewed.region >= 0 && reviewed.grade == Grade::Good);
  }
  {  // a wrong answer is retried, but only the first attempt counts
    Quiz q(regions, {}, config(Mode::TypeName, 1), {}, NOW, 12);
    int answer = q.current()->answer;
    ReviewOut first = q.answerTyped("Atlantis");
    CHECK(q.outcome.kind == OutcomeKind::Wrong && q.outcome.given < 0);
    q.advance(NOW);
    CHECK(!q.isFinished && q.current()->isRetry && q.current()->answer == answer);
    ReviewOut second = q.answerTyped(regions[answer].name);
    q.advance(NOW);
    CHECK(q.isFinished && q.correctCount() == 0 && q.answeredCount() == 1);
    CHECK(first.region == answer && first.grade == Grade::Again && second.region < 0);
    CHECK(q.mistakes() == vector<int>{answer});
  }
  {
    Quiz q(regions, {}, config(Mode::TypeName, 1), {}, NOW, 13);
    string name = regions[q.current()->answer].name;
    string lower = fold(name);
    CHECK(!q.isTypedAnswerExact(name.substr(0, 2)));
    CHECK(!q.isTypedAnswerExact(name.substr(0, name.size() - 1)));
    CHECK(q.isTypedAnswerExact(lower));
    CHECK(!q.isTypedAnswerExact(""));
  }
  {  // a typo is close and graded hard
    Quiz q(regions, {}, config(Mode::TypeName, 5), {}, NOW, 14);
    while (q.current() && regions[q.current()->answer].name.size() < 6) {
      q.giveUp();
      q.advance(NOW);
    }
    string name = regions[q.current()->answer].name;
    ReviewOut reviewed = q.answerTyped(name.substr(0, name.size() - 1));
    CHECK(q.outcome.kind == OutcomeKind::Close && q.outcome.spelling == name && reviewed.grade == Grade::Hard);
  }
  {
    Quiz q(regions, {}, config(Mode::FindOnMap, 2), {}, NOW, 15);
    int answer = q.current()->answer;
    CHECK(q.current()->options.empty());
    int other = answer == 0 ? 1 : 0;
    q.answerTapped(other);
    CHECK(q.outcome.kind == OutcomeKind::Wrong && q.outcome.given == other && q.streak == 0);
  }
  {
    QuizConfig sprint = config(Mode::FlagToName, 10);
    sprint.isSprint = true;
    Quiz q(regions, {}, sprint, {}, NOW, 16);
    for (int i = 0; i < 12; i++) {
      q.answerChoice(q.current()->answer);
      q.advance(NOW + 1000);
    }
    CHECK(!q.isFinished && q.questions.size() >= 12);
    q.tick(NOW + kSprintMs + 1000);
    CHECK(q.isFinished && q.correctCount() == 12);
  }
  {
    auto more = regions;
    more.push_back(region("Blank"));
    more.back().quizzable = false;
    more.push_back(region("Shared"));
    more.back().quizzable = false;
    Quiz q(more, {}, config(Mode::FlagToName, 0), {}, NOW, 17);
    for (const auto& question : q.questions) {
      CHECK(more[question.answer].quizzable);
      for (int o : question.options) CHECK(more[o].quizzable);
    }
  }

  vector<QRegion> hunt;
  for (const char* id : {"A", "B", "C", "D", "E"}) hunt.push_back(region(id, 2, string("Place ") + id));
  {
    Quiz q(hunt, {}, config(Mode::Hunt, 1, false), {}, NOW, 3);
    auto order = q.current()->tileOrder;
    std::sort(order.begin(), order.end());
    CHECK((order == vector<int>{0, 1, 2, 3, 4, 5}));
    CHECK(q.huntTilesShown() == 1);
    string wrong = hunt[q.current()->answer == 0 ? 1 : 0].name;
    for (int i = 1; i < kHuntTiles; i++) {
      q.answerHunt(wrong);
      CHECK(q.outcome.kind == OutcomeKind::None && q.huntTilesShown() == i + 1);
    }
    ReviewOut last = q.answerHunt(wrong);
    CHECK(q.outcome.kind == OutcomeKind::Wrong && last.grade == Grade::Again);
  }
  {
    Quiz a(hunt, {}, config(Mode::Hunt, 1), {}, NOW, 4);
    ReviewOut early = a.answerHunt(hunt[a.current()->answer].name);
    CHECK(a.outcome.kind == OutcomeKind::Correct && early.grade == Grade::Good);
    Quiz b(hunt, {}, config(Mode::Hunt, 1), {}, NOW, 4);
    int answer = b.current()->answer;
    for (int i = 0; i < 3; i++) b.answerHunt(hunt[answer == 0 ? 1 : 0].name);
    CHECK(b.answerHunt(hunt[answer].name).grade == Grade::Hard);
  }
  {
    Quiz q(hunt, {}, config(Mode::Hunt, 1), {}, NOW, 5);
    CHECK(q.huntSuggestions("place").size() == 5);
    CHECK(q.huntSuggestions("place c") == vector<string>{"Place C"});
  }
  {
    vector<QRegion> pack{region("FK", 2, "Falkland Islands"), regions[1]};
    pack[1].quizzable = false;
    Quiz q(pack, {"islands"}, config(Mode::TypeName, 1), {}, NOW, 1);
    CHECK(!q.isTypedAnswerExact("Is"));
    CHECK(!q.isTypedAnswerExact("Falkland"));
    CHECK(q.isTypedAnswerExact("falkland islands"));
    q.answerTyped("Falkland");
    CHECK(q.outcome.kind == OutcomeKind::Correct);
  }
}

// ---------- achievements.test.ts, engagement.test.ts ----------
static void engagementTests() {
  std::set<string> grouped, ids;
  size_t count = 0;
  for (const auto& g : achievementGroups())
    for (const char* id : g.ids) grouped.insert(id), count++;
  for (const auto& a : achievements()) ids.insert(a.id);
  CHECK(grouped.size() == count && grouped == ids && ids.size() == achievements().size());

  const int today = 9000;
  CHECK(streakSummary({today, today - 1, today - 2}, today).current == 3);
  CHECK(streakSummary({today - 1, today - 2}, today).current == 2);
  CHECK(!streakSummary({today - 1, today - 2}, today).practisedToday);
  CHECK(streakSummary({today - 2, today - 3}, today).current == 0);
  CHECK(streakSummary({today - 2, today - 3}, today).longest == 2);
  CHECK(dayNumber(2001, 1, 1) == 0);
  CHECK(weekday(dayNumber(2026, 12, 13)) == 0);  // a Sunday
  CHECK(weekday(dayNumber(2026, 11, 25)) == 3);  // a Wednesday

  CHECK(dailyDepth({}, today) == kDailyStartDepth);
  CHECK(dailyDepth({{today - 1, 10, 10, true, false}}, today) > kDailyStartDepth);
  CHECK(dailyDepth({{today - 1, 0, 10, true, false}}, today) < kDailyStartDepth);
  CHECK(dailyDepth({{today, 10, 10, true, false}}, today) == kDailyStartDepth);
  CHECK(dailyDepth({{today - 1, 10, 10, true, true}}, today) == kDailyStartDepth);
  CHECK(hardDepth(15) == 35 && hardDepth(90) == 95);
}

// ---------- the app's own answers ----------
static vector<string> split(const string& s, char at, bool keepEmpty = true) {
  vector<string> out;
  if (s.empty()) return out;
  size_t from = 0;
  while (true) {
    size_t to = s.find(at, from);
    string part = s.substr(from, to == string::npos ? string::npos : to - from);
    if (keepEmpty || !part.empty()) out.push_back(part);
    if (to == string::npos) break;
    from = to + 1;
  }
  return out;
}

static void vectorTests(const string& vectors, const string& sdDir) {
  std::ifstream in(vectors, std::ios::binary);
  CHECK(in.good());
  SdData sd([&](const string& name, uint32_t offset, void* into, uint32_t length) -> bool {
    std::ifstream f(sdDir + "/" + name, std::ios::binary);
    f.seekg(offset);
    f.read(static_cast<char*>(into), length);
    return bool(f);
  });
  CHECK(sd.open());

  auto loadPackRegions = [&](const string& id, vector<QRegion>& regions, vector<string>& ignored) {
    int index = sd.packIndex(id);
    CHECK(index >= 0);
    PackInfo info = sd.pack(index);
    PackData data = sd.loadPack(index);
    ignored = info.ignored;
    for (const auto& r : data.regions) regions.push_back(r.quiz());
  };

  vector<PoolFlag> pool = sd.dailyPool();
  std::map<char, int> seen;
  string line;
  vector<string> daily;
  int achievementAt = 0;
  while (std::getline(in, line)) {
    auto f = split(line, '\t');
    if (f.empty()) continue;
    char kind = f[0][0];
    seen[kind]++;
    if (kind == 'N') {
      AnswerMatcher m(split(f[1], '\x1f'));
      CHECK(fold(f[2]) == f[3]);
      CHECK(m.normalize(f[2]) == f[4]);
      CHECK(m.full(f[2]) == f[5]);
      CHECK(tolerance(m.normalize(f[2])) == std::stoi(f[6]));
    } else if (kind == 'M') {
      AnswerMatcher m(split(f[1], '\x1f'));
      Verdict v = m.check(f[2], split(f[3], '\x1f'), split(f[4], '\x1f'));
      string got = v.kind == VerdictKind::Exact ? "exact" : v.kind == VerdictKind::Close ? "close" : "wrong";
      CHECK(got == f[5]);
      CHECK(v.spelling == f[6]);
      // JavaScript counts code points here too (Array.from).
      CHECK(levenshtein(f[2], split(f[3], '\x1f')[0]) == std::stoi(f[7]));
    } else if (kind == 'R') {
      ReviewState s = initialReviewState(1700000000000LL);
      for (const auto& step : split(f[1], '\x1f')) {
        auto v = split(step, ',');
        s = review(s, Grade(std::stoi(v[0])), std::stoll(v[2]), v[1] == "1");
        CHECK(std::abs(s.ease - std::stod(v[3])) < 1e-12);
        CHECK(s.intervalDays == std::stoi(v[4]) && s.repetitions == std::stoi(v[5]) && s.lapses == std::stoi(v[6]));
        CHECK(s.due == std::stoll(v[7]) && int(masteryOf(s)) == std::stoi(v[8]));
      }
    } else if (kind == 'Q') {
      vector<QRegion> regions;
      vector<string> ignored;
      loadPackRegions(f[1], regions, ignored);
      QuizConfig c;
      c.mode = Mode(std::stoi(f[2]));
      c.questionCount = std::stoi(f[3]);
      c.isSprint = f[4] == "1";
      c.retryMistakes = f[5] == "1";
      const int64_t now = 1700000000000LL;
      std::map<string, ReviewState> states;
      for (const auto& k : split(f[7], '\x1f')) {
        auto v = split(k, ':');
        ReviewState s = initialReviewState(now);
        s.lastReviewed = now - 1000;
        s.due = std::stoll(v[1]);
        states[regions[std::stoi(v[0])].id] = s;
      }
      Quiz q(regions, ignored, c, states, now, std::stoull(f[6]));
      int k = 0;
      for (const auto& step : split(f[8], '\x1f')) {
        // answer,options,tiles,retry,action,outcome,grade,streak,guesses (the action may hold commas)
        auto v = split(step, ',');
        CHECK(q.current() != nullptr);
        if (!q.current()) break;
        const Question question = *q.current();
        auto joined = [](const vector<int>& items) {
          string out;
          for (int i : items) out += (out.empty() ? "" : ".") + std::to_string(i);
          return out;
        };
        CHECK(question.answer == std::stoi(v[0]));
        CHECK(joined(question.options) == v[1]);
        CHECK(joined(question.tileOrder) == v[2]);
        CHECK(int(question.isRetry) == std::stoi(v[3]));
        string action = v[4];
        for (size_t i = 5; i + 4 < v.size(); i++) action += "," + v[i];
        ReviewOut reviewed;
        if (action[0] == 'c') reviewed = q.answerChoice(std::stoi(action.substr(1)));
        else if (action[0] == 'm') reviewed = q.answerTapped(std::stoi(action.substr(1)));
        else if (action[0] == 'g') reviewed = q.giveUp();
        else reviewed = c.mode == Mode::Hunt ? q.answerHunt(action.substr(1)) : q.answerTyped(action.substr(1));
        static const char* const outcomes[] = {"", "correct", "close", "wrong"};
        size_t n = v.size();
        CHECK(string(outcomes[int(q.outcome.kind)]) == v[n - 4]);
        CHECK((reviewed.region < 0 ? 0 : int(reviewed.grade)) == std::stoi(v[n - 3]));
        CHECK(q.streak == std::stoi(v[n - 2]));
        CHECK(int(q.guesses.size()) == std::stoi(v[n - 1]));
        if (q.outcome.kind != OutcomeKind::None) q.advance(now + k * 100);
        k++;
      }
      auto totals = split(f[9], ',');
      CHECK(q.correctCount() == std::stoi(totals[0]) && q.answeredCount() == std::stoi(totals[1]) &&
            q.bestStreak == std::stoi(totals[2]));
    } else if (kind == 'H') {
      vector<QRegion> regions;
      vector<string> ignored;
      loadPackRegions(f[1], regions, ignored);
      QuizConfig c;
      c.mode = Mode::Hunt;
      c.questionCount = 1;
      Quiz q(regions, ignored, c, {}, 0, 1);
      CHECK(q.huntSuggestions(f[2]) == split(f.size() > 3 ? f[3] : "", '\x1f'));
    } else if (kind == 'D') {
      daily.push_back(line);
    } else if (kind == 'S') {
      vector<DailyResult> results;
      std::set<int> days;
      for (const auto& r : split(f[2], '\x1f')) {
        auto v = split(r, ',');
        results.push_back({std::stoi(v[0]), std::stoi(v[1]), std::stoi(v[2]), v[3] == "1", v[4] == "1"});
        days.insert(std::stoi(v[0]));
      }
      int today = std::stoi(f[1]);
      CHECK(dailyDepth(results, today) == std::stoi(f[3]));
      Streak s = streakSummary(days, today);
      CHECK(s.current == std::stoi(f[4]) && s.longest == std::stoi(f[5]) && int(s.practisedToday) == std::stoi(f[6]));
    } else if (kind == 'A') {
      vector<StatReview> reviews;
      for (const auto& r : split(f[3], '\x1f')) {
        auto v = split(r, ',');
        reviews.push_back({v[0], v[0] + "/" + v[1], v[2], Mastery(std::stoi(v[3])), std::stod(v[4]), std::stoi(v[5])});
      }
      vector<StatResult> results;
      for (const auto& r : split(f[4], '\x1f')) {
        auto v = split(r, ',');
        results.push_back({v[0], std::stoi(v[1]), std::stoi(v[2]), std::stoi(v[3]), std::stoi(v[4]), std::stoi(v[5]),
                           v[6] == "1", v[7] == "1"});
      }
      std::map<string, int> sizes;
      for (int i = 0; i < sd.packCount(); i++) {
        PackInfo info = sd.pack(i);
        sizes[info.id] = info.count;
      }
      StatsBuilder builder(sd.rankedCount());
      std::map<string, int> identities;
      for (const auto& r : reviews) {
        int identity = identities.emplace(r.identity, int(identities.size())).first->second;
        builder.review(r.pack, identity, r.mastery, r.score, r.rank);
      }
      for (const auto& r : results) builder.result(r);
      AchievementStats stats = builder.finish(std::stoi(f[2]), sizes, {}, std::stoi(f[1]));
      auto expected = split(f[5], '\x1f');
      for (size_t i = 0; i < achievements().size(); i++) CHECK(achievements()[i].value(stats) == std::stoi(expected[i]));
    } else if (kind == 'P') {
      const PackInfo& p = sd.pack(sd.packIndex(f[1]));
      CHECK(packNiches(p.id, p.section, p.tag) == split(f.size() > 2 ? f[2] : "", '\x1f'));
    } else if (kind == 'F') {
      auto chosen = split(f[2], '\x1f');
      vector<int> packs;
      for (int i = 0; i < sd.packCount(); i++) {
        for (const auto& n : packNiches(sd.pack(i).id, sd.pack(i).section, sd.pack(i).tag))
          if (std::find(chosen.begin(), chosen.end(), n) != chosen.end()) {
            packs.push_back(i);
            break;
          }
      }
      vector<string> got;
      for (int flag : nicheFeed(sd.flagsInPacks(packs), std::stoi(f[1]))) got.push_back(std::to_string(flag));
      CHECK(got == split(f.size() > 3 ? f[3] : "", '\x1f'));
    } else if (kind == 'G') {
      const Achievement& a = achievements()[achievementAt++];
      CHECK(f[1] == a.id && f[2] == a.title && f[3] == a.detail && std::stoi(f[4]) == a.goal);
    }
  }

  for (const auto& d : daily) {
    auto f = split(d, '\t');
    int day = std::stoi(f[1]), depth = std::stoi(f[2]);
    DailyPick pick = dailyPick(pool, depth, day);
    auto numbers = [&](const vector<int>& items) {
      vector<string> out;
      for (int i : items) out.push_back(std::to_string(pool[i].flag));
      return out;
    };
    CHECK(numbers(pick.asked) == split(f[3], '\x1f'));
    CHECK(numbers(pick.others) == split(f[4], '\x1f'));
    static const char* const modes[] = {"flagToName", "nameToFlag", "typeName"};
    CHECK(f[5] == modes[((day % 3) + 3) % 3]);
  }
  for (const auto& entry : seen) std::printf("  %c cases: %d\n", entry.first, entry.second);
}

int main(int argc, char** argv) {
  matcherTests();
  srsTests();
  quizTests();
  engagementTests();
  std::printf("app's test cases: %d checks, %d failed\n", checks, failures);
  int before = checks;
  if (argc > 2) vectorTests(argv[1], argv[2]);
  std::printf("compared with the app: %d checks\n", checks - before);
  std::printf("TOTAL %d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
