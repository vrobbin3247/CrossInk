#include "FlashcardsActivity.h"

#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cctype>
#include <cstring>

#include "FlashcardsStyle.h"
#include "components/UITheme.h"
#include "util/Dictionary.h"
#include "util/DictionaryRegistry.h"
#include "util/HtmlToPlainText.h"

namespace {
// A card needs the first senses, not a whole entry. Read at most this much.
constexpr uint32_t kMeaningBytes = 4096;
constexpr int kMaxBlocks = 80;
constexpr char kHeadingMark = '\x01';
constexpr char kItemMark = '\x02';

// "(botany) Extending..." becomes the tag BOTANY and the rest of the sense.
std::string takeTag(std::string& sense) {
  if (sense.empty() || sense[0] != '(') return {};
  const size_t close = sense.find(')');
  if (close == std::string::npos) return {};
  const size_t comma = std::min(sense.find(','), close);
  std::string tag = sense.substr(1, comma - 1);
  if (tag.empty() || tag.size() > 14) return {};
  for (char& c : tag) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));

  size_t rest = close + 1;
  while (rest < sense.size() && sense[rest] == ' ') ++rest;
  if (comma < close) {
    size_t more = comma + 1;
    while (more < close && sense[more] == ' ') ++more;
    sense = '(' + sense.substr(more, close - more) + ") " + sense.substr(rest);
  } else {
    sense.erase(0, rest);
  }
  return tag;
}

// Reads the start of a definition as plain text. Empty when it cannot be found.
std::string lookUpMeaning(GfxRenderer& renderer, const std::string& word, const char* cachePath) {
  const std::string folder = Dictionary::readDictPath(cachePath);
  if (folder.empty()) return {};
  const DictPaths paths(folder);
  // A dictionary that was not prepared on a computer needs an index built once.
  if (!Storage.exists(paths.idxOft().c_str()) && !Storage.exists(paths.quickIdx().c_str())) {
    GUI.drawPopup(renderer, tr(STR_LOADING));
  }
  Dictionary::prepareQuickIndex({}, cachePath);

  bool stemmed = false;
  DictLocation location = Dictionary::locateWithStemVariants(word, &stemmed, {}, cachePath);
  if (!location.found) location = Dictionary::resolveAltForm(word, cachePath);
  if (!location.found) return {};

  DictionaryDefinitionSource source;
  if (!source.open(location)) return {};
  const DictInfo info = Dictionary::readInfo(location.folderPath.c_str());
  const DictDefinitionSlice slice = Dictionary::resolveDefinitionSlice(location, info, source);
  if (!slice.found) return {};

  HalFile file;
  if (!Storage.openFileForRead("FLASH", source.path().c_str(), file) || !file.seek(slice.offset)) return {};
  const uint32_t length = std::min(slice.size, kMeaningBytes);
  std::string text(length, '\0');
  const bool complete = file.read(&text[0], length) == static_cast<int>(length);
  file.close();
  if (!complete) return {};

  if (length < slice.size) {
    // Drop the tag or UTF-8 character that the cut went through.
    const size_t tag = text.rfind('<');
    if (slice.isHtml && tag != std::string::npos) text.resize(tag);
    while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) text.pop_back();
    if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xC0) text.pop_back();
    text += "...";
  }
  if (!slice.isHtml) return text;
  // Mark senses and bold paragraphs (parts of speech) so they can be styled.
  const auto mark = [&text](const char* tag, const char marker) {
    const size_t length = strlen(tag);
    for (size_t at = text.find(tag); at != std::string::npos; at = text.find(tag, at + length + 1)) {
      text.insert(at + length, 1, marker);
    }
  };
  mark("<li>", kItemMark);
  mark("<p><b>", kHeadingMark);
  return htmlToPlainText(text, ' ');
}
}  // namespace

void FlashcardsActivity::onEnter() {
  Activity::onEnter();
#if CROSSINK_SCALABLE_FONTS
  ensureScalableBuiltinFamily(renderer, CrossPointSettings::BITTER);
  ensureScalableBuiltinFamily(renderer, CrossPointSettings::LEXENDDECA);
#endif

  if (Dictionary::readDictPath().empty()) {
    // Picks the first installed dictionary, as opening Dictionary settings would.
    dictionaryRegistry.discover();
    dictionaryRegistry.clear();
  }

  deck = makeUniqueNoThrow<FlashcardDeck>();
  if (!deck || !deck->load()) {
    LOG_ERR("FLASH", "Cannot open flashcards");
    deck.reset();
    onGoHome(HomeMenuItem::FLASHCARDS);
    return;
  }

  if (Dictionary::readDictPath().empty()) {
    state = State::NoDictionary;
  } else if (deck->size() == 0) {
    state = State::NoWords;
  } else {
    startRound();
  }
  requestUpdate();
}

void FlashcardsActivity::onExit() {
  if (deck) deck->save();
  deck.reset();
  std::vector<Block>().swap(meaning);
  std::vector<uint16_t>().swap(pageStarts);
  Activity::onExit();
}

void FlashcardsActivity::startRound() { beginRound(deck->pick(queue, FlashcardDeck::kRoundSize)); }

void FlashcardsActivity::startMissedRound() {
  int count = 0;
  for (int i = 0; i < roundWords; ++i) {
    if (missed.test(queue[i])) queue[count++] = queue[i];
  }
  beginRound(count);
}

void FlashcardsActivity::beginRound(const int cards) {
  queued = cards;
  roundWords = cards;
  position = 0;
  got = 0;
  missed.reset();
  state = State::Front;
}

