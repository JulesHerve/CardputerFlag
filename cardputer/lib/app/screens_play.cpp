// Quiz setup, the five game modes, flashcards, the sprint and their results.
#include <algorithm>

#include "map.h"
#include "matcher.h"
#include "quiz.h"
#include "screens_play.h"

namespace fh {

namespace {

const char* const kModeTitles[] = {"Name the Flag", "Pick the Flag", "Type the Name", "Flag Hunt", "Find on Map"};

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

void startRound(App& app, Round round, QuizConfig config, bool replace);
Round packRound(App& app, int pack);

// ---- Results ----

class ResultsScreen : public ListScreen {
 public:
  struct Row {
    int flag, pack;
    std::string name, note;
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
    const std::string values[] = {std::to_string(correct_) + " / " + std::to_string(total_),
                                  std::to_string(total_ ? int(jsRound(100.0 * correct_ / total_)) : 0) + "%",
                                  std::to_string(best_)};
    for (int i = 0; i < 3; i++) {
      int x = 6 + i * 77;
      c.card(x, 19, 74, 30, 5, app.colors.card, app.colors.separator);
      c.text(F11B, values[i], x + 37, 33, app.colors.text, Align::Center);
      c.text(F6, labels[i], x + 37, 45, app.colors.text2, Align::Center);
    }
    // The daily challenge's nichest answer takes the place of the list's heading.
    std::string heading = !nichest_.empty() ? "Nichest: " + nichest_ : rows_.empty() ? "" : pack_ < 0 ? "Today's flags" : "Review these";
    int y = 62;
    if (!heading.empty()) c.textFit(F6B, heading, 8, y, app.colors.text2, 224);
    if (rows_.empty()) {
      c.text(F9B, "Not a single mistake.", 120, 92, app.colors.text, Align::Center);
    } else {
      const int visible = (116 - y) / 17, count = int(rows_.size());
      first_ = scrollFor(selected_, first_, visible, count);
      for (int row = 0; row < visible && first_ + row < count; row++) {
        const Row& r = rows_[first_ + row];
        int top = y + 3 + row * 17;
        bool on = first_ + row == selected_;
        if (on) c.round(6, top, 228, 16, 4, app.colors.tint);
        uint16_t text = on ? app.colors.onTint : app.colors.text;
        app.drawFlag(r.flag, 9, top + 2, 19, 12);
        int w = c.textFit(F7B, r.name, 32, top + 12, text, pack_ < 0 ? 110 : 184);
        if (!r.note.empty()) c.textFit(F6, r.note, 38 + w, top + 12, on ? app.colors.onTint : app.colors.text2, 176 - w);
        if (r.correct) drawTick(app, 222, top + 5, text);
        else drawCross(app, 222, top + 5, on ? app.colors.onTint : app.colors.danger);
      }
      drawScrollMarks(app, first_, visible, count, y + 3, 115);
    }
    if (config_.isDaily) drawHints(app, {{"; .", "move"}, {"ok", "flag page"}, {"`", "done"}});
    else drawHints(app, {{"A", "play again"}, {"ok", "flag page"}, {"`", "done"}});
  }

  void key(const KeyEvent& e) override {
    if (move(e, int(rows_.size()))) return;
    if (e.key == Key::Back) app.pop();
    else if (e.key == Key::Ok && !rows_.empty()) openFlag(app, rows_[selected_].pack, rows_[selected_].region);
    else if (e.key == Key::Ok) app.pop();
    else if (e.key == Key::Char && e.ch == 'a' && !config_.isDaily) startRound(app, packRound(app, pack_), config_, true);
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
              seed(app)),
        map_(app, 0, 17, kWidth, 101) {
    if (config.mode == Mode::FindOnMap) mapped_ = map_.load(round_.pack);
    nextQuestion();
  }

