#ifndef IDX_LST_SEARCH_RESULT_H
#define IDX_LST_SEARCH_RESULT_H

struct SearchResult {
    bool has_exact = false;
    int exact = 0;

    bool has_lower = false;
    int lower = 0;

    bool has_higher = false;
    int higher = 0;
};

#endif // IDX_LST_SEARCH_RESULT_H
