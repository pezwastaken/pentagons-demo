#pragma once

#include <cstdint>

struct PartitionHint {
    SyntheticPP pp;
};

struct MergeHint {
    SyntheticPP pp;
};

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
};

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

    static State partition(const State& entry, PartitionHint hint) {

        assert (entry.kind != BOT);
        assert (entry.kind != TOP);

        State res {};
        res.kind = SOME;

        for (const auto& [token_id, state] : entry.states) {

            TraceDirective then_directive {.parent = token_id,
                .pp = hint.pp,
                .then_branch = true};
            TokenId then_id = tokens.push_directive(then_directive);

            res.states[then_id] = state;

            TraceDirective else_directive {.parent = token_id,
                .pp = hint.pp,
                .then_branch = false};
            TokenId else_id = tokens.push_directive(else_directive);

            res.states[else_id] = state;
        }
        return res;
    }

    static void merge() {

    }


    static State initial_state() {
        State s {};
        // tokens = TokenTable::build();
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
        // assert (!(tokens.cache.empty()));
        // assert (tokens.cache.size() == tokens.directives.size());
        return res;
    }

    static State assume(const CFG& cfg, const State& entry,const CFGExpr& e) {

        if (entry.kind == BOT)
            return bot_state();
        if (entry.kind == TOP)
            return top_state();

        State res {};
        res.kind = SOME;

        // find leaves
        for (const auto& [token_id, inner_state] : entry.states) {

            assert(token_id.valid());

            InnerState out = D::assume(cfg, inner_state, e);
            res.states[token_id] = out;
        }

        assert (!res.states.empty());
        // assert (tokens.cache.size() == tokens.directives.size());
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
        assert (s.states.size() > 0);
        TokenId id {.id = 0U};
        return D::dump_state(s.states.at(id));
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

        assert (!res.states.empty());
        // assert (!(tokens.cache.empty()));
        // assert (tokens.cache.size() == tokens.directives.size());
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