  TextMode textMode() const override {
    bool typing = quiz_.config().mode == Mode::TypeName || quiz_.config().mode == Mode::Hunt;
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
    switch (quiz_.config().mode) {
      case Mode::FlagToName:
        drawNameTheFlag(c, *q);
        break;
      case Mode::NameToFlag:
        drawPickTheFlag(c, *q);
        break;
      case Mode::TypeName:
        drawTypeName(c, *q);
        break;
      case Mode::Hunt:
        drawHunt(c, *q);
        break;
      case Mode::FindOnMap:
        drawMap(c, *q);
        break;
    }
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
        if (app.store.toggleFavourite(round_.packOf[q->answer], placeOf(app, round_, q->answer))) app.checkAchievements();
      } else if (quiz_.config().mode == Mode::FindOnMap) {
        keyMap(e);
      }
      return;
    }
    switch (quiz_.config().mode) {
      case Mode::FlagToName:
      case Mode::NameToFlag:
        if (e.key == Key::Char && e.ch >= '1' && e.ch < '1' + int(q->options.size()))
          answered(quiz_.answerChoice(q->options[e.ch - '1']));
        break;
      case Mode::TypeName:
        keyTypeName(e);
        break;
      case Mode::Hunt:
        keyHunt(e);
        break;
      case Mode::FindOnMap:
        if (e.key == Key::Ok) {
          int picked = map_.pick();
          if (picked < 0) {
            app.toast("No place under the crosshair", 1200);
          } else {
            answered(quiz_.answerTapped(picked));
            if (!quiz_.outcome.correct()) map_.focus(q->answer);
          }
        } else {
          keyMap(e);
        }
        break;
    }
  }

 private:
  void nextQuestion() {
    field_.text.clear();
    hint_.clear();
    hints_ = 0;
    suggestions_.clear();
    selected_ = 0;
    if (mapped_) map_.reset();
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
    app.checkAchievements();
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
      rows.push_back({flagOf(round_, i), pack, nameOf(i), round_.pack < 0 ? app.sd.pack(pack).title : "", right, round_.at[i]});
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
    drawClose(app);
    const QuizConfig& config = quiz_.config();
    std::string middle;
    if (config.isSprint) {
      secondsShown_ = int((quiz_.timeRemaining(app.platform.now()) + 999) / 1000);
      middle = std::to_string(secondsShown_) + "s";
    } else {
      middle = std::to_string(quiz_.index + 1) + " / " + std::to_string(quiz_.questions.size());
    }
    if (config.mode == Mode::Hunt) middle = "Hunt " + middle;
    c.text(F9B, middle, 120, 12, config.isSprint && secondsShown_ <= 10 ? app.colors.danger : app.colors.text, Align::Center);
    std::string right = config.mode == Mode::Hunt ? std::to_string(quiz_.huntTilesShown()) + "/6 tiles"
                                                  : std::to_string(quiz_.correctCount()) + " · streak " +
                                                        std::to_string(quiz_.streak);
    int w = c.text(F7, right, 235, 12, app.colors.text2, Align::Right);
    if (config.mode != Mode::Hunt) drawTick(app, 235 - w - 9, 6, app.colors.text2);
    if (config.mode != Mode::Hunt) {
      c.round(7, 15, 226, 2, 1, app.colors.fill);
      if (quiz_.progress() > 0) c.round(7, 15, std::max(2, int(226 * quiz_.progress())), 2, 1, app.colors.tint);
    }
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
    bool done = quiz_.outcome.kind != OutcomeKind::None;
    drawFieldCard(app, flagOf(round_, q.answer), 7, 21, 107, 93, 93, 62);
    c.textFit(F9B, done ? verdictTitle() : "Which flag is this?", 119, 29, app.colors.text, 119);
    for (size_t i = 0; i < q.options.size(); i++) {
      int y = 32 + int(i) * 21, choice = q.options[i];
      uint16_t fill = app.colors.card, text = app.colors.text, border = app.colors.separator;
      if (done && choice == q.answer) fill = border = app.colors.tint, text = app.colors.onTint;
      else if (done && choice == quiz_.outcome.given) fill = border = app.colors.ink, text = app.colors.onInk;
      else if (done) text = app.colors.text3;
      c.card(119, y, 119, 20, 5, fill, border);
      c.text(F7, std::to_string(i + 1), 123, y + 14, text);
      drawName(c, nameOf(choice), 133, y, 102, text);
    }
    drawAnswerHints(done);
  }

