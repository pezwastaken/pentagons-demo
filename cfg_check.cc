#include <set>

void visit_expr(const CFG& cfg, const Node& node, const Expr& expr, std::vector<Check>& pending_checks) {

    switch (expr.kind) {
        case UNARY_EXPR:
            visit_expr(cfg, node, cfg[expr.left], pending_checks);
            break;
        case BINARY_EXPR: {
            if (expr.bin_op == OP_BINARY_ARRAY_ACCESS) {
                Check check_this_arr_access {.cfg_node = node, .expr = expr};
                pending_checks.push_back(check_this_arr_access);
            }
            else {
                visit_expr(cfg, node, cfg[expr.left], pending_checks);
                visit_expr(cfg, node, cfg[expr.right], pending_checks);
            }
            break;
        }
        case FN_CALL:
            UNREACHABLE;
        case LITERAL_EXPR:
        case VARIABLE_EXPR:
        case INPUT_EXPR:
        case NEW_ARRAY_EXPR:
            break;
    }
}

std::vector<Check> find_array_access_checks(const CFG& cfg) {

    assert(cfg.parsed_program.ast);

    const Ast& ast = *cfg.parsed_program.ast;
    CfgNodeId entry = cfg.root;
    assert (entry.valid());

    std::set<CfgNodeId> seen;
    std::vector<CfgNodeId> todo {entry};

    std::vector<Check> res {};

    while (!todo.empty()) {
        CfgNodeId n = todo.back();
        todo.pop_back();

        if (!n.valid() || !seen.insert(n).second) continue;

        switch (cfg[n].stmt.kind) {
        case CFG_DECLARATION:
            visit_expr(cfg, cfg[n], cfg[cfg[n].stmt.rhs], res);
            break;
        case CFG_ASSIGNMENT:
            visit_expr(cfg, cfg[n], cfg[cfg[n].stmt.rhs], res);
            break;
        case CFG_EXPR:
            visit_expr(cfg, cfg[n], cfg[cfg[n].stmt.expr], res);
            break;
        case CFG_EXPR_GUARD:
            visit_expr(cfg, cfg[n], cfg[cfg[n].stmt.expr], res);
            break;
        case CFG_RETURN:
            visit_expr(cfg, cfg[n], cfg[cfg[n].stmt.expr], res);
            break;
        case CFG_ASSERT:
            break;
        case CFG_NOP:
            break;
        }

        todo.push_back(cfg[n].false_edge);
        todo.push_back(cfg[n].true_edge);
    }

    std::cout << "found: " << res.size() << " checks" << std::endl;
    return res;
}

