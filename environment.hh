#pragma once

#include <climits>
#include <iostream>
#include <map>
#include <array>

enum AbstractElementKind {
    BOT,
    SOME,
    TOP,
};

inline bool abstract_element_kind_leq(AbstractElementKind a, AbstractElementKind b) {
    return a <= b;
}

enum Satisfiability {
    SAT_UNKNOWN,
    SAT_SAT,
    SAT_UNSAT,
    SAT_BOT,
};

[[gnu::pure]]
[[nodiscard]]
inline Satisfiability sat_negate(Satisfiability x) {
    if (x == SAT_BOT) return SAT_BOT;
    if (x == SAT_SAT) return SAT_UNSAT;
    if (x == SAT_UNSAT) return SAT_SAT;
    return SAT_UNKNOWN;
}

const char* sat_str(Satisfiability s) {
    switch (s) {
    case SAT_UNKNOWN:
        return "UNKNOWN";
    case SAT_SAT:
        return "SAT";
    case SAT_UNSAT:
        return "UNSAT";
    case SAT_BOT:
        return "BOTTOM";
    default:
        UNREACHABLE;
    }
}

template <class V>
concept ValueDomain = requires (V a, V b, isize n, const Expr& unary, const Expr& binary,
                                BinaryOperatorKind bin_op) {

    { V::bottom() } -> std::same_as<V>;
    { V::top() } -> std::same_as<V>;
    { V::constant(n) } -> std::same_as<V>;
    { V::unary(unary, a) } -> std::same_as<V>;
    { V::binary(binary, a, b) } -> std::same_as<V>;
    { V::input_with_bounds(a, b) } -> std::same_as<V>;
    { V::satisfies(binary, a, b) } -> std::same_as<Satisfiability>;
    { V::satisfies_op(bin_op, a, b) } -> std::same_as<Satisfiability>;
    { V::join(a, b) } -> std::same_as<V>;
    { V::meet(a, b) } -> std::same_as<V>;
    { V::widening(a, b) } -> std::same_as<V>;
    { V::dump_value(a) } -> std::same_as<std::string>;
    { V::is_bottom(a) } -> std::same_as<bool>;
    { V::is_top(a) } -> std::same_as<bool>;
    { V::leq(a, b) } -> std::same_as<bool>;
    { V::filter(bin_op, a, b) } -> std::same_as<V>;
};


template <class D>
concept StateDomain = requires(const CFG& cfg, D::State s, const std::string& x, const Expr& e,
        const Check& check) {

    { D::assign(cfg, s, x, e) } -> std::same_as<typename D::State>;
    { D::initial_state() } -> std::same_as<typename D::State>;
    { D::top_state() } -> std::same_as<typename D::State>;
    { D::bot_state() } -> std::same_as<typename D::State>;
    { D::dump_state(s) } -> std::same_as<std::string>;
    { D::is_bottom(s) } -> std::same_as<bool>;
    { D::is_top(s) } -> std::same_as<bool>;
    { D::join(s, s) } -> std::same_as<typename D::State>;
    { D::leq(s, s) } -> std::same_as<bool>;

    { D::is_reachable(s) } -> std::same_as<bool>;

    // { D::eval(s, e) } -> std::same_as<typename D::State>;
    // TODO: this should return a tuple <abstract value, abstract state> (function calls with side effects)

    { D::assume(cfg, s, e) } -> std::same_as<typename D::State>;
    { D::satisfies(cfg, s, e) } -> std::same_as<Satisfiability>;
    { D::widening(s, s) } -> std::same_as<typename D::State>;

    { D::run_check(cfg, s, check) } -> std::same_as<Satisfiability>;

};


// non relational domain interface

template <ValueDomain V>
struct NonRelational {

    struct State {
        AbstractElementKind kind = BOT;
        std::map<std::string, V> env;
        bool reachable = true;
    };

    static V eval(const CFG& cfg, const State& s, const Expr& e) {
        switch (e.kind) {
        case LITERAL_EXPR:
            return V::constant(e.token.literal.value.int_value);
        case VARIABLE_EXPR: {
            const std::string identifier = cfg_get_full_identifier(cfg, e);
            return access_identifier(s, identifier);
        }
        case UNARY_EXPR:
            return V::unary(e, eval(cfg, s, cfg[e.left]));
        case BINARY_EXPR: {
            V eval_left = eval(cfg, s, cfg[e.left]);
            V eval_right = eval(cfg, s, cfg[e.right]);

            // if (e.bin_op == OP_BINARY_ARRAY_ACCESS) {
            //
            //     std::string array_length_identifier = std::string(cfg[e.left].get_lexeme()) + ".length";
            //     V array_length = access_identifier(cfg, s, array_length_identifier);
            //
            //     Satisfiability is_within_bounds_lt = V::satisfies_op(OP_BINARY_LT, eval_right, array_length);
            //
            //     if (is_within_bounds_lt != Satisfiability::SAT_SAT) {
            //         event_que.push_back(DomainEvent {.message = "array access may be out of bounds", .sat = is_within_bounds_lt});
            //     }
            //
            // }

            return V::binary(e, eval_left, eval_right);
        }
        case INPUT_EXPR: {
            V eval_left = eval(cfg, s, cfg[e.left]);
            V eval_right = eval(cfg, s, cfg[e.right]);
            return V::input_with_bounds(eval_left, eval_right);
        }
        case NEW_ARRAY_EXPR: {
            V eval_length = eval(cfg, s, cfg[e.left]);
            return eval_length;
        }
        default:
            return V::top();
        }
    }

