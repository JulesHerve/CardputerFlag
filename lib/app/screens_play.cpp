// Quiz setup, the three game modes, flashcards, the sprint and their results.
#include <algorithm>

#include "matcher.h"
#include "quiz.h"
#include "screens_play.h"

namespace fh {

namespace {

const char* const kModeTitles[] = {"Name the Flag", "Pick the Flag", "Type the Name"};

/**
 * The places a round draws from: one pack's, or the daily challenge's mix. Only what a quiz asks
 * about is held: a whole pack doesn't fit beside it, so the rest is read from the card as needed.
 */
struct Round {
  std::vector<QRegion> regions;  // handed to the quiz when one starts
  std::vector<uint16_t> flags;   // each place's flag, 0xFFFF for none
  std::vector<uint16_t> at;      // its index in its own pack
  std::vector<uint16_t> packOf;  // that pack
  std::vector<std::string> ignored;
  std::string packID, title;
  int pack = -1;  // -1 for the daily challenge
};

int flagOf(const Round& round, int i) { return round.flags[i] == 0xFFFF ? -1 : int(round.flags[i]); }

/** Everything the card says about a place. */
Region placeOf(App& app, const Round& round, int i) {
  Region region;
  app.sd.region(round.packOf[i], round.at[i], region);
  return region;
}

uint64_t seed(App& app) { return uint64_t(app.platform.now()) * 0x9E3779B97F4A7C15ULL + app.platform.ticks(); }

/** Close marks on the left, where you are in the middle, and the progress bar. */
void drawRoundHeader(App& app, const std::string& middle, float progress, uint16_t color) {
  Canvas& c = app.canvas;
  drawCross(app, 10, 12, app.colors.text2);
  drawBacktick(app, 25, 13, app.colors.text2);
  c.text(F19B, middle, 160, 22, color, Align::Center);
  c.fill(6, 32, 308, 3, app.colors.card);
  if (progress > 0) c.fill(6, 32, std::max(3, int(308 * progress)), 3, app.colors.tint);
}

void startRound(App& app, Round round, QuizConfig config, bool replace);
Round packRound(App& app, int pack);

// ---- Results ----

class ResultsScreen : public ListScreen {
 public:
  struct Row {
    int flag, pack;
    std::string name;
    int correct;  // 1 right, 0 wrong
    int region;   // index in its pack, for opening the page
  };

  ResultsScreen(App& app, int pack, QuizConfig config, std::string title, int correct, int total, int best,
                std::string nichest, std::vector<Row> rows)
      : ListScreen(app), pack_(pack), config_(std::move(config)), title_(std::move(title)),
        correct_(correct), total_(total), best_(best), nichest_(std::move(nichest)), rows_(std::move(rows)) {}

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTitle(app, title_);
    const char* labels[] = {"Score", "Accuracy", "Best run"};
    const std::string values[] = {std::to_string(correct_) + "/" + std::to_string(total_),
                                  std::to_string(total_ ? int(jsRound(100.0 * correct_ / total_)) : 0) + "%",
                                  std::to_string(best_)};
    for (int i = 0; i < 3; i++) {
      const int x = 6 + i * 104;
      c.card(x, 42, 100, 62, 9, app.colors.card, app.colors.separator, 2);
      c.text(F26, values[i], x + 50, 74, app.colors.text, Align::Center);
      c.text(F14, labels[i], x + 50, 93, app.colors.text2, Align::Center);
    }
    // The nichest right answer takes the place of the list's heading.
    const std::string heading = !nichest_.empty() ? "Nichest: " + nichest_ : rows_.empty() ? "" : "Review these";
    if (!heading.empty()) c.textFit(F15B, heading, 12, 126, app.colors.text2, 296);
    if (rows_.empty()) {
      c.text(F19B, "Not a single mistake.", 160, 164, app.colors.text, Align::Center);
      return;
    }
    const int visible = std::max(1, (app.bottom() - 135 + 1) / 37), count = int(rows_.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      const Row& r = rows_[first_ + row];
      const int y = 135 + row * 37;
      const bool on = first_ + row == selected_;
      drawRow(app, y, 36, on);
      const uint16_t text = on ? app.colors.onTint : app.colors.text;
      app.drawFlag(r.flag, 12, y + 5, 36, 26);
      c.textFit(F19B, r.name, 54, y + 25, text, 236);
      if (r.correct) drawTick(app, 295, y + 14, text);
      else drawCross(app, 296, y + 14, on ? app.colors.onTint : app.colors.danger);
    }
    drawScrollMarks(app, first_, visible, count, 137, app.bottom() - 4);
  }

