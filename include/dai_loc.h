// What a player reads in the chosen language (docs/UI.md): a chain of string tables with plural
// forms and named placeholders, the words the engine brings, and the checks of the loc.* commands.
#ifndef DAI_LOC_H
#define DAI_LOC_H

#include "dai_strings.h"
#include "dai_uikit.h"

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace dailoc {

using Words = std::map<std::string, std::string>;

// "de-AT" -> de-AT, de, en. The first table that has a key wins.
std::vector<std::string> fallback_chain(const std::string &language);

// The words the engine brings ("ui.*"), null for a language it has none for.
const char *builtin_table(const std::string &language);
// The keys and texts of a .daistr. False with the reason.
bool parse_table(const std::string &text, Words *out, std::string *language, std::string *error);

// CLDR plural category of an integer or decimal count: "one", "few", "many" or "other".
const char *plural_category(const std::string &language, double count);
// The categories a language needs for whole numbers.
std::vector<std::string> plural_categories(const std::string &language);

class Catalog {
public:
    // The bytes of a project's table, "" without one.
    using Reader = std::function<std::string(const std::string &language)>;
    // Loads the chain: the project's tables, then the engine's words.
    void load(const std::string &language, const Reader &project, const std::function<void(const std::string &)> &log);
    // "@key" to words, with {name} filled from the map `args` and the plural form of args.count.
    // Anything else is already words. A key nobody has is shown as it is and logged once.
    std::string text(const std::string &text, const daiui::Value *args) const;
    const std::string &language() const { return language_; }

private:
    struct Table { std::string language; Words words; };
    const std::string *find(const std::string &key) const;
    std::vector<Table> tables_;
    std::string language_;
    std::function<void(const std::string &)> log_;
    mutable std::set<std::string> missing_;
};

// ---- what loc.check, loc.pseudo and loc.fit work on -----------------------------
struct Source { std::string path, text; };

struct CheckInput {
    std::map<std::string, Words> tables;    // the project's, by language
    std::vector<Source> sources;            // scripts, scenes, films
    std::string sound_banks;                // the text of all of them
};

struct Finding {
    std::string kind, key, language, file;
    int line = 0;
    std::string detail;
};

std::vector<Finding> check(const CheckInput &input);

// Accented and about 35 % longer; {placeholders} and <tags> stay.
std::string pseudo_text(const std::string &text);
// The .daistr of the pseudo language "qps", made of these words and the engine's English ones.
std::string pseudo_table(const Words &words);

}  // namespace dailoc

#endif
