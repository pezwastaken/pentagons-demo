#pragma once

#include <cmath>
#include <set>

struct SubDomain {

    struct Sub {
        std::set<std::string> ub;
    };

    struct State {
        std::map<std::string, Sub> env;
        AbstractElementKind kind = BOT;
    };


    static State assign(const CFG& cfg, const State& s, const std::string& name, const Expr& e) {

        switch (e.kind) {
            case LITERAL_EXPR:
                return forget(s, name);
            case VARIABLE_EXPR: {

                std::string other = cfg_get_full_identifier(cfg, e);

                // if name != e:
                if (other != name) {
                    State res = {.env = s.env, .kind = SOME};
                    forget(res, name);

                    if (res.env.contains(other) && !res.env[other].ub.empty()) {
                        res.env[name] = res.env[other];
                    }

                    // every z that has y in its ub, now also has x
                    for (auto& entry : res.env) {
                        if (entry.second.ub.contains(other)) {
                            entry.second.ub.insert(name);
                        }
                    }
                    return res;
                }
                return s;
            }
            case UNARY_EXPR:
                return forget(s, name);
            case BINARY_EXPR:
                return inner_assign_with_binary(cfg, s, name, e);
            case FN_CALL:
            case INPUT_EXPR:
            default: return forget(s, name);
        }
    }

    static State initial_state() {
        return State {.env = {}, .kind = SOME};
    }

    static State top_state() {
        return State {.env = {}, .kind = TOP};
    }

    static State bot_state() {
        return State {.env = {}, .kind = BOT};
    }

    static std::string dump_state(const State& s) {

        if (s.kind == BOT)
            return "[ BOT ]";
        if (s.kind == TOP)
            return "[ TOP ]";

        std::string res = "[\n";
        for (const auto& x : s.env) {

            res += "\t " + std::string(x.first) + " = [\n";
            for (const auto& ub : x.second.ub) {
                res += "\t\t" + std::string(ub) + ", ";
            }
            res += "\t],\n";
        }
        res += "]\n";
        return res;
    }

    static bool is_bottom(const State& s) {
        if (s.kind == BOT) assert(s.env.empty());
        return s.kind == BOT;
    }

    static bool is_top(const State& s) {
        if (s.kind == TOP) assert(s.env.empty());
        return s.kind == TOP;
    }

    static State join(const State& s1, const State& s2) {

        if (s1.kind == BOT) return s2;
        if (s2.kind == BOT) return s1;

        if (s1.kind == TOP || s2.kind == TOP) return top_state();

        State res {.env = {}, .kind = SOME};

        for (const auto& [var, s1_var_subs] : s1.env) {

            if (!s2.env.contains(var)) {
                continue;
            }
            else {
                const Sub& s2_var_subs = s2.env.at(var);
                Sub joined = sub_intersect(s1_var_subs, s2_var_subs);

                if (!joined.ub.empty()) {
                    res.env[var] = joined;
                }
            }
        }
        return res;
    }

    static bool leq(const State& s1, const State& s2) {

        if (s1.kind == BOT) return true;
        if (s2.kind == BOT) return false;

        for (const auto& [var, s2_subs] : s2.env) {

            if (!s1.env.contains(var)) {
                return false;
            }
            else {
                if (!sub_leq(s1.env.at(var), s2_subs))
                    return false;
            }
        }
        return true;
    }

    static bool is_reachable(const State& s) {
        return s.kind != BOT;
    }

    static State assume(const CFG& cfg, const State& s, const Expr& e) {

        if (e.kind != BINARY_EXPR)
            return s;

        if (e.bin_op == OP_BINARY_LT) {

            bool are_vars = (cfg[e.left].kind == VARIABLE_EXPR)
                && (cfg[e.right].kind == VARIABLE_EXPR);

            if (!are_vars) {
                std::cout << "< between exprs that are not both variables" << std::endl;
                return s;
            }

            // `x < y`

            std::string bin_left_var  = cfg_get_full_identifier(cfg, cfg[e.left]);
            std::string bin_right_var = cfg_get_full_identifier(cfg, cfg[e.right]);

            State res = s;

            // not tracking x < y, add it to the environment
            if (!res.env.contains(bin_left_var)) {
                Sub x_upperbounds {.ub = {bin_right_var}};
                res.env.insert(std::make_pair(bin_left_var, x_upperbounds));
            }

            for (auto& entry : res.env) {
                if (entry.second.ub.contains(bin_left_var)) {
                    entry.second.ub.insert(bin_right_var);

                    // add all the ub of y to x
                    if (s.env.contains(bin_right_var)) {
                        for (const auto& upper_bound_of_y : s.env.at(bin_right_var).ub) {
                            entry.second.ub.insert(upper_bound_of_y);
                        }
                    }
                }
            }
            return res;
        }

        return s;
    }