  /** A name on one line, or two smaller ones if it's long. */
  void drawName(Canvas& c, const std::string& name, int x, int y, int width, uint16_t color) {
    if (c.width(F9B, name) <= width) {
      c.text(F9B, name, x, y + 15, color);
      return;
    }
    auto lines = c.wrap(F6, name, width);
    if (lines.size() == 1) c.text(F6, lines[0], x, y + 14, color);
    else {
      c.textFit(F6, lines[0], x, y + 9, color, width);
      c.textFit(F6, lines[1], x, y + 18, color, width);
    }
  }

  void drawPickTheFlag(Canvas& c, const Question& q) {
    bool done = quiz_.outcome.kind != OutcomeKind::None;
    std::string ask = done ? verdictLine(q.answer)
                           : "Which flag belongs to " + nameOf(q.answer) + "?";
    if (c.width(F9B, ask) <= 234) {
      c.text(F9B, ask, 120, 30, app.colors.text, Align::Center);
    } else {
      auto lines = c.wrap(F6, ask, 234);
      for (size_t i = 0; i < lines.size() && i < 2; i++) c.textFit(F6, lines[i], 120, 25 + int(i) * 10, app.colors.text, 234, Align::Center);
    }
    for (size_t i = 0; i < q.options.size(); i++) {
      int x = 7 + int(i % 2) * 115, y = 37 + int(i / 2) * 41, choice = q.options[i];
      uint16_t fill = app.colors.card, text = app.colors.text2, border = app.colors.separator;
      if (done && choice == q.answer) fill = border = app.colors.tint, text = app.colors.onTint;
      else if (done && choice == quiz_.outcome.given) fill = border = app.colors.ink, text = app.colors.onInk;
      c.card(x, y, 111, 39, 5, fill, border);
      c.text(F9B, std::to_string(i + 1), x + 7, y + 25, text);
      app.drawFlag(flagOf(round_, choice), x + 22, y + 3, 80, 33);
    }
    drawAnswerHints(done);
  }

  void drawAnswerHints(bool done) {
    if (done) drawHints(app, {{"F", "favourite"}, {"ok", "next"}});
    else drawHints(app, {{"1-4", "answer"}, {"`", "close"}});
  }

  void drawVerdict(Canvas& c, int x, int y, int width, int answer) {
    c.text(F11B, verdictTitle(), x, y, quiz_.outcome.correct() ? app.colors.text : app.colors.danger);
    int line = y + 16;
    for (const auto& l : c.wrap(F7, verdictDetail(answer), width)) {
      if (line > 99) break;
      c.text(F7, l, x, line, app.colors.text);
      line += 13;
    }
    bool favourite = app.store.isFavourite(app.sd.pack(round_.packOf[answer]).id, placeOf(app, round_, answer).id);
    drawHeart(app, x, 106, favourite, favourite ? app.colors.danger : app.colors.text2);
    c.text(F7B, favourite ? "Favourite" : "F Favourite", x + 10, 113, app.colors.text2);
  }