void FlashcardsActivity::loadMeaning() {
  const int card = queue[position];
  char cache[FlashcardDeck::kCachePathBytes];
  deck->cachePath(card, cache, sizeof(cache));
  layoutMeaning(lookUpMeaning(renderer, deck->wordAt(card), cache));
}

void FlashcardsActivity::layoutMeaning(const std::string& text) {
  using namespace FlashcardsStyle;
  const int width = textWidth();
  meaning.clear();
  meaning.reserve(32);
  size_t start = 0;
  bool first = true;
  uint8_t number = 0;
  while (start < text.size() && static_cast<int>(meaning.size()) < kMaxBlocks) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string paragraph = text.substr(start, end - start);
    start = end + 1;

    const bool heading = paragraph.find(kHeadingMark) != std::string::npos;
    const bool item = paragraph.find(kItemMark) != std::string::npos;
    paragraph.erase(std::remove_if(paragraph.begin(), paragraph.end(),
                                   [](const char c) { return c == kHeadingMark || c == kItemMark; }),
                    paragraph.end());
    paragraph.erase(0, paragraph.find_first_not_of(' '));
    if (paragraph.empty()) continue;
    // The pronunciation line uses symbols the interface font does not have.
    const bool pronunciation = first && (paragraph[0] == '/' || paragraph[0] == '[');
    first = false;
    if (pronunciation) continue;

    Block block;
    const size_t colon = paragraph.find(':');
    if (heading) {
      block.kind = Block::Kind::Heading;
      for (char& c : paragraph) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
      block.label = std::move(paragraph);
      number = 0;
    } else if (item && colon != std::string::npos &&
               (paragraph.compare(0, 7, "Synonym") == 0 || paragraph.compare(0, 7, "Antonym") == 0)) {
      block.kind = Block::Kind::Chip;
      block.label = paragraph.substr(0, colon);
      paragraph.erase(0, colon + 1);
      paragraph.erase(0, paragraph.find_first_not_of(' '));
      block.lines.push_back(std::move(paragraph));
    } else if (item) {
      block.kind = Block::Kind::Sense;
      block.number = ++number;
      block.label = takeTag(paragraph);
      const int room = width - kNumberGap;
      const int tag = block.label.empty() ? 0 : renderer.getTextWidth(SMALL_FONT_ID, block.label.c_str()) + 20;
      block.lines = wrap(renderer, sans(), paragraph, room - tag, room);
    } else {
      block.lines = wrap(renderer, sans(), paragraph, width, width);
    }
    meaning.push_back(std::move(block));
  }
  if (meaning.empty()) {
    Block block;
    block.lines.emplace_back(tr(STR_FLASHCARDS_NO_MEANING));
    meaning.push_back(std::move(block));
  }

  // Whole blocks go on a page; a heading stays with what follows it.
  pageStarts.assign(1, 0);
  const int height = meaningHeight();
  int used = 0;
  for (size_t i = 0; i < meaning.size(); ++i) {
    int needed = blockHeight(meaning[i], used == 0);
    if (meaning[i].kind == Block::Kind::Heading && i + 1 < meaning.size()) needed += blockHeight(meaning[i + 1], false);
    if (used > 0 && used + needed > height) {
      pageStarts.push_back(static_cast<uint16_t>(i));
      // A page that continues a section repeats its heading.
      used = meaning[i].kind == Block::Kind::Heading ? 0 : blockHeight(Block{Block::Kind::Heading}, true);
    }
    used += blockHeight(meaning[i], used == 0);
  }
  page = 0;
}

void FlashcardsActivity::reveal() {
  RenderLock lock;
  loadMeaning();
  state = State::Back;
}

void FlashcardsActivity::rate(const bool knewIt) {
  RenderLock lock;
  const uint16_t card = queue[position];
  deck->answer(card, knewIt);
  wrong[position] = !knewIt;
  if (knewIt && !missed.test(card)) ++got;
  if (!knewIt) {
    missed.set(card);
    if (queued < kQueueSize) queue[queued++] = card;
  }
  if (++position >= queued) {
    deck->save();
    state = State::Summary;
  } else {
    state = State::Front;
  }
}

void FlashcardsActivity::loop() {
  using Button = MappedInputManager::Button;
  if (mappedInput.wasReleased(Button::Back)) {
    onGoHome(HomeMenuItem::FLASHCARDS);
    return;
  }

  switch (state) {
    case State::Front:
      if (mappedInput.wasReleased(Button::Confirm)) {
        reveal();
        requestUpdate();
      }
      break;
    case State::Back: {
      if (mappedInput.wasReleased(Button::Left)) {
        rate(false);
        requestUpdate();
        break;
      }
      if (mappedInput.wasReleased(Button::Right)) {
        rate(true);
        requestUpdate();
        break;
      }
      const int pages = static_cast<int>(pageStarts.size());
      int turn = 0;
      if (mappedInput.wasReleased(Button::Down)) turn = 1;
      if (mappedInput.wasReleased(Button::Up)) turn = -1;
      if (turn != 0 && page + turn >= 0 && page + turn < pages) {
        RenderLock lock;
        page += turn;
        requestUpdate();
      }
      break;
    }
    case State::Summary:
      if (mappedInput.wasReleased(Button::Confirm)) {
        RenderLock lock;
        if (missed.any()) {
          startMissedRound();
        } else {
          startRound();
        }
        requestUpdate();
      }
      break;
    case State::NoWords:
    case State::NoDictionary:
      break;
  }
}
