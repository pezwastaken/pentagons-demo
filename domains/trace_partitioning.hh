#pragma once

#include <cstdint>

struct TokenId {
    u32 id = UINT32_MAX;

    bool valid() const {
        return id < UINT32_MAX;
    }

    bool operator<(const TokenId& other) const {
        return id < other.id;
    }
};

struct TraceDirective {
    TokenId parent;
    SyntheticPP pp;
    bool then_branch;

    bool operator<(const TraceDirective& other) const {
        return std::tie(parent.id, pp.line, then_branch)
            < std::tie(other.parent.id, other.pp.line, other.then_branch);
    }

    bool operator==(const TraceDirective& other) const {
        return (parent.id == other.parent.id && pp.line == other.pp.line
                && then_branch == other.then_branch);
    }

    std::string to_string() const {
        return "l" + std::to_string(pp.line)
            + (then_branch ? "T" : "F") + " " + std::to_string(parent.id);
    }
};

static constexpr inline TraceDirective EMPTY_DIRECTIVE {
    .parent = TokenId {0U}, .pp = {0U}, .then_branch = false};


struct TokenTable {

    std::vector<TraceDirective> directives;
    std::map<TraceDirective, TokenId> cache;

    TokenId push_directive(const TraceDirective& td) {
        if (cache.contains(td)) {
            return cache[td];
        }

        assert(directives.size() < UINT32_MAX);
        directives.push_back(td);
        TokenId id {.id = (u32) directives.size() - 1};
        cache[td] = id;
        assert (cache.size() == directives.size());
        return id;
    }

    bool contains(const TraceDirective& td) {
        return cache.contains(td);
    }

    TokenId get_token(const TraceDirective& td) const {
        if (cache.contains(td)) {
            return cache.at(td);
        }
#ifndef NDEBUG
        for (const auto& tmp : directives) {
            assert(!(tmp == td));
        }
#endif
        return TokenId {};
    }

    bool contains_token_id(TokenId id) const {
        return id.id < directives.size();
    }

    const TraceDirective& get_directive(TokenId id) const {
        assert (id.id < directives.size());
        return directives[id.id];
    }

    static TokenTable build() {
        TokenTable tt {};
        TraceDirective root {.parent = TokenId {0U},
            .pp = SyntheticPP {.line = 0U}, .then_branch = false};

        tt.directives.push_back(root);
        tt.cache[root] = TokenId {.id = 0U};
        assert (tt.cache.size() == tt.directives.size());
        return tt;
    }


    std::string to_string() const {
        std::string res = "";
        res += "[";

        for (u32 i = 0; i < directives.size(); ++i) {
            const auto& td = directives[i];
            res += td.to_string() + ", ";
        }
        res += "]\n";
        return res;
    }

};


/*
 * abstract domain, contains the value domain.
 */

template <StateDomain D>
struct TracePartitioning {

    using InnerState = typename D::State;

    static inline TokenTable tokens {};

    struct State {
        std::map<TokenId, InnerState> states; // maps leaf IDs to abstract states
        AbstractElementKind kind = BOT;

        const InnerState& get_state_at_leaf(TokenId id) const {
            if (id.id != UINT32_MAX) {
                return states[id];
            }
            return BOT_STATE;
        }

        static inline InnerState BOT_STATE = D::bot_state();
    };

    static void init_token_table() {
        tokens.directives.clear();
        tokens.cache.clear();
        tokens.push_directive(EMPTY_DIRECTIVE);
    }

    static State partition(const State& entry, PartitionHint hint, bool is_then_branch) {

        if (entry.kind == BOT)
            return bot_state();
        if (entry.kind == TOP)
            return top_state();

        State res {};
        res.kind = SOME;

        for (const auto& [token_id, state] : entry.states) {

            TraceDirective directive {.parent = token_id,
                .pp = hint.pp,
                .then_branch = is_then_branch};
            TokenId id = tokens.push_directive(directive);

            res.states[id] = state;

            // TraceDirective else_directive {.parent = token_id,
            //     .pp = hint.pp,
            //     .then_branch = false};
            // TokenId else_id = tokens.push_directive(else_directive);
            //
            // res.states[else_id] = state;
        }
        return res;
    }

    static void merge() {

    }


    static State initial_state() {

        State s {};
        // root (with id 0) needs to be assigned an initial state
        InnerState init_state = D::initial_state();
        s.states[TokenId {.id = 0U}] = init_state;
        s.kind = SOME;
        return s;
    }


    static State top_state() {
        State s {};
        s.kind = TOP;
        return s;
    }

    static State bot_state() {
        State s {};
        s.kind = BOT;
        return s;
    }

    static State assign(const CFG& cfg, const State& entry, const std::string& name, const CFGExpr& e) {

        if (entry.kind == BOT)
            return bot_state();
        if (entry.kind == TOP)
            return top_state();

        State res {};
        res.kind = SOME;

        // find leaves
        for (const auto& [token_id, inner_state] : entry.states) {

            assert(token_id.valid());

            InnerState out = D::assign(cfg, inner_state, name, e);
            res.states[token_id] = out;
        }

        assert (!res.states.empty());

        return res;
    }

    static State assume(const CFG& cfg, const State& entry,const CFGExpr& e) {

        if (entry.kind == BOT)
            return bot_state();
        if (entry.kind == TOP)
            return top_state();

        State res {};
        res.kind = SOME;

        u32 bottom_states = 0U;

        // find leaves
        for (const auto& [token_id, inner_state] : entry.states) {

            assert(token_id.valid());

            InnerState out = D::assume(cfg, inner_state, e);
            if (D::is_bottom(out)) {
                ++bottom_states;
            }
            else {
                res.states[token_id] = out;
            }
        }

        // throw trace partitioning state to BOT if the inner ones all went to BOT
        if (bottom_states == entry.states.size()) {
            res.kind = BOT;
            res.states.clear();
        }
        else {
            assert (!res.states.empty());
        }

        return res;
    }

    static Satisfiability satisfies(const CFG& cfg, const State& entry,const CFGExpr& e) {

        if (entry.kind == BOT)
            return Satisfiability::SAT_BOT;
        if (entry.kind == TOP)
            return Satisfiability::SAT_UNKNOWN;

        Satisfiability res = Satisfiability::SAT_BOT;

        for (const auto& [token_id, inner_state] : entry.states) {

            assert(token_id.valid());

            Satisfiability tmp = D::satisfies(cfg, inner_state, e);
            res = sat_join(res, tmp);
        }

        return res;
    }

    static std::string dump_state(const State& s) {
        if (is_bottom(s)) {
            return "[ BOT ]";
        }
        if (is_top(s)) {
            return "[ TOP ]";
        }

        assert (tokens.directives.size() > 0);
        assert (s.kind == SOME);
        assert (s.states.size() > 0);

        std::string res = "\n";

        res += tokens.to_string();

        for (const auto& [token_id, inner_state] : s.states) {
            assert(token_id.valid());
            assert(token_id.id < tokens.directives.size());

            const TraceDirective& directive = tokens.get_directive(token_id);

            res += directive.to_string() + " : ";
            res += D::dump_state(inner_state);
            res += "\n----------\n";
        }

        return res + "======\n\n";
    }

    static bool is_bottom(const State& s) {
        return s.kind == BOT;
    }

    static bool is_top(const State& s) {
        return s.kind == TOP;
    }

    static State join(const State& s1, const State& s2) {

        if (s1.kind == BOT)
            return s2;
        if (s2.kind == BOT)
            return s1;

        if (s1.kind == TOP || s2.kind == TOP)
            return top_state();

        State res {};
        res.kind = SOME;

        for (const auto& [token_id1, inner_state1] : s1.states) {

            const InnerState* lub_with = &State::BOT_STATE;
            if (s2.states.contains(token_id1)) {
                lub_with = &s2.states.at(token_id1);
            }
            InnerState out = D::join(inner_state1, *lub_with);

            res.states[token_id1] = out;
        }

        for (const auto& [token_id2, inner_state2] : s2.states) {

            const InnerState* lub_with = &State::BOT_STATE;
            if (s1.states.contains(token_id2)) {
                lub_with = &s1.states.at(token_id2);
            }
            InnerState out = D::join(inner_state2, *lub_with);

            res.states[token_id2] = out;
        }

// #ifndef NDEBUG
//         for (const auto& [_, state] : res.states) {
//             assert (!D::is_bottom(state));
//         }
// #endif

        assert (!res.states.empty());
        return res;
    }

    static bool leq(const State& s1, const State& s2) {

        if (s1.kind == BOT)
            return true;
        if (s2.kind == BOT)
            return false;

        if (s1.kind == TOP && s2.kind == TOP)
            return true;
        if (s1.kind == TOP)
            return false;
        if (s2.kind == TOP)
            return true;

        for (const auto& [token_id1, inner_state1] : s1.states) {
            if (!s2.states.contains(token_id1)) {
                return false;
            }
            const InnerState& inner_state2 = s2.states.at(token_id1);

            if (!D::leq(inner_state1, inner_state2)) {
                return false;
            }
        }

        return true;
    }

    static State widening(const State& prev, const State& current) {
        (void) prev;
        (void) current;
        return top_state();
    }

    static bool is_reachable(const State& s) {
        return !is_bottom(s);
    }

};


static_assert(StateDomain<TracePartitioning<Pentagons>>);

template <class T>
inline constexpr bool is_trace_partitioning = false;

template <class Inner>
inline constexpr bool is_trace_partitioning<TracePartitioning<Inner>> = true;



