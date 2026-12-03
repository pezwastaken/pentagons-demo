#include <iostream>
#include <set>

Check build_array_access_check(CFG& cfg, CfgNodeId node_id, CFGExprId expr_id) {

    assert(expr_id.valid());
    assert(cfg[expr_id].kind == CFG_EXPR_BINARY);
    assert(cfg[expr_id].bin_op == OP_BINARY_ARRAY_ACCESS);

    CFGExpr length_field {};
    length_field.kind = CFG_EXPR_VARIABLE;
    length_field.type = StaticType::make_no_compound(INT);
    length_field.identifier = "length";
    auto length_field_id = cfg.add(length_field);

    assert(length_field_id.valid());
    assert(!length_field.left.valid());
    assert(!length_field.right.valid());

    CFGExpr access_length_field {};
    access_length_field.kind = CFG_EXPR_FIELD_ACCESS;
    access_length_field.type = StaticType::make_no_compound(INT);
    access_length_field.left = cfg[expr_id].left;
    access_length_field.right = length_field_id;
    auto access_length_field_id = cfg.add(access_length_field);

    assert(access_length_field_id.valid());
    assert(access_length_field.left.valid());
    assert(access_length_field.left.id == cfg[expr_id].left.id);
    assert(access_length_field.right.valid());
    assert(access_length_field.right.id == length_field_id.id);

    CFGExpr lt {};
    lt.kind = CFG_EXPR_BINARY;
    lt.bin_op = OP_BINARY_LT;
    lt.type = StaticType::make_no_compound(BOOL);
    lt.left = cfg[expr_id].right;
    lt.right = access_length_field_id;

    return Check {.cfg_node = node_id, .expr = lt};
}

void visit_expr(CFG& cfg, CfgNodeId node_id, CFGExprId expr_id, std::vector<Check>& pending_checks) {

    const CFGExpr expr = cfg[expr_id];

    switch (expr.kind) {
        case CFG_EXPR_UNARY:
            visit_expr(cfg, node_id, expr.left, pending_checks);
            break;
        case CFG_EXPR_BINARY: {
            if (expr.bin_op == OP_BINARY_ARRAY_ACCESS) {
                pending_checks.push_back(build_array_access_check(cfg, node_id, expr_id));
            }
            else {
                visit_expr(cfg, node_id, expr.left, pending_checks);
                visit_expr(cfg, node_id, expr.right, pending_checks);
            }
            break;
        }
        case CFG_EXPR_FN_CALL:
            UNREACHABLE;
        case CFG_EXPR_LITERAL:
        case CFG_EXPR_VARIABLE:
        case CFG_EXPR_INPUT:
        case CFG_EXPR_NEW_ARRAY:
        case CFG_EXPR_FIELD_ACCESS:
            break;
        }
}

std::vector<Check> find_array_access_checks(CFG& cfg) {

    assert(cfg.parsed_program.ast);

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
            visit_expr(cfg, n, cfg[n].stmt.rhs, res);
            break;
        case CFG_ASSIGNMENT:
            visit_expr(cfg, n, cfg[n].stmt.rhs, res);
            break;
        case CFG_EXPR:
            visit_expr(cfg, n, cfg[n].stmt.expr, res);
            break;
        case CFG_EXPR_GUARD:
            visit_expr(cfg, n, cfg[n].stmt.expr, res);
            break;
        case CFG_RETURN:
            visit_expr(cfg, n, cfg[n].stmt.expr, res);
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

