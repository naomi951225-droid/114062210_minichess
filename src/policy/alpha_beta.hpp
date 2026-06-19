#pragma once
#include "search_types.hpp"
#include "game_history.hpp"

class AlphaBeta {
public:
    static SearchResult search(
        State *state,
        int depth,
        GameHistory& history,
        SearchContext& ctx
    );

    static ParamMap default_params();
    static std::vector<ParamDef> param_defs();
};