  std::vector<Hint> hints() override { return {{"; .", "choose"}, {"ok", "flag"}, {"A", "again"}, {"`", "done"}}; }

  Status status() override {
    return {"Results", std::to_string(correct_) + " / " + std::to_string(total_), "Best run " + std::to_string(best_), -1};
  }

  void key(const KeyEvent& e) override {
    if (move(e, int(rows_.size()))) return;
    if (e.key == Key::Back) app.pop();
    else if (e.key == Key::Ok && !rows_.empty()) openFlag(app, rows_[selected_].pack, rows_[selected_].region);
    else if (e.key == Key::Ok) app.pop();
    else if (e.key == Key::Char && e.ch == 'a') startRound(app, packRound(app, pack_), config_, true);
  }

 private:
  int pack_;
  QuizConfig config_;
  std::string title_;
  int correct_, total_, best_;
  std::string nichest_;
  std::vector<Row> rows_;
};

// ---- The quiz ----

class QuizScreen : public Screen {
 public:
  QuizScreen(App& app, Round round, QuizConfig config)
      : Screen(app),
        round_(std::move(round)),
        quiz_(std::move(round_.regions), round_.ignored, config,
              round_.pack >= 0 ? app.store.states(round_.packID) : std::map<std::string, ReviewState>(), app.platform.now(),
              seed(app)) {
    nextQuestion();
  }

  TextMode textMode() const override {
    const bool typing = quiz_.config().mode == Mode::TypeName;
    return typing && quiz_.outcome.kind == OutcomeKind::None ? TextMode::Name : TextMode::None;
  }

  void tick() override {
    if (finished_) return;
    if (quiz_.isFinished) {
      finish();
      return;
    }
    const QuizConfig& config = quiz_.config();
    if (!config.isSprint) return;
    int64_t now = app.platform.now();
    quiz_.tick(now);
    int seconds = int((quiz_.timeRemaining(now) + 999) / 1000);
    if (seconds != secondsShown_) app.redraw();
    if (quiz_.isFinished) {
      finish();
    } else if (quiz_.outcome.correct() && app.platform.ticks() - answeredAt_ >= 900) {
      advance();
      app.redraw();
    }
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    const Question* q = quiz_.current();
    if (!q) return;
    drawHeader(c);
    const Mode mode = quiz_.config().mode;
    if (mode == Mode::FlagToName) drawNameTheFlag(c, *q);
    else if (mode == Mode::NameToFlag) drawPickTheFlag(c, *q);
    else drawTypeName(c, *q);
  }

  Status status() override {
    if (finished_ || !quiz_.current()) return {};
    Status s;
    s.title = kModeTitles[int(quiz_.config().mode)];
    s.big = "Score " + std::to_string(quiz_.correctCount());
    s.line = "Streak " + std::to_string(quiz_.streak);
    if (quiz_.config().isSprint) {
      const int seconds = int((quiz_.timeRemaining(app.platform.now()) + 999) / 1000);
      s.line += " \xC2\xB7 " + std::to_string(seconds) + "s left";
      s.timeLeft = std::max(0, std::min(60, seconds)) / 60.0f;
    } else {
      s.line += " \xC2\xB7 " + std::to_string(quiz_.index + 1) + " of " + std::to_string(quiz_.questions.size());
    }
    return s;
  }

  std::vector<Hint> hints() override {
    if (finished_ || !quiz_.current()) return {};
    if (quiz_.outcome.kind != OutcomeKind::None) return {{"ok", "next"}, {"F", "favourite"}, {"`", "close"}};
    if (quiz_.config().mode == Mode::TypeName)
      return {{"a-z", "type"}, {"ok", "check"}, {"tab", hints_ < 2 ? "hint" : "give up"}, {"del", "erase"}, {"`", "close"}};
    return {{"1-4", "answer"}, {"`", "close"}};
  }

