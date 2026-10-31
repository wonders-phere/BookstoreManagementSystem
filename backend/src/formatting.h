
#ifndef FORMATTING_H
#define FORMATTING_H

#include <algorithm>
#include <cctype>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Formatting
{
    inline std::string toLower(const std::string& text)
    {
        std::string result = text;

        std::transform(
            result.begin(),
            result.end(),
            result.begin(),
            [](unsigned char c)
            {
                return static_cast<char>(std::tolower(c));
            }
        );

        return result;
    }

    inline std::string capitalizeWord(const std::string& word)
    {
        std::string result = toLower(word);
        bool capitalizeNext = true;

        for (char& character : result)
        {
            unsigned char c = static_cast<unsigned char>(character);

            if (std::isalnum(c))
            {
                if (capitalizeNext)
                {
                    character = static_cast<char>(std::toupper(c));
                }

                capitalizeNext = false;
            }
            else
            {
                capitalizeNext = true;
            }
        }

        return result;
    }

    inline bool isRomanNumeral(const std::string& word)
    {
        static const std::unordered_set<std::string> numerals = {
            "i", "ii", "iii", "iv", "v", "vi",
            "vii", "viii", "ix", "x", "xi", "xii",
            "xiii", "xiv", "xv", "xvi", "xvii",
            "xviii", "xix", "xx"
        };

        return numerals.count(toLower(word)) > 0;
    }

    inline bool isNameParticle(const std::string& word)
    {
        static const std::unordered_set<std::string> particles = {
            "van", "von", "de", "der", "den",
            "da", "di", "du", "la", "le",
            "del", "della", "dos", "das"
        };

        return particles.count(toLower(word)) > 0;
    }

    // Known acronyms and deliberately styled words.
    inline const std::unordered_map<std::string, std::string>& specialWords()
    {
        static const std::unordered_map<std::string, std::string> words = {
            {"nasa", "NASA"},
            {"sql", "SQL"},
            {"api", "API"},
            {"html", "HTML"},
            {"css", "CSS"},
            {"ai", "AI"},
            {"ml", "ML"},
            {"c++", "C++"},
            {"c#", "C#"},
            {"ebay", "eBay"},
            {"iphone", "iPhone"},
            {"ipad", "iPad"},
            {"macos", "macOS"},
            {"ios", "iOS"},
            {"github", "GitHub"},
            {"javascript", "JavaScript"},
            {"python", "Python"},
            {"microsoft", "Microsoft"},
            {"openai", "OpenAI"},
            {"mcdonald", "McDonald"}
        };

    return words;
}

    inline bool hasIntentionalCase(const std::string& word)
    {
        bool hasLower = false;
        bool hasUpper = false;

        for (unsigned char c : word)
        {
            if (std::islower(c)) hasLower = true;
            if (std::isupper(c)) hasUpper = true;
        }

        return hasLower && hasUpper;
    }

    inline std::string formatWord(
        const std::string& word,
        bool capitalize
    )
    {
        const auto& exceptions = specialWords();
        std::string lower = toLower(word);

        auto special = exceptions.find(lower);

        if (special != exceptions.end())
        {
            return special->second;
        }

        // Preserve intentional mixed-case input.
        if (hasIntentionalCase(word))
        {
            return word;
        }

        // Preserve unknown all-uppercase acronyms.
        bool containsLetter = false;
        bool allUpper = true;

        for (unsigned char c : word)
        {
            if (std::isalpha(c))
            {
                containsLetter = true;

                if (std::islower(c))
                {
                    allUpper = false;
                }
            }
        }

        if (containsLetter && allUpper)
        {
            return word;
        }

        return capitalize ? capitalizeWord(word) : lower;
    }

    inline std::string formatHyphenatedWord(
        const std::string& word,
        const std::unordered_set<std::string>& minorWords,
        bool capitalize
    )
    {
        std::string result;
        std::string part;
        std::vector<std::string> parts;

        for (char c : word)
        {
            if (c == '-')
            {
                parts.push_back(part);
                part.clear();
            }
            else
            {
                part += c;
            }
        }

        parts.push_back(part);

        for (size_t i = 0; i < parts.size(); ++i)
        {
            if (i > 0) result += "-";

            std::string lower = toLower(parts[i]);

            bool isMinor =
                minorWords.count(lower) > 0 &&
                i != 0 &&
                i != parts.size() - 1;

            result += formatWord(parts[i], capitalize && !isMinor);
        }

        return result;
    }

    inline std::vector<std::string> splitWords(const std::string& text)
    {
        std::vector<std::string> words;
        std::string current;

        for (char c : text)
        {
            if (std::isspace(static_cast<unsigned char>(c)))
            {
                if (!current.empty())
                {
                    words.push_back(current);
                    current.clear();
                }
            }
            else
            {
                current += c;
            }
        }

        if (!current.empty())
        {
            words.push_back(current);
        }

        return words;
    }

    inline std::string joinWords(const std::vector<std::string>& words)
    {
        std::string result;

        for (const auto& word : words)
        {
            if (!result.empty()) result += " ";
            result += word;
        }

        return result;
    }

    inline std::string formatBookTitle(const std::string& title)
    {
        static const std::unordered_set<std::string> minorWords = {
            "a", "an", "and", "as", "at", "but", "by",
            "for", "from", "in", "into", "nor", "of",
            "on", "onto", "or", "over", "per", "the",
            "to", "up", "via", "with"
        };

        std::vector<std::string> words = splitWords(title);

        for (size_t i = 0; i < words.size(); ++i)
        {
            std::string lower = toLower(words[i]);

            bool isMinor =
                minorWords.count(lower) > 0 &&
                i != 0 &&
                i != words.size() - 1;

            if (isRomanNumeral(words[i]))
            {
                words[i] = toLower(words[i]);

                std::transform(
                    words[i].begin(),
                    words[i].end(),
                    words[i].begin(),
                    [](unsigned char c)
                    {
                        return static_cast<char>(std::toupper(c));
                    }
                );
            }
            else if (words[i].find('-') != std::string::npos)
            {
                words[i] = formatHyphenatedWord(
                    words[i],
                    minorWords,
                    !isMinor
                );
            }
            else
            {
                words[i] = formatWord(words[i], !isMinor);
            }
        }

        return joinWords(words);
    }

    inline std::string formatAuthorName(const std::string& author)
    {
        std::vector<std::string> words = splitWords(author);

        for (size_t i = 0; i < words.size(); ++i)
        {
            bool capitalize = i == 0 || !isNameParticle(words[i]);

            words[i] = formatWord(words[i], capitalize);
        }

        return joinWords(words);
    }
}

#endif