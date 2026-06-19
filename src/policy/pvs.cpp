#include <algorithm>
#include <cstdint>
#include <vector>

#include "state.hpp"
#include "pvs.hpp"

namespace {

constexpr int INF = P_MAX + 2000;
constexpr int MATE_THRESHOLD = P_MAX - 256;
constexpr int TT_SIZE = 1 << 20;
constexpr int TT_MASK = TT_SIZE - 1;
constexpr int MVV_LVA[7] = {0, 100, 500, 320, 330, 900, 20000};

enum TTFlag : uint8_t { TT_EXACT = 0, TT_LOWER = 1, TT_UPPER = 2 };

struct TTEntry {
    uint64_t hash = 0;
    int32_t score = 0;
    int16_t depth = -1;
    TTFlag flag = TT_EXACT;
    Move best_move = {};
};

TTEntry tt[TT_SIZE];

bool interrupted(SearchContext& ctx) {
    if (ctx.stop || ctx.timed_out) return true;
    return (ctx.nodes & 255U) == 0 && ctx.stop_requested();
}

int move_order_score(const State* state, const Move& move, const Move& tt_move) {
    if (move == tt_move) return 10000000;

    int me = state->player;
    int opponent = 1 - me;
    int victim = state->board.board[opponent][move.second.first][move.second.second];
    int attacker = state->board.board[me][move.first.first][move.first.second];
    if (victim) {
        return 1000000 + MVV_LVA[victim] * 10 - MVV_LVA[attacker];
    }
    if (attacker == 1 &&
        (move.second.first == 0 ||
         move.second.first + 1 == static_cast<size_t>(state->board_h()))) {
        return 900000;
    }
    return 0;
}

std::vector<Move> ordered_moves(State* state, const Move& tt_move) {
    std::vector<Move> moves = state->legal_actions;
    std::stable_sort(moves.begin(), moves.end(), [&](const Move& a, const Move& b) {
        return move_order_score(state, a, tt_move) > move_order_score(state, b, tt_move);
    });
    return moves;
}

bool is_quiescence_move(const State* state, const Move& move) {
    int opponent = 1 - state->player;
    if (state->board.board[opponent][move.second.first][move.second.second]) {
        return true;
    }

    int attacker = state->board.board[state->player][move.first.first][move.first.second];
    return attacker == 1 &&
        (move.second.first == 0 ||
         move.second.first + 1 == static_cast<size_t>(state->board_h()));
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
    if (qdepth >= 6) return stand_pat;

    std::vector<Move> tactical_moves;
    for (const Move& move : state->legal_actions) {
        if (is_quiescence_move(state, move)) tactical_moves.push_back(move);
    }
    std::stable_sort(tactical_moves.begin(), tactical_moves.end(), [&](const Move& a, const Move& b) {
        return move_order_score(state, a, {}) > move_order_score(state, b, {});
    });

    int best = stand_pat;
    for (const Move& move : tactical_moves) {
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

int pvs(State* state, int depth, int ply, SearchContext& ctx, int alpha, int beta) {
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

    uint64_t hash = state->hash();
    TTEntry& entry = tt[hash & TT_MASK];
    Move tt_move = {};
    if (entry.hash == hash) {
        tt_move = entry.best_move;
        if (entry.depth >= depth) {
            int score = entry.score;
            if (score > MATE_THRESHOLD) score -= ply;
            else if (score < -MATE_THRESHOLD) score += ply;
            if (entry.flag == TT_EXACT) return score;
            if (entry.flag == TT_LOWER && score >= beta) return score;
            if (entry.flag == TT_UPPER && score <= alpha) return score;
        }
    }

    std::vector<Move> moves = ordered_moves(state, tt_move);
    int original_alpha = alpha;
    int best_score = -INF;
    Move best_move = moves.front();
    bool first = true;

    for (const Move& move : moves) {
        State* child = state->next_state(move);
        bool same_player = child->same_player_as_parent();
        int raw;
        if (first) {
            raw = same_player
                ? pvs(child, depth - 1, ply + 1, ctx, alpha, beta)
                : pvs(child, depth - 1, ply + 1, ctx, -beta, -alpha);
        } else {
            raw = same_player
                ? pvs(child, depth - 1, ply + 1, ctx, alpha, alpha + 1)
                : pvs(child, depth - 1, ply + 1, ctx, -alpha - 1, -alpha);
        }
        int score = same_player ? raw : -raw;

        if (!first && score > alpha && score < beta && !ctx.stop_requested()) {
            raw = same_player
                ? pvs(child, depth - 1, ply + 1, ctx, alpha, beta)
                : pvs(child, depth - 1, ply + 1, ctx, -beta, -alpha);
            score = same_player ? raw : -raw;
        }
        delete child;

        if (ctx.stop_requested()) return 0;
        first = false;
        if (score > best_score) {
            best_score = score;
            best_move = move;
        }
        alpha = std::max(alpha, best_score);
        if (alpha >= beta) break;
    }

    TTFlag flag = best_score <= original_alpha ? TT_UPPER
                : best_score >= beta ? TT_LOWER : TT_EXACT;
    int stored_score = best_score;
    if (stored_score > MATE_THRESHOLD) stored_score += ply;
    else if (stored_score < -MATE_THRESHOLD) stored_score -= ply;
    if (entry.hash != hash || depth >= entry.depth) {
        entry = {hash, stored_score, static_cast<int16_t>(depth), flag, best_move};
    }
    return best_score;
}

} // namespace

SearchResult PVS::search(State* state, int depth, GameHistory& history, SearchContext& ctx) {
    (void)history;
    ctx.reset();
    SearchResult result;

    if (state->legal_actions.empty()) state->get_legal_actions();
    if (state->legal_actions.empty()) return result;
    uint64_t hash = state->hash();
    Move tt_move = tt[hash & TT_MASK].hash == hash
        ? tt[hash & TT_MASK].best_move : Move{};
    std::vector<Move> moves = ordered_moves(state, tt_move);

    int alpha = -INF;
    constexpr int beta = INF;
    int best_score = -INF;
    Move best_move = moves.front();
    bool first = true;

    for (const Move& move : moves) {
        if (ctx.stop_requested()) break;

        State* child = state->next_state(move);
        bool same_player = child->same_player_as_parent();
        int raw;
        if (first) {
            raw = same_player
                ? pvs(child, depth - 1, 1, ctx, alpha, beta)
                : pvs(child, depth - 1, 1, ctx, -beta, -alpha);
        } else {
            raw = same_player
                ? pvs(child, depth - 1, 1, ctx, alpha, alpha + 1)
                : pvs(child, depth - 1, 1, ctx, -alpha - 1, -alpha);
        }
        int score = same_player ? raw : -raw;

        if (!first && score > alpha && score < beta && !ctx.stop_requested()) {
            raw = same_player
                ? pvs(child, depth - 1, 1, ctx, alpha, beta)
                : pvs(child, depth - 1, 1, ctx, -beta, -alpha);
            score = same_player ? raw : -raw;
        }
        delete child;

        if (ctx.stop_requested()) break;
        first = false;
        if (score > best_score) {
            best_score = score;
            best_move = move;
        }
        alpha = std::max(alpha, best_score);
    }

    result.best_move = best_move;
    if (!ctx.stop && !ctx.timed_out && !first) {
        result.score = best_score;
        result.depth = depth;
        tt[hash & TT_MASK] = {
            hash, best_score, static_cast<int16_t>(depth), TT_EXACT, best_move
        };
    }
    result.nodes = ctx.nodes;
    result.seldepth = ctx.seldepth;
    return result;
}

ParamMap PVS::default_params() { return {}; }
std::vector<ParamDef> PVS::param_defs() { return {}; }