  void key(const KeyEvent& e) override {
    if (finished_) return;
    if (quiz_.isFinished) {
      finish();
      return;
    }
    const Question* q = quiz_.current();
    if (!q) return;
    if (e.key == Key::Back) {
      if (quiz_.answeredCount() > 0) {
        quiz_.finish();
        finish();
      } else {
        app.pop();
      }
      return;
    }
    if (quiz_.outcome.kind != OutcomeKind::None) {
      if (e.key == Key::Ok) advance();
      else if (e.key == Key::Char && e.ch == 'f') {
        app.store.toggleFavourite(round_.packOf[q->answer], placeOf(app, round_, q->answer));
      }
      return;
    }
    if (quiz_.config().mode == Mode::TypeName) keyTypeName(e);
    else if (e.key == Key::Char && e.ch >= '1' && e.ch < '1' + int(q->options.size()))
      answered(quiz_.answerChoice(q->options[e.ch - '1']));
  }

 private:
  void nextQuestion() {
    field_.text.clear();
    hint_.clear();
    hints_ = 0;
  }

  void advance() {
    quiz_.advance(app.platform.now());
    nextQuestion();
    if (quiz_.isFinished) finish();
  }

  void answered(const ReviewOut& review) {
    if (quiz_.outcome.kind == OutcomeKind::None) return;
    if (review.region >= 0)
      app.store.recordReview(round_.packOf[review.region], placeOf(app, round_, review.region), review.grade,
                             quiz_.config().mode == Mode::TypeName);
    answeredAt_ = app.platform.ticks();
    app.beep(quiz_.outcome.correct() ? Beep::Correct : Beep::Wrong);
  }

  void finish() {
    if (finished_) return;
    finished_ = true;
    const QuizConfig& config = quiz_.config();
    if (quiz_.answeredCount() == 0 && !config.isSprint) {
      app.pop();
      return;
    }
    Session s;
    s.pack = round_.packID;
    s.mode = int(config.mode);
    s.correct = quiz_.correctCount();
    s.total = quiz_.answeredCount();
    s.bestStreak = quiz_.bestStreak;
    s.date = app.platform.now();
    s.day = app.today();
    s.isDaily = config.isDaily;
    s.isHard = config.isHard;
    s.isSprint = config.isSprint;
    if (s.total > 0) app.store.addSession(s);
    app.beep(Beep::Done);

    double share = s.total ? double(s.correct) / s.total : 0;
    bool perfect = s.total > 0 && s.correct == s.total;
    std::string title = config.isSprint ? "Time's up!"
                        : perfect       ? (config.isDaily ? "Perfect daily!" : "Perfect round!")
                        : share >= 0.8  ? "Great work!"
                        : share >= 0.5  ? "Getting there"
                                        : "Keep practising";
    std::vector<ResultsScreen::Row> rows;
    rows.reserve(config.isDaily ? quiz_.log.size() : quiz_.mistakes().size());
    auto add = [&](int i, bool right) {
      int pack = round_.packOf[i];
      rows.push_back({flagOf(round_, i), pack, nameOf(i), right, round_.at[i]});
    };
    if (config.isDaily) {
      for (const auto& entry : quiz_.log)
        if (!entry.isRetry) add(entry.region, entry.correct);
    } else {
      for (int i : quiz_.mistakes()) add(i, false);
    }
    int nichest = quiz_.nichestCorrect();
    app.swapTo<ResultsScreen>(round_.pack, config, title, s.correct, s.total, s.bestStreak,
                              nichest < 0 ? std::string() : nameOf(nichest), rows);
  }

  void drawHeader(Canvas& c) {
    const QuizConfig& config = quiz_.config();
    std::string middle;
    if (config.isSprint) {
      secondsShown_ = int((quiz_.timeRemaining(app.platform.now()) + 999) / 1000);
      middle = std::to_string(secondsShown_) + "s";
    } else {
      middle = std::to_string(quiz_.index + 1) + " / " + std::to_string(quiz_.questions.size());
    }
    drawRoundHeader(app, middle, float(quiz_.progress()),
                    config.isSprint && secondsShown_ <= 10 ? app.colors.danger : app.colors.text);
    const std::string right = std::to_string(quiz_.correctCount()) + " · streak " + std::to_string(quiz_.streak);
    const int w = c.text(F15, right, 308, 21, app.colors.text2, Align::Right);
    drawTick(app, 308 - w - 14, 12, app.colors.text2);
  }

