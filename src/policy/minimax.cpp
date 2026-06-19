#include <utility>
#include "state.hpp"
#include "minimax.hpp"

// 遞迴評估函數
static int minimax_eval(State* state, int depth, int ply, SearchContext& ctx) {
    ctx.nodes++;
    if (ply > ctx.seldepth) ctx.seldepth = ply;
    if (ctx.stop) return 0;

    if (state->legal_actions.empty() && state->game_state == UNKNOWN) state->get_legal_actions();
    if (state->game_state == WIN)  return P_MAX - ply;
    if (state->game_state == DRAW) return 0;
    if (state->legal_actions.empty()) return -P_MAX + ply;

    if (depth <= 0) {
        return state->evaluate(true, false, nullptr);
    }

    int best_score = M_MAX;
    for (auto& action : state->legal_actions) {
        State* next = state->next_state(action);
        bool same = next->same_player_as_parent();
        
        int raw = minimax_eval(next, depth - 1, ply + 1, ctx);
        int score = same ? raw : -raw;
        delete next;

        if (score > best_score) {
            best_score = score;
        }
    }
    return best_score;
}

SearchResult MiniMax::search(State *state, int depth, GameHistory& history, SearchContext& ctx) {
    (void)history;
    ctx.reset();
    SearchResult result;
    result.depth = depth;

    if (state->legal_actions.empty()) state->get_legal_actions();
    if (state->legal_actions.empty()) return result;

    int best_score = M_MAX;
    Move best_move = state->legal_actions[0];

    for (auto& action : state->legal_actions) {
        if (ctx.stop) break;
        
        State* next = state->next_state(action);
        bool same = next->same_player_as_parent();
        
        int raw = minimax_eval(next, depth - 1, 1, ctx);
        int score = same ? raw : -raw;
        delete next;

        if (score > best_score) {
            best_score = score;
            if (!ctx.stop) best_move = action;
        }
    }

    result.best_move = best_move;
    result.score = best_score;
    result.nodes = ctx.nodes;
    result.seldepth = ctx.seldepth;
    return result;
}

ParamMap MiniMax::default_params() { return {}; }
std::vector<ParamDef> MiniMax::param_defs() { return {}; }