  void drawTypeName(Canvas& c, const Question& q) {
    bool done = quiz_.outcome.kind != OutcomeKind::None;
    drawFieldCard(app, flagOf(round_, q.answer), 7, 21, 107, 93, 93, 62);
    if (done) {
      drawVerdict(c, 121, 33, 112, q.answer);
      drawHints(app, {{"F", "favourite"}, {"ok", "next"}});
      return;
    }
    c.textFit(F9B, "Which flag is this?", 119, 31, app.colors.text, 119);
    drawField(app, field_.text, "Type the name…", 119, 37, 118, 23);
    int y = 74;
    for (const auto& l : c.wrap(F7B, hint_, 117)) c.text(F7B, l, 119, y, app.colors.text2), y += 13;
    drawHints(app, {{"tab", hints_ < 2 ? "hint" : "give up"}, {"ok", "check"}, {"`", "close"}});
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

  void drawHunt(Canvas& c, const Question& q) {
    bool done = quiz_.outcome.kind != OutcomeKind::None;
    int flag = flagOf(round_, q.answer);
    const FlagInfo info = app.flag(flag);
    int w = info.w[kLarge], h = info.h[kLarge], left = 7 + (104 - w) / 2, top = 28 + (70 - h) / 2;
    const std::vector<uint8_t>& bytes = app.pixels(flag, kLarge);
    if (!bytes.empty()) {
      c.fill(left - 1, top - 1, w + 2, h + 2, info.shaped ? app.colors.fill : kWhite);
      c.imagePart(bytes.data(), w, 0, 0, left, top, w, h, info.shaped);
    }
    for (int k = quiz_.huntTilesShown(); k < kHuntTiles; k++) {
      int tile = q.tileOrder[k], col = tile % 3, row = tile / 3;
      int x0 = left + col * w / 3, x1 = left + (col + 1) * w / 3, y0 = top + row * h / 2, y1 = top + (row + 1) * h / 2;
      c.fill(x0, y0, x1 - x0, y1 - y0, kSable);
      c.text(F11B, std::to_string(k + 1), (x0 + x1) / 2, (y0 + y1) / 2 + 5, kOr, Align::Center);
    }
    if (done) {
      drawVerdict(c, 118, 33, 116, q.answer);
      drawHints(app, {{"F", "favourite"}, {"ok", "next"}});
      return;
    }
    if (!quiz_.guesses.empty()) {
      c.textFit(F6, "Not " + quiz_.guesses.back(), 59, 106, app.colors.danger, 110, Align::Center);
      c.text(F6, "Guess " + std::to_string(quiz_.guesses.size() + 1) + " of 6", 59, 116, app.colors.danger, Align::Center);
    }
    c.text(F9B, "Name this flag", 118, 29, app.colors.text);
    drawField(app, field_.text, "Type a name…", 118, 34, 116, 22);
    for (size_t i = 0; i < suggestions_.size() && i < 3; i++) {
      int y = 59 + int(i) * 19;
      bool on = int(i) == selected_;
      c.card(118, y, 116, 17, 5, on ? app.colors.tint : app.colors.card, on ? app.colors.tint : app.colors.separator);
      c.textFit(F9B, suggestions_[i], 124, y + 12, on ? app.colors.onTint : app.colors.text, 106);
    }
    drawHints(app, {{"a-z", "type"}, {"tab", "complete"}, {"ok", "guess"}});
  }

  void keyHunt(const KeyEvent& e) {
    int shown = std::min(3, int(suggestions_.size()));
    if ((e.key == Key::Up || e.key == Key::Down) && shown) {
      selected_ = (selected_ + (e.key == Key::Up ? shown - 1 : 1)) % shown;
    } else if (e.key == Key::Tab && shown) {
      field_.text = suggestions_[selected_];
      suggestions_ = quiz_.huntSuggestions(field_.text);
      selected_ = 0;
    } else if (e.key == Key::Ok) {
      std::string guess = shown ? suggestions_[selected_] : field_.text;
      if (guess.empty()) return;
      size_t before = quiz_.guesses.size();
      ReviewOut review = quiz_.answerHunt(guess);
      if (quiz_.outcome.kind != OutcomeKind::None) answered(review);
      else if (quiz_.guesses.size() > before) app.beep(Beep::Wrong);
      field_.text.clear();
      suggestions_.clear();
      selected_ = 0;
    } else if (field_.key(e)) {
      suggestions_ = quiz_.huntSuggestions(field_.text);
      selected_ = 0;
    }
  }

  void drawMap(Canvas& c, const Question& q) {
    bool done = quiz_.outcome.kind != OutcomeKind::None;
    std::vector<uint16_t> fill(quiz_.regions().size(), app.store.settings.dark ? kGrey700 : kWhite);
    if (done) {
      fill[q.answer] = kOr;
      if (quiz_.outcome.given >= 0) fill[quiz_.outcome.given] = kSable;
    }
    if (mapped_) map_.draw(fill);
    // The flag in the corner, over the map.
    c.round(3, 20, 48, 33, 4, app.colors.card);
    app.drawFlag(flagOf(round_, q.answer), 6, 22, 42, 29);
    if (done) {
      auto lines = c.wrap(F7B, verdictLine(q.answer), 226);
      int rows = std::min(2, int(lines.size())), top = 117 - 3 - rows * 13;
      c.round(3, top, 234, rows * 13 + 3, 5, app.colors.card);
      for (int i = 0; i < rows; i++) c.textFit(F7B, lines[i], 120, top + 12 + i * 13, app.colors.text, 226, Align::Center);
      drawHints(app, {{"F", "favourite"}, {"ok", "next"}});
    } else {
      // The crosshair that ok picks with.
      int cx = 120, cy = 17 + 101 / 2;
      c.fill(cx - 6, cy, 13, 1, kSable);
      c.fill(cx, cy - 6, 1, 13, kSable);
      c.fill(cx - 1, cy - 1, 3, 3, kOr);
      std::string ask = "Where is it from?";
      int w = c.width(F7B, ask) + 12;
      c.round(236 - w, 20, w, 16, 7, app.colors.card);
      c.text(F7B, ask, 230, 32, app.colors.text, Align::Right);
      drawHints(app, {{"; . , /", "move"}, {"+ -", "zoom"}, {"0", "reset"}, {"ok", "pick"}});
    }
  }

  void keyMap(const KeyEvent& e) {
    if (e.key == Key::Up) map_.pan(0, -1);
    else if (e.key == Key::Down) map_.pan(0, 1);
    else if (e.key == Key::Left) map_.pan(-1, 0);
    else if (e.key == Key::Right) map_.pan(1, 0);
    else if (e.key == Key::Char && (e.ch == '=' || e.ch == '+')) map_.zoom(1.8f);
    else if (e.key == Key::Char && (e.ch == '-' || e.ch == '_')) map_.zoom(1 / 1.8f);
    else if (e.key == Key::Char && e.ch == '0') map_.reset();
  }

  Round round_;
  Quiz quiz_;
  PackMap map_;
  bool mapped_ = false, finished_ = false;
  TextField field_;
  std::string hint_;
  int hints_ = 0, selected_ = 0, secondsShown_ = 60;
  std::vector<std::string> suggestions_;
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
    drawClose(app);
    c.text(F9B, "Card " + std::to_string(at_ + 1) + " of " + std::to_string(deck_.size()), 120, 12, app.colors.text, Align::Center);
    if (!flipped_) {
      drawFieldCard(app, region.flag, 30, 17, 180, 82, 104, 70);
      c.text(F9B, "Which flag is this?", 120, 114, app.colors.text, Align::Center);
      drawHints(app, {{"ok", "flip"}, {"`", "end"}});
      return;
    }
    drawFieldCard(app, region.flag, 6, 17, 92, 72, 80, 54);
    bool favourite = app.store.isFavourite(app.sd.pack(round_.pack).id, region.id);
    drawHeart(app, 10, 99, favourite, favourite ? app.colors.danger : app.colors.text2);
    c.text(F7B, "F Favourite", 20, 106, app.colors.text2);
    if (region.niche >= 0) drawLevelTag(app, levelForScore(region.niche), 233, 16);
    int y = 42;
    auto flow = [&](const Font& font, const std::string& text, uint16_t color, int step) {
      if (text.empty()) return;
      for (const auto& l : c.wrap(font, text, 135)) {
        if (y > 114) return;
        c.text(font, l, 104, y, color);
        y += step;
      }
    };
    flow(F11B, region.name, app.colors.text, 17);
    flow(F7, region.localName, app.colors.text2, 13);
    std::string aliases;
    for (size_t i = 0; i < region.aliases.size() && i < 3; i++) aliases += (i ? ", " : "Also: ") + region.aliases[i];
    flow(F6, aliases, app.colors.text2, 12);
    flow(F6, region.note, app.colors.text, 12);
    drawHints(app, {{"1", "again"}, {"2", "hard"}, {"3", "good"}, {"4", "easy"}});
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
      if (app.store.toggleFavourite(round_.pack, region)) app.checkAchievements();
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
    app.checkAchievements();
  }