    static State assign(const CFG& cfg, const State& s, const std::string& name, const Expr& e) {

        if (e.type.type != INT) {
            return s;
        }

        V value = eval(cfg, s, e);

        State res = s;

        if (!V::is_bottom(value)) {
            res.kind = SOME;

            std::string to_access = name;

            if (e.type.compound == ARRAY_TYPE) {
                // value is the length of the array, initialize the `length` field
                // of the given name
                to_access = std::string(name) + ".length";
            }

            res.env[to_access] = value;
            return res;
        }
        else {
            return bot_state();
        }

    }

    static State widening(const State& prev, const State& current) {

        assert(abstract_element_kind_leq(prev.kind, current.kind));
        State out = current;

        for (const auto& [id, value] : prev.env) {

            assert(current.env.contains(id));
            V current_value = current.env.at(id);

            if (V::leq(value, current_value)) {
                V widened = V::widening(value, current_value);
                out.env[id] = widened;
            }
        }

#ifndef NDEBUG
        if (!out.env.empty()) {
            assert(out.kind == SOME);
        }
#endif
        return out;
    }

    static State set(const State& s, const std::string& name, V value) {
        State res = s;
        res.kind = SOME;
        res.env[name] = value;
        return res;
    }

    static State assume(const CFG& cfg, const State& s, const Expr& e) {

        if (e.kind != BINARY_EXPR)
            return bot_state();

        return inner_assume(cfg, s, e);
    }

    static Satisfiability satisfies(const CFG& cfg, const State& s, const Expr& e) {

        V left_value = eval(cfg, s, cfg[e.left]);
        V right_value = eval(cfg, s, cfg[e.right]);
        return V::satisfies(e,  left_value, right_value);
    }

    static Satisfiability run_check(const CFG& cfg, const State& s, const Check& check) {

        const Expr& e = check.expr;
        assert(e.kind == BINARY_EXPR && e.bin_op == OP_BINARY_ARRAY_ACCESS);
        std::string arr_length_id = std::string(cfg[e.left].get_lexeme()) + ".length";

        assert(s.env.contains(arr_length_id));

        V arr_length = access_identifier(s, arr_length_id);
        V index = eval(cfg, s, cfg[e.right]);
        return V::satisfies_op(OP_BINARY_LT, index, arr_length);
    }

    static State inner_assume(const CFG& cfg, const State& s, const Expr& e) {

        if (cfg[e.left].kind == VARIABLE_EXPR) {
            V left_value = eval(cfg, s, cfg[e.left]);
            V right_value = eval(cfg, s, cfg[e.right]);

            V filtered = V::filter(e.bin_op, left_value, right_value);
            if (V::is_bottom(filtered)) {
                return bot_state();
            }

            std::string var_name = std::string(cfg[e.left].token.lexeme);
            return set(s, var_name, filtered);
        }

        return s;
    }

    static State initial_state() {
        return State {.kind = SOME, .env = {}, .reachable = true};
    }

    static State top_state() {
        return State {.kind = TOP, .env = {}, .reachable = true};
    }

    static State bot_state() {
        return State {.kind = BOT, .env = {}, .reachable = false};
    }

    static std::string dump_state(const State& s) {

        if (s.kind == BOT)
            return "[ BOT ]";
        if (s.kind == TOP)
            return "[ TOP ]";

        std::string res = "[\n";
        for (const auto& x : s.env) {
            res += "\t" + std::string(x.first) + " = " + V::dump_value(x.second) + "\n";
        }
        res += "]\n";
        return res;
    }

    static bool is_bottom(const State& s) {
        return s.kind == BOT;
    }

    static bool is_top(const State& s) {
        return s.kind == TOP;
    }

    static State join(const State& s1, const State& s2) {

        if (s1.kind == TOP || s2.kind == TOP) {
            return top_state();
        }

        if (s1.kind == BOT)
            return s2;
        if (s2.kind == BOT)
            return s1;

        State res = s1;
        for (const auto& [name, v2] : s2.env) {

            auto it_value = s1.env.find(name);
            if (it_value != s1.env.end()) {

                V value = V::join(v2, it_value->second);
                res.env[name] = value;
            }
            else {
                res.env[name] = v2;
            }
        }
        return res;
    }

    static bool leq(const State& s1, const State& s2) {

        if (s2.kind == TOP)
            return true;

        if (s1.kind == TOP && s2.kind == TOP)
            return true;

        if (s2.kind == BOT)
            return s1.kind == BOT;

        for (const auto& [name, value] : s1.env) {
            auto it = s2.env.find(name);
            if (it == s2.env.end())
                return false;
            else {
                V value2 = it->second;
                if (!V::leq(value, value2))
                    return false;
            }
        }
        return true;
    }

    static bool is_reachable(const State& s) {
        return s.reachable;
    }

    static V access_identifier(const State& s, const std::string& identifier) {

        if (s.env.find(identifier) == s.env.end()) {
            std::cerr << "accessing non initialized variable `" << identifier << "`" << std::endl;
            return V::bottom();
        }
        State res = s;
        return res.env[identifier];
    }

};

