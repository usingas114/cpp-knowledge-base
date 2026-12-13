#include "SearchEngine.h"
#include "TextUtil.h"

#include <algorithm>
#include <chrono>

namespace kb {

SearchResult Search(const std::vector<Document>& docs, const SearchOptions& options) {
    const auto start = std::chrono::steady_clock::now();
    SearchResult result;

    const std::vector<std::wstring> terms = SplitTerms(options.query);
    const bool hasQuery = !terms.empty();

    for (size_t i = 0; i < docs.size(); ++i) {
        const Document& doc = docs[i];
        if (!options.chapter.empty() && doc.chapter != options.chapter) {
            continue;
        }

        SearchHit hit;
        hit.docIndex = i;

        if (!hasQuery) {
            hit.snippet = FirstMeaningfulLine(doc.text, 110);
            result.hits.push_back(std::move(hit));
            continue;
        }

        bool matchedAll = true;
        int titleHits = 0;
        int headingHits = 0;
        int bodyHits = 0;

        for (const std::wstring& term : terms) {
            const bool inTitle = doc.lowerTitle.find(term) != std::wstring::npos;
            if (options.titleOnly) {
                if (!inTitle) {
                    matchedAll = false;
                    break;
                }
                ++titleHits;
                continue;
            }

            int headingMatches = 0;
            for (const std::wstring& heading : doc.lowerHeadings) {
                if (heading.find(term) != std::wstring::npos) {
                    ++headingMatches;
                }
            }
            const int bodyMatches = static_cast<int>(CountOccurrences(doc.lowerText, term));
            if (!inTitle && headingMatches == 0 && bodyMatches == 0) {
                matchedAll = false;
                break;
            }
            if (inTitle) {
                ++titleHits;
            }
            if (headingMatches > 0) {
                ++headingHits;
            }
            bodyHits += bodyMatches;
        }

        if (!matchedAll) {
            continue;
        }

        hit.titleHits = titleHits;
        hit.headingHits = headingHits;
        hit.bodyHits = bodyHits;
        hit.score = titleHits * 1000 + headingHits * 50 + std::min(bodyHits, 200);
        hit.snippet = MakeSnippet(doc.lowerText, doc.text, terms, 70, hit.firstPos);
        if (hit.snippet.empty()) {
            hit.snippet = FirstMeaningfulLine(doc.text, 110);
        }
        result.hits.push_back(std::move(hit));
    }

    result.totalMatched = static_cast<int>(result.hits.size());
    std::stable_sort(result.hits.begin(), result.hits.end(),
                     [&docs](const SearchHit& a, const SearchHit& b) {
                         if (a.score != b.score) {
                             return a.score > b.score;
                         }
                         const Document& da = docs[a.docIndex];
                         const Document& db = docs[b.docIndex];
                         if (da.chapter != db.chapter) {
                             return da.chapter < db.chapter;
                         }
                         return da.title < db.title;
                     });

    if (result.hits.size() > options.maxResults) {
        result.hits.resize(options.maxResults);
    }

    result.elapsedMs = std::chrono::duration<double, std::milli>(
                           std::chrono::steady_clock::now() - start).count();
    return result;
}

} // namespace kb