  /** "Correct! Peru" or "Not quite. The answer was Peru." */
  std::string verdictLine(int answer) const {
    std::string title = verdictTitle();
    if (title.back() != '!') title += ".";
    return title + " " + verdictDetail(answer);
  }

  std::string verdictTitle() const {
    return quiz_.outcome.kind == OutcomeKind::Correct ? "Correct!"
           : quiz_.outcome.kind == OutcomeKind::Close ? "Close enough!"
                                                      : "Not quite";
  }

  const std::string& nameOf(int i) const { return quiz_.regions()[i].name; }

  std::string verdictDetail(int answer) const {
    const std::string& name = nameOf(answer);
    if (quiz_.outcome.kind == OutcomeKind::Correct) {
      const std::string local = placeOf(app, round_, answer).localName;
      return name + (local.empty() ? "" : " (" + local + ")");
    }
    if (quiz_.outcome.kind == OutcomeKind::Close) return "It's spelled " + quiz_.outcome.spelling + ".";
    if (quiz_.outcome.given >= 0)
      return "That's " + nameOf(quiz_.outcome.given) + ". The answer was " + name + ".";
    return "The answer was " + name + ".";
  }

  void drawNameTheFlag(Canvas& c, const Question& q) {
    const bool done = quiz_.outcome.kind != OutcomeKind::None;
    drawFieldCard(app, flagOf(round_, q.answer), 6, 48, 136, 150, 120, 82);
    const char* const ask = c.width(F17B, "Which flag is this?") <= 164 ? "Which flag is this?" : "Which flag?";
    c.textFit(F17B, done ? verdictTitle() : ask, 150, 61,
              done && !quiz_.outcome.correct() ? app.colors.danger : app.colors.text, 164);
    for (size_t i = 0; i < q.options.size(); i++) {
      const int y = 67 + int(i) * 34, choice = q.options[i];
      const bool right = done && choice == q.answer, wrong = done && !right && choice == quiz_.outcome.given;
      uint16_t fill = app.colors.card, text = app.colors.text, border = app.colors.separator;
      if (right) fill = border = app.colors.tint, text = app.colors.onTint;
      else if (wrong) fill = border = app.colors.danger, text = app.colors.onInk;
      else if (done) text = app.colors.text3;
      c.card(150, y, 164, 31, 8, fill, border);
      c.text(F14B, std::to_string(i + 1), 158, y + 20, text);
      drawName(c, nameOf(choice), 174, y, right || wrong ? 118 : 134, text);
      if (right) drawTick(app, 296, y + 11, text);
      if (wrong) drawCross(app, 297, y + 11, text);
    }
  }

  /** A name on one line, or two smaller ones if it's long. */
  void drawName(Canvas& c, const std::string& name, int x, int y, int width, uint16_t color) {
    if (c.width(F15B, name) <= width) {
      c.text(F15B, name, x, y + 21, color);
      return;
    }
    const auto lines = c.wrap(F13, name, width);
    if (lines.size() == 1) c.text(F13, lines[0], x, y + 20, color);
    else {
      c.textFit(F13, lines[0], x, y + 13, color, width);
      c.textFit(F13, lines[1], x, y + 27, color, width);
    }
  }

  /** A long verdict breaks before "The answer was" rather than wherever it runs out of room. */
  std::vector<std::string> sentences(Canvas& c, const std::string& text, int width) {
    const size_t at = text.find(" The answer");
    if (at != std::string::npos && c.width(F15B, text) > width) {
      const std::string first = text.substr(0, at), second = text.substr(at + 1);
      if (c.width(F15B, first) <= width && c.width(F15B, second) <= width) return {first, second};
    }
    return c.wrap(F15B, text, width);
  }

