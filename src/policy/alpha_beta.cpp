#include <algorithm>
#include <vector>

#include "state.hpp"
#include "alpha_beta.hpp"

namespace {

constexpr int MAX_QDEPTH = 6;

bool interrupted(SearchContext& ctx) {
    if (ctx.stop || ctx.timed_out) return true;
    return (ctx.nodes & 255U) == 0 && ctx.stop_requested();
}

int capture_value(const State* state, const Move& move) {
    int opponent = 1 - state->player;
    return state->board.board[opponent][move.second.first][move.second.second];
}

int q_search(State* state, SearchContext& ctx, int alpha, int beta,
             int ply, int qdepth = 0) {
    ctx.nodes++;
    ctx.seldepth = std::max(ctx.seldepth, ply);
    if (interrupted(ctx)) return 0;

    if (state->legal_actions.empty() && state->game_state == UNKNOWN) {
        state->get_legal_actions();
    }
    if (state->game_state == WIN) return P_MAX - ply;
    if (state->game_state == DRAW) return 0;
    if (state->legal_actions.empty()) return -P_MAX + ply;

    int stand_pat = state->evaluate(true, true, nullptr);
    if (stand_pat >= beta) return beta;
    alpha = std::max(alpha, stand_pat);
    if (qdepth >= MAX_QDEPTH) return stand_pat;

    std::vector<Move> captures;
    for (const Move& move : state->legal_actions) {
        if (capture_value(state, move) != 0) captures.push_back(move);
    }
    std::stable_sort(captures.begin(), captures.end(), [&](const Move& a, const Move& b) {
        return capture_value(state, a) > capture_value(state, b);
    });

    int best = stand_pat;
    for (const Move& move : captures) {
        State* child = state->next_state(move);
        bool same_player = child->same_player_as_parent();
        int raw = same_player
            ? q_search(child, ctx, alpha, beta, ply + 1, qdepth + 1)
            : q_search(child, ctx, -beta, -alpha, ply + 1, qdepth + 1);
        int score = same_player ? raw : -raw;
        delete child;

        if (ctx.stop_requested()) return 0;
        best = std::max(best, score);
        alpha = std::max(alpha, best);
        if (alpha >= beta) break;
    }
    return best;
}

int alpha_beta(State* state, int depth, int ply, SearchContext& ctx,
               int alpha, int beta) {
    ctx.nodes++;
    ctx.seldepth = std::max(ctx.seldepth, ply);
    if (interrupted(ctx)) return 0;

    if (state->legal_actions.empty() && state->game_state == UNKNOWN) {
        state->get_legal_actions();
    }
    if (state->game_state == WIN) return P_MAX - ply;
    if (state->game_state == DRAW) return 0;
    if (state->legal_actions.empty()) return -P_MAX + ply;
    if (depth <= 0) return q_search(state, ctx, alpha, beta, ply);

    std::vector<Move> moves = state->legal_actions;
    std::stable_sort(moves.begin(), moves.end(), [&](const Move& a, const Move& b) {
        return capture_value(state, a) > capture_value(state, b);
    });

    int best = M_MAX;
    for (const Move& move : moves) {
        State* child = state->next_state(move);
        bool same_player = child->same_player_as_parent();
        int raw = same_player
            ? alpha_beta(child, depth - 1, ply + 1, ctx, alpha, beta)
            : alpha_beta(child, depth - 1, ply + 1, ctx, -beta, -alpha);
        int score = same_player ? raw : -raw;
        delete child;

        if (ctx.stop_requested()) return 0;
        best = std::max(best, score);
        alpha = std::max(alpha, best);
        if (alpha >= beta) break;
    }
    return best;
}

} // namespace

SearchResult AlphaBeta::search(State* state, int depth, GameHistory& history,
                               SearchContext& ctx) {
    (void)history;
    ctx.reset();
    SearchResult result;

    if (state->legal_actions.empty()) state->get_legal_actions();
    if (state->legal_actions.empty()) return result;

    std::vector<Move> moves = state->legal_actions;
    std::stable_sort(moves.begin(), moves.end(), [&](const Move& a, const Move& b) {
        return capture_value(state, a) > capture_value(state, b);
    });

    int alpha = M_MAX;
    constexpr int beta = P_MAX;
    int best_score = M_MAX;
    Move best_move = moves.front();
    bool completed_any_move = false;

    for (const Move& move : moves) {
        if (ctx.stop_requested()) break;

        State* child = state->next_state(move);
        bool same_player = child->same_player_as_parent();
        int raw = same_player
            ? alpha_beta(child, depth - 1, 1, ctx, alpha, beta)
            : alpha_beta(child, depth - 1, 1, ctx, -beta, -alpha);
        int score = same_player ? raw : -raw;
        delete child;

        if (ctx.stop_requested()) break;
        completed_any_move = true;
        if (score > best_score) {
            best_score = score;
            best_move = move;
        }
        alpha = std::max(alpha, best_score);
    }

    result.best_move = best_move;
    if (!ctx.stop && !ctx.timed_out && completed_any_move) {
        result.score = best_score;
        result.depth = depth;
    }
    result.nodes = ctx.nodes;
    result.seldepth = ctx.seldepth;
    return result;
}

ParamMap AlphaBeta::default_params() { return {}; }
std::vector<ParamDef> AlphaBeta::param_defs() { return {}; }