  void drawSummary(Canvas& c) {
    c.text(F13, "Session complete", 120, 20, app.colors.text, Align::Center);
    const char* labels[] = {"Knew it", "Hard", "Again"};
    const int values[] = {knew_, hard_, again_};
    for (int i = 0; i < 3; i++) {
      int x = 9 + i * 75;
      c.card(x, 28, 72, 40, 5, app.colors.card, app.colors.separator);
      c.text(F16, std::to_string(values[i]), x + 36, 48, app.colors.text, Align::Center);
      c.text(F6, labels[i], x + 36, 63, app.colors.text2, Align::Center);
    }
    int y = 83;
    for (const auto& l : c.wrap(F7, "Missed cards come back soon; ones you knew, later.", 224))
      c.text(F7, l, 120, y, app.colors.text2, Align::Center), y += 13;
    drawHints(app, {{"ok", "done"}});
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
    entries_ = {kStudy, 0, 1, 2, 3};
    if (app.sd.pack(pack).hasMap) entries_.push_back(4);
    entries_.push_back(kLength);
    entries_.push_back(kRepeat);
    selected_ = 1;
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTitle(app, "Learn");
    c.textFit(F7, app.sd.pack(pack_).title, 233, 13, app.colors.text2, 170, Align::Right);
    const int visible = 6, count = int(entries_.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      int i = first_ + row, y = 19 + row * 16, what = entries_[i];
      bool on = i == selected_;
      if (on) c.round(6, y, 228, 15, 4, app.colors.tint);
      uint16_t text = on ? app.colors.onTint : app.colors.text, soft = on ? app.colors.onTint : app.colors.text2;
      std::string title, note;
      if (what == kStudy) title = "Flashcards", note = "rate yourself";
      else if (what == kLength) title = "Length", note = lengthText();
      else if (what == kRepeat) title = "Repeat mistakes", note = retry_ ? "On" : "Off";
      else {
        title = kModeTitles[what];
        static const char* const notes[] = {"flag → name", "name → flag", "typos ok", "six tiles", "place it"};
        note = notes[what];
      }
      int w = c.text(F9B, title, 11, y + 11, text);
      c.textFit(F6, note, 228, y + 11, soft, 208 - w, Align::Right);
    }
    drawScrollMarks(app, first_, visible, count, 20, 114);
    drawHints(app, {{"; .", "move"}, {"ok", "start"}, {"`", "back"}});
  }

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
      if (!app.platform.clockSet()) {
        app.toast("Set the clock first: 0 on Today");
        return;
      }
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

void openDailyQuiz(App& app, bool hard) {
  int today = app.today();
  int depth = dailyDepth(app.store.dailyResults(), today);
  if (hard) depth = hardDepth(depth);
  app.dropPictures();
  Round round;
  round.packID = "daily";
  round.title = "Daily challenge";
  QuizConfig config;
  static const Mode modes[] = {Mode::FlagToName, Mode::NameToFlag, Mode::TypeName};
  config.mode = hard ? Mode::TypeName : modes[((today % 3) + 3) % 3];
  config.isDaily = true;
  config.isHard = hard;
  config.retryMistakes = false;

  // The ten asked first (in order), then the other places options are drawn from.
  std::vector<std::pair<int, int>> wanted;  // (pack, region)
  size_t asked = 0;
  {  // the list of every flag is big: let it go before the round is built
    std::vector<PoolFlag> pool = app.sd.dailyPool();
    DailyPick pick = dailyPick(pool, depth, today);
    auto want = [&](int poolIndex) {
      FlagInfo info = app.sd.flag(pool[poolIndex].flag);
      wanted.push_back({info.homePack, info.homeRegion});
    };
    for (int i : pick.asked) want(i);
    for (int i : pick.others) want(i);
    asked = pick.asked.size();
  }
  std::set<std::string> ignored;
  // One place at a time: whole packs are too big to hold on to.
  for (size_t i = 0; i < wanted.size(); i++) {
    Region region;
    if (wanted[i].first < 0 || !app.sd.region(wanted[i].first, wanted[i].second, region)) continue;
    for (const auto& word : app.sd.pack(wanted[i].first).ignored) ignored.insert(word);
    if (i < asked) config.fixed.push_back(int(round.regions.size()));
    QRegion q = region.quiz();
    q.id = std::to_string(wanted[i].first) + "~" + q.id;  // the same id can be in two packs
    round.regions.push_back(std::move(q));
    round.flags.push_back(uint16_t(region.flag));
    round.at.push_back(uint16_t(wanted[i].second));
    round.packOf.push_back(uint16_t(wanted[i].first));
  }
  round.ignored.assign(ignored.begin(), ignored.end());
  config.questionCount = int(config.fixed.size());
  startRound(app, std::move(round), std::move(config), false);
}

void openStudy(App& app, int pack) { app.open<StudyScreen>(pack); }

}  // namespace fh