  void drawPickTheFlag(Canvas& c, const Question& q) {
    const bool done = quiz_.outcome.kind != OutcomeKind::None;
    const std::string ask = done ? verdictLine(q.answer) : "Which flag belongs to " + nameOf(q.answer) + "?";
    if (c.width(F19B, ask) <= 306) {
      c.text(F19B, ask, 160, 59, app.colors.text, Align::Center);
    } else {
      const auto lines = sentences(c, ask, 306);
      for (size_t i = 0; i < lines.size() && i < 2; i++)
        c.textFit(F15B, lines[i], 160, 52 + int(i) * 17, app.colors.text, 306, Align::Center);
    }
    for (size_t i = 0; i < q.options.size(); i++) {
      const int x = 6 + int(i % 2) * 157, choice = q.options[i];
      // Answered, the tiles move down to make room for two lines of verdict.
      const int y = done ? 79 + int(i / 2) * 67 : 73 + int(i / 2) * 69, high = done ? 61 : 65;
      const bool right = done && choice == q.answer, wrong = done && !right && choice == quiz_.outcome.given;
      uint16_t fill = app.colors.card, text = app.colors.text, border = app.colors.separator;
      if (right) fill = app.colors.tint, text = app.colors.onTint;
      else if (wrong) fill = app.colors.danger, text = app.colors.onInk;
      c.card(x, y, 151, high, 9, fill, border, 2);
      const std::string number = std::to_string(i + 1);
      const int middle = y + high / 2;
      const int w = c.text(F15B, number, x + 12, middle + 6, text);
      if (right) drawTick(app, x + 16 + w, middle - 4, text);
      if (wrong) drawCross(app, x + 16 + w, middle - 4, text);
      app.drawFlag(flagOf(round_, choice), x + 52, y + (high - 53) / 2, 90, 53, 1, app.colors.separator);
    }
  }

  /** The verdict beside the flag: the answer in large text, and the favourite button. */
  void drawVerdict(Canvas& c, int y, int answer) {
    constexpr int x = 154, width = 162;
    c.text(F26, verdictTitle(), x, y, quiz_.outcome.correct() ? app.colors.text : app.colors.danger);
    std::string lead, big = nameOf(answer) + ".";
    if (quiz_.outcome.kind == OutcomeKind::Correct) {
      const std::string local = placeOf(app, round_, answer).localName;
      big = nameOf(answer);
      if (!local.empty()) big += " (" + local + ")";
    } else if (quiz_.outcome.kind == OutcomeKind::Close) {
      lead = "It's spelled";
      big = quiz_.outcome.spelling + ".";
    } else if (quiz_.outcome.given >= 0) {
      lead = "That's " + nameOf(quiz_.outcome.given) + ". The answer was";
    } else {
      lead = "The answer was";
    }
    int line = y + 24;
    for (const auto& l : c.wrap(F15, lead, width)) {
      c.text(F15, l, x, line, app.colors.text);
      line += 18;
    }
    const bool large = c.wrap(F22, big, width).size() <= 2;
    const Font& font = large ? F22 : F17B;
    line += large ? 6 : 2;
    int drawn = 0;
    for (const auto& l : c.wrap(font, big, width)) {
      if (drawn++ == 3 || line > app.bottom() - 36) break;
      c.textFit(font, l, x, line, app.colors.text, width);
      line += font.cap + 9;
    }
    const bool favourite = app.store.isFavourite(app.sd.pack(round_.packOf[answer]).id, placeOf(app, round_, answer).id);
    const std::string label = favourite ? "Favourite" : "F Favourite";
    const uint16_t text = favourite ? app.colors.onTint : app.colors.text;
    const int top = std::min(std::max(152, line - 8), app.bottom() - 29);
    c.round(x, top, c.width(F15B, label) + 44, 28, 14, favourite ? app.colors.tint : app.colors.card);
    drawHeart(app, x + 11, top + 9, favourite, text);
    c.text(F15B, label, x + 30, top + 19, text);
  }

