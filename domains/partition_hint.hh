#pragma once

#include <set>

struct PartitionHintAnalysis {

    struct State {
        // tracks the set of variables that are live thanks to if/while guards
        std::set<std::string> live_variables;
    };


    static std::set<std::string> gen_from_expr(const CFG& cfg, const CFGExpr& e) {

        std::set<std::string> live {};

        switch (e.kind) {
        case CFG_EXPR_VARIABLE: {
            std::string tmp = cfg_get_full_identifier(cfg, e);
            live.insert(tmp);
            break;
        }
        case CFG_EXPR_FIELD_ACCESS: {
            std::string tmp = cfg_get_full_identifier(cfg, e);
            live.insert(tmp);
            break;
        }
        case CFG_EXPR_UNARY: {
            live = gen_from_expr(cfg, cfg[e.left]);
            break;
        }
        case CFG_EXPR_BINARY: {
            live = gen_from_expr(cfg, cfg[e.left]);
            live.merge(gen_from_expr(cfg, cfg[e.right]));
            break;
        }
        case CFG_EXPR_INPUT: {
            live = gen_from_expr(cfg, cfg[e.left]);
            live.merge(gen_from_expr(cfg, cfg[e.right]));
            break;
        }
        case CFG_EXPR_LITERAL:
        case CFG_EXPR_NEW_ARRAY:
        case CFG_EXPR_FN_CALL:
        default:
            break;
        }
        return live;
    }

    static void kill(std::set<std::string>& s, const std::string& to_kill) {
        (void)s.erase(to_kill);
    }


    static State bottom() {
        State s {};
        return s;
    }

    static State transfer(const CFG& cfg, const Node& node, const State& s) {

        State t = s;

        switch (node.stmt.kind) {
        case CFG_DECLARATION: {
            std::string declaring = std::string(node.stmt.name.lexeme);
            kill(t.live_variables, declaring);
            break;
        }
        case CFG_ASSIGNMENT: {
            assert(node.stmt.lhs.valid());
            assert(node.stmt.rhs.valid());
            std::string assigning =
                cfg_get_full_identifier(cfg, cfg[node.stmt.lhs]);
            kill(t.live_variables, assigning);
            break;
        }
        case CFG_EXPR_GUARD: {
            assert(node.stmt.expr.valid());
            State gen = State {gen_from_expr(cfg, cfg[node.stmt.expr])};
            t = join(t, gen);
            break;
        }
        case CFG_RETURN:
        case CFG_ASSERT:
        case CFG_NOP:
        case CFG_EXPR:
        default:
            break;
        }

        return t;
    }

    static State join(const State& s1, const State& s2) {
        std::set<std::string> res {};
        for (const auto& x : s1.live_variables) {
            (void)res.insert(x);
        }
        for (const auto& x : s2.live_variables) {
            (void)res.insert(x);
        }
        return State {.live_variables = res};
    }

    static bool eq(const State& s1, const State& s2) {
        return s1.live_variables == s2.live_variables;
    }


    static std::string dump_state(const State& s) {
        std::string res = "[ ";
        for (const auto& x : s.live_variables) {
            res += x + ", ";
        }
        res += " ]";
        return res;
    }

};

static_assert(DataflowAnalysis<PartitionHintAnalysis>);

std::unordered_set<CfgNodeId> find_partition_points(const CFG& cfg,
        const DataflowResult<PartitionHintAnalysis>& result) {

    // TODO: loop through the result and find states that have live variables
    // and are exit nodes. Double check this, can be done in a simpler way probably
}