    static Satisfiability satisfies(const CFG& cfg, const State& s, const Expr& e) {
        if (e.kind != BINARY_EXPR) {
            return SAT_UNKNOWN;
        }

        if (!(cfg[e.left].kind == VARIABLE_EXPR)
                || !(cfg[e.right].kind == VARIABLE_EXPR)) {
            return SAT_UNKNOWN;
        }

        auto x = cfg_get_full_identifier(cfg, cfg[e.left]);
        auto y = cfg_get_full_identifier(cfg, cfg[e.right]);

        assert (x != "");
        assert (y != "");

        switch (e.bin_op) {

        case OP_BINARY_LT: {
            return sub_satisfies_lt(s, x, y);
        }
        case OP_BINARY_GT: {
            return sat_negate(sub_satisfies_lt(s, x, y));
        }
        case OP_BINARY_EQ: {
            if (s.env.contains(x)) {
                if (s.env.at(x).ub.contains(y))
                    return SAT_UNSAT;
            }
            if (s.env.contains(y)) {
                if (s.env.at(y).ub.contains(x))
                    return SAT_UNSAT;
            }
            return SAT_UNKNOWN;
        }
        case OP_BINARY_NE: {
            if (s.env.contains(x)) {
                if (s.env.at(x).ub.contains(y))
                    return SAT_SAT;
            }
            if (s.env.contains(y)) {
                if (s.env.at(y).ub.contains(x))
                    return SAT_SAT;
            }
            return SAT_UNKNOWN;
        }
        case OP_BINARY_GE:
            return SAT_UNKNOWN;
        case OP_BINARY_LE:
            return SAT_UNKNOWN;
        case OP_BINARY_SYNTHETIC_WITHIN_BOUNDS: {
            x = x + ".length";
            return sub_satisfies_lt(s, y, x);
        }
        default:
            return SAT_UNKNOWN;
        }
    }

    static Satisfiability run_check(const CFG& cfg, const State& s, const Check& check) {

        const Expr& e = check.expr;
        assert(e.kind == BINARY_EXPR && e.bin_op == OP_BINARY_ARRAY_ACCESS);
        std::string arr_length_id = std::string(cfg[e.left].get_lexeme()) + ".length";

        assert(s.env.contains(arr_length_id));

        // V arr_length = access_identifier(s, arr_length_id);
        // V index = eval(cfg, s, cfg[e.right]);
        // return satisfies(OP_BINARY_LT, index, arr_length);
    }

    static State widening(const State& prev, const State& current) {
        return join(prev, current);
    }

private:

    static State inner_assign_with_binary(const CFG& cfg, const State& s, const std::string& name, const Expr& e) {

        const Expr& bin_left_expr = cfg[e.left];
        const Expr& bin_right_expr = cfg[e.right];

        // treat cases like `name = x + c`. Assignment with binary on the right

        State res = s;

        if (bin_left_expr.kind != VARIABLE_EXPR) {
            return forget(s, name);
        }
        if (e.right.valid() && bin_right_expr.kind != LITERAL_EXPR) {
            return forget(s, name);
        }
        if (e.bin_op != OP_BINARY_ADD) {
            return forget(s, name);
        }

        std::string bin_var = cfg_get_full_identifier(cfg, bin_left_expr);
        assert(bin_var != "");

        bool is_same_var = name == bin_var;
        isize constant_value = bin_right_expr.token.literal.value.int_value;

        if (is_same_var && constant_value > 0) {
            res.env.erase(name);
            return res;
        }

        if (is_same_var && constant_value < 0) {
            for (auto& entry : res.env) {
                if (entry.second.ub.contains(bin_var))
                    entry.second.ub.erase(bin_var);
            }
            return res;
        }

        // name = y + c. forget the upper bounds of name, add name to upperbounds of y and
        // of every variable whose upper bounds contain y
        if (!is_same_var && constant_value > 0) {
            res = forget(s, name);
            for (auto& entry : res.env) {
                if (entry.second.ub.contains(bin_var)) {
                    entry.second.ub.insert(name);
                }
            }
            return res;
        }

        // TODO: other cases like name = y - c

        return forget(s, name);
    }

    static State forget(const State& s, const std::string& name) {
        State res = s;
        res.env.erase(name);
        for (auto& entry : res.env) {
            entry.second.ub.erase(name);
        }
        return res;
    }

    static Sub sub_intersect(const Sub& s1, const Sub& s2) {

        Sub res {.ub = {}};
        for (const auto& var : s1.ub) {
            if (s2.ub.contains(var))
                res.ub.insert(var);
        }
        return res;
    }

    static bool sub_leq(const Sub& s1, const Sub& s2) {

        for (auto var : s2.ub) {
            if (!s1.ub.contains(var))
                return false;
        }
        return true;
    }

    static Satisfiability sub_satisfies_lt(const State& s, const std::string& x,
            const std::string& y) {

        if (s.env.contains(x)) {
            const auto& x_upper_bounds = s.env.at(x);
            if (x_upper_bounds.ub.contains(y)) {
                return SAT_SAT;
            }
            else {
                // didn't find x < y, but there could be y < x
                const auto& y_upper_bounds = s.env.at(y);
                if (y_upper_bounds.ub.contains(x))
                    return SAT_UNSAT;
                return SAT_UNKNOWN;
            }
        }
        return SAT_UNKNOWN;
    }

};

static_assert(StateDomain<SubDomain>);