  void drawTypeName(Canvas& c, const Question& q) {
    const bool done = quiz_.outcome.kind != OutcomeKind::None;
    if (done) {
      drawFieldCard(app, flagOf(round_, q.answer), 6, 48, 140, 150, 124, 82);
      drawVerdict(c, 89, q.answer);
      return;
    }
    drawFieldCard(app, flagOf(round_, q.answer), 6, 41, 150, 140, 134, 88);
    // A hint needs the room under the box, so the question moves up for it.
    const int lift = hint_.empty() ? 0 : 24;
    c.text(F22, "Which flag", 164, 82 - lift, app.colors.text);
    c.text(F22, "is this?", 164, 105 - lift, app.colors.text);
    drawField(app, field_.text, c.width(F15B, "Type the name…") <= 126 ? "Type the name…" : "Name…", 164, 120 - lift,
              150, 38);
    int y = 176 - lift;
    for (const auto& l : c.wrap(F14B, hint_, 150)) {
      if (y > app.bottom() - 4) break;
      c.textFit(F14B, l, 164, y, app.colors.text2, 150);
      y += 17;
    }
  }

  void keyTypeName(const KeyEvent& e) {
    if (e.key == Key::Tab) {
      if (hints_ < 2) {
        hint_ = quiz_.hint();
        hints_++;
      } else {
        answered(quiz_.giveUp());
      }
    } else if (e.key == Key::Ok) {
      if (!field_.text.empty()) answered(quiz_.answerTyped(field_.text));
    } else if (field_.key(e)) {
      // An exact answer is accepted as soon as it's complete, as on the phone.
      if (e.key == Key::Char && quiz_.isTypedAnswerExact(field_.text)) answered(quiz_.answerTyped(field_.text));
    }
  }

  Round round_;
  Quiz quiz_;
  bool finished_ = false;
  TextField field_;
  std::string hint_;
  int hints_ = 0, secondsShown_ = 60;
  uint32_t answeredAt_ = 0;
};

void startRound(App& app, Round round, QuizConfig config, bool replace) {
  bool any = false;
  for (const auto& r : round.regions) any = any || r.quizzable;
  if (!any) {
    app.toast("Nothing to ask in this pack yet");
    return;
  }
  if (replace) app.swapTo<QuizScreen>(std::move(round), std::move(config));
  else app.open<QuizScreen>(std::move(round), std::move(config));
}

Round packRound(App& app, int pack) {
  app.dropPictures();
  const PackInfo& info = app.sd.pack(pack);
  Round round;
  round.pack = pack;
  round.packID = info.id;
  round.title = info.title;
  round.ignored = info.ignored;
  app.sd.loadQuiz(pack, round.regions, round.flags);
  for (size_t i = 0; i < round.regions.size(); i++) round.at.push_back(uint16_t(i));
  round.packOf.assign(round.regions.size(), uint16_t(pack));
  return round;
}

// ---- Flashcards ----

class StudyScreen : public Screen {
 public:
  StudyScreen(App& app, int pack) : Screen(app), round_(packRound(app, pack)) {
    std::vector<int> pool;
    for (int i = 0; i < int(round_.regions.size()); i++)
      if (round_.regions[i].quizzable) pool.push_back(i);
    Random random(seed(app));
    deck_ = pickRegions(round_.regions, pool, app.store.states(round_.packID), 20, app.platform.now(), random);
    std::vector<QRegion>().swap(round_.regions);  // the cards are read one at a time
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    if (at_ >= int(deck_.size())) {
      drawSummary(c);
      return;
    }
    const Region& region = card();
    drawRoundHeader(app, "Card " + std::to_string(at_ + 1) + " of " + std::to_string(deck_.size()),
                    float(at_) / deck_.size(), app.colors.text);
    if (!flipped_) {
      drawFieldCard(app, region.flag, 35, 37, 250, 142, 176, 130);
      c.text(F22, "Which flag is this?", 160, 204, app.colors.text, Align::Center);
      return;
    }
    drawFieldCard(app, region.flag, 6, 45, 150, 132, 136, 104);
    constexpr int x = 164, width = 150;
    // The name, as large as it fits.
    int y = 84;
    if (c.width(F31, region.name) <= width) {
      c.text(F31, region.name, x, y, app.colors.text);
    } else {
      const bool two = c.wrap(F22, region.name, width).size() <= 2;
      const Font& font = two ? F22 : F17B;
      y = two ? 68 : 58;
      int drawn = 0;
      for (const auto& l : c.wrap(font, region.name, width)) {
        if (drawn++ == 3) break;
        if (drawn > 1) y += font.cap + 9;
        c.textFit(font, l, x, y, app.colors.text, width);
      }
    }
    y += 14;
    const int level = region.niche >= 0 ? levelForScore(region.niche) : 0;
    const int tag = levelTagWidth(app, level);
    if (tag) drawLevelTag(app, level, x + tag, y);
    if (app.store.isFavourite(app.sd.pack(round_.pack).id, region.id))
      drawHeart(app, x + tag + (tag ? 10 : 0), y + 5, true, app.colors.danger);
    y += 21 + 19;
    const int last = app.bottom() - 4;
    auto flow = [&](const Font& font, const std::string& text, uint16_t color) {
      if (text.empty()) return;
      for (const auto& l : c.wrap(font, text, width)) {
        if (y > last) return;
        c.textFit(font, l, x, y, color, width);
        y += 17;
      }
    };
    flow(F14B, region.localName, app.colors.text2);
    std::string aliases;
    for (size_t i = 0; i < region.aliases.size() && i < 3; i++) aliases += (i ? ", " : "Also: ") + region.aliases[i];
    flow(F14, aliases, app.colors.text2);
    flow(F14, region.note, app.colors.text);
    // The question, if the card's own words left room for it.
    y += 6;
    if (y + 18 <= last) {
      c.text(F15B, "How well did", x, y, app.colors.text2);
      c.text(F15B, "you know it?", x, y + 18, app.colors.text2);
    }
  }

  Status status() override {
    const std::string knew = "Knew " + std::to_string(knew_) + " \xC2\xB7 hard " + std::to_string(hard_) +
                             " \xC2\xB7 again " + std::to_string(again_);
    if (at_ >= int(deck_.size())) return {"Flashcards", "Done", knew, -1};
    return {"Flashcards", "Card " + std::to_string(at_ + 1) + " of " + std::to_string(deck_.size()), knew, -1};
  }

  std::vector<Hint> hints() override {
    if (at_ >= int(deck_.size())) return {{"ok", "done"}};
    if (!flipped_) return {{"ok", "flip"}, {"`", "end"}};
    return {{"1", "again"}, {"2", "hard"}, {"3", "good"}, {"4", "easy"}, {"F", "favourite"}, {"ok", "front"}, {"`", "end"}};
  }

  void key(const KeyEvent& e) override {
    if (at_ >= int(deck_.size())) {
      if (e.key == Key::Ok || e.key == Key::Back) app.pop();
      return;
    }
    if (e.key == Key::Back) {
      save();
      app.pop();
      return;
    }
    if (!flipped_) {
      if (e.key == Key::Ok) flipped_ = true;
      return;
    }
    const Region& region = card();
    if (e.key == Key::Ok) flipped_ = false;
    else if (e.key == Key::Char && e.ch == 'f') {
      app.store.toggleFavourite(round_.pack, region);
    } else if (e.key == Key::Char && e.ch >= '1' && e.ch <= '4') {
      static const Grade grades[] = {Grade::Again, Grade::Hard, Grade::Good, Grade::Easy};
      Grade grade = grades[e.ch - '1'];
      app.store.recordReview(round_.pack, region, grade, false);
      if (grade == Grade::Again) again_++;
      else if (grade == Grade::Hard) hard_++;
      else knew_++;
      at_++;
      flipped_ = false;
      if (at_ >= int(deck_.size())) {
        save();
        app.beep(Beep::Done);
      }
    }
  }

 private:
  void save() {
    int total = knew_ + hard_ + again_;
    if (saved_ || !total) return;
    saved_ = true;
    Session s;
    s.pack = round_.packID;
    s.mode = -1;
    s.correct = knew_ + hard_;
    s.total = total;
    s.date = app.platform.now();
    s.day = app.today();
    app.store.addSession(s);
  }

  void drawSummary(Canvas& c) {
    c.text(F26, "Session complete", 160, 51, app.colors.text, Align::Center);
    const char* labels[] = {"Knew it", "Hard", "Again"};
    const int values[] = {knew_, hard_, again_};
    for (int i = 0; i < 3; i++) {
      const int x = 16 + i * 99;
      c.card(x, 67, 90, 66, 9, app.colors.card, app.colors.separator, 2);
      c.text(F26, std::to_string(values[i]), x + 45, 101, app.colors.text, Align::Center);
      c.text(F14B, labels[i], x + 45, 122, app.colors.text2, Align::Center);
    }
    int y = 159;
    for (const auto& l : c.wrap(F15, "Missed cards come back soon; ones you knew, later.", 260))
      c.text(F15, l, 160, y, app.colors.text2, Align::Center), y += 22;
  }

  /** The card being shown, read once. */
  const Region& card() {
    if (cardAt_ != at_) card_ = placeOf(app, round_, deck_[at_]), cardAt_ = at_;
    return card_;
  }

  Round round_;
  Region card_;
  int cardAt_ = -1;
  std::vector<int> deck_;
  int at_ = 0, knew_ = 0, hard_ = 0, again_ = 0;
  bool flipped_ = false, saved_ = false;
};

// ---- Setup ----

class SetupScreen : public ListScreen {
 public:
  SetupScreen(App& app, int pack) : ListScreen(app), pack_(pack) {
    entries_ = {kStudy, 0, 1, 2, kLength, kRepeat};
    selected_ = 1;
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    c.text(F22, "Learn", 12, 24, app.colors.text);
    c.textFit(F14B, app.sd.pack(pack_).title, 308, 23, app.colors.text2, 232, Align::Right);
    const int visible = (app.bottom() - 31) / 29, count = int(entries_.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      const int i = first_ + row, y = 31 + row * 29, what = entries_[i];
      const bool on = i == selected_;
      drawRow(app, y, 29, on);
      const uint16_t text = on ? app.colors.onTint : app.colors.text, soft = on ? app.colors.onTint : app.colors.text2;
      std::string title, note;
      if (what == kStudy) title = "Flashcards", note = "rate yourself";
      else if (what == kLength) title = "Length", note = lengthText();
      else if (what == kRepeat) title = "Repeat mistakes", note = retry_ ? "On" : "Off";
      else {
        title = kModeTitles[what];
        static const char* const notes[] = {"flag → name", "name → flag", "typos ok"};
        note = notes[what];
      }
      const int w = c.text(F17B, title, 12, y + 21, text);
      c.textFit(F15, note, 308, y + 20, soft, 284 - w, Align::Right);
    }
    drawScrollMarks(app, first_, visible, count, 33, app.bottom() - 4);
  }

  std::vector<Hint> hints() override { return {{"; .", "choose"}, {"ok", "start"}, {", /", "change"}, {"`", "back"}}; }

  void key(const KeyEvent& e) override {
    if (move(e, int(entries_.size()))) return;
    if (e.key == Key::Back) {
      app.pop();
      return;
    }
    int what = entries_[selected_];
    bool change = e.key == Key::Ok || e.key == Key::Left || e.key == Key::Right;
    if (what == kLength && change) {
      length_ = (length_ + (e.key == Key::Left ? 3 : 1)) % 4;
    } else if (what == kRepeat && change) {
      retry_ = !retry_;
    } else if (e.key == Key::Ok) {
      if (what == kStudy) {
        app.swapTo<StudyScreen>(pack_);
        return;
      }
      QuizConfig config;
      config.mode = Mode(what);
      config.isSprint = length_ == 3;
      config.questionCount = length_ == 1 ? 10 : length_ == 2 ? 20 : 0;
      config.retryMistakes = retry_;
      startRound(app, packRound(app, pack_), config, true);
    }
  }

 private:
  static constexpr int kStudy = -1, kLength = 10, kRepeat = 11;

  std::string lengthText() const {
    static const char* const names[] = {"All", "10", "20", "60-second sprint"};
    return names[length_];
  }

  int pack_;
  std::vector<int> entries_;
  int length_ = 0;
  bool retry_ = false;
};

}  // namespace

void openQuizSetup(App& app, int pack) { app.open<SetupScreen>(pack); }

void openStudy(App& app, int pack) { app.open<StudyScreen>(pack); }

}  // namespace fh
