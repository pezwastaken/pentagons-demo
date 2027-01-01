#include "cfg.hh"
#include <functional>
#include <set>
#include <format>
#include <unordered_set>

struct ConstructionResult {
    CfgNodeId root;
    CfgNodeId out;
};

static u32 id_tracker = 0U;

// this is used to build the backward cfg
static CfgNodeId previous_node {};

ConstructionResult inner_get_cfg(CFG& cfg, const std::vector<StmtId>& stmt_list, ParsedProgram& program);

ConstructionResult inner_get_cfg(CFG& cfg, ParsedProgram& program);

CFGExprId ast_expr_to_cfg(CFG& cfg, const Expr& e) {

    CFGExpr cfg_e {};
    cfg_e.type = e.type;
    cfg_e.kind = ast_expr_kind_to_cfg(e.kind);
    cfg_e.un_op = e.un_op;
    cfg_e.bin_op = e.bin_op;

    cfg_e.identifier = std::string(e.get_lexeme());

    if (e.left.valid()) {
        auto left_id = ast_expr_to_cfg(cfg, cfg[e.left]);
        cfg_e.left = left_id;
    }
    if (e.right.valid()) {
        auto right_id = ast_expr_to_cfg(cfg, cfg[e.right]);
        cfg_e.right = right_id;
    }

    if (e.kind == LITERAL_EXPR) {
        cfg_e.value = e.token.literal;
    }

    return cfg.add(cfg_e);
}

inline ConstructionResult make_assign_node(CFG& cfg, const Stmt& s) {
    Node node {};

    node.stmt.kind = CFG_ASSIGNMENT;
    node.stmt.lhs = ast_expr_to_cfg(cfg, cfg[s.as.assign.target]);
    node.stmt.rhs = ast_expr_to_cfg(cfg, cfg[s.as.assign.expr]);
    node.id = id_tracker;
    node.pp = SyntheticPP {id_tracker++};
    node.parents = Parents {previous_node, {}};

    CfgNodeId id = cfg.add(node);
    ConstructionResult r = ConstructionResult {id, id};
    return r;
}

inline ConstructionResult make_decl_node(CFG& cfg, const Stmt& s) {

    Node node {};
    node.stmt.kind = CFG_DECLARATION;
    node.stmt.name = s.as.decl.name;
    node.stmt.rhs = ast_expr_to_cfg(cfg, cfg[s.as.decl.expr]);
    node.id = id_tracker;
    node.pp = SyntheticPP {id_tracker++};
    node.parents = Parents {previous_node, {}};

    CfgNodeId id = cfg.add(node);

    assert(!node.stmt.lhs.valid());
    assert(node.stmt.rhs.valid());
    ConstructionResult r = ConstructionResult {id, id};
    return r;
}

inline ConstructionResult make_expr_node(CFG& cfg, const Stmt& s) {
    Node node {};
    node.stmt.kind = CFG_EXPR;
    assert(s.as.expr.expr.valid());

    node.stmt.expr = ast_expr_to_cfg(cfg, cfg[s.as.expr.expr]);
    node.id = id_tracker;
    node.pp = SyntheticPP {id_tracker++};
    node.parents = Parents {previous_node, {}};

    CfgNodeId id = cfg.add(node);
    ConstructionResult r = ConstructionResult {id, id};
    return r;
}

inline ConstructionResult make_assert_node(CFG& cfg, const Stmt& s) {
    Node node {};
    node.stmt.kind = CFG_ASSERT;

    assert(s.as.expr.expr.valid());

    node.stmt.expr = ast_expr_to_cfg(cfg, cfg[s.as.expr.expr]);
    node.id = id_tracker;
    node.pp = SyntheticPP {id_tracker++};
    node.parents = Parents {previous_node, {}};

    CfgNodeId id = cfg.add(node);
    ConstructionResult r = ConstructionResult {id, id};
    return r;
}

inline ConstructionResult make_ret_node(CFG& cfg, const Stmt& s) {
    Node node {};
    node.stmt.kind = CFG_RETURN;
    assert(s.as.ret_stmt.expr.valid());

    node.stmt.expr = ast_expr_to_cfg(cfg, cfg[s.as.ret_stmt.expr]);
    node.id = id_tracker;
    node.pp = SyntheticPP {id_tracker++};
    node.parents = Parents {previous_node, {}};

    CfgNodeId id = cfg.add(node);
    ConstructionResult r = ConstructionResult {id, id};
    cfg.exit_points.push_back(id);
    return r;
}

inline ConstructionResult make_nop(CFG& cfg) {
    Node node {};
    node.stmt.kind = CFG_NOP;
    node.id = id_tracker;
    node.pp = SyntheticPP {id_tracker++};
    node.parents = Parents {previous_node, {}};

    CfgNodeId id = cfg.add(node);
    assert(id.valid());
    ConstructionResult r = ConstructionResult {id, id};
    return r;
}

inline ConstructionResult make_block_node(CFG& cfg, ParsedProgram& program, const Block& b) {
    return inner_get_cfg(cfg, b.inner_stmts, program);
}

Expr expr_negate(const Expr& e) {
    assert(e.kind == BINARY_EXPR); // TODO: could be unary too but whatever

    Expr negated {};
    negated.kind = BINARY_EXPR;
    negated.token = e.token;
    negated.type = StaticType::make_no_compound(INT);
    negated.left = e.left;
    negated.right = e.right;

    switch (e.bin_op) {
    case OP_BINARY_EQ:
        negated.bin_op = OP_BINARY_NE; break;
    case OP_BINARY_NE:
        negated.bin_op = OP_BINARY_EQ; break;
    case OP_BINARY_LT:
        negated.bin_op = OP_BINARY_GE; break;
    case OP_BINARY_LE:
        negated.bin_op = OP_BINARY_GT; break;
    case OP_BINARY_GT:
        negated.bin_op = OP_BINARY_LE; break;
    case OP_BINARY_GE:
        negated.bin_op = OP_BINARY_LT; break;
    default:
        TODO;
    }

    return negated;
}

inline void annotate_trace_partition_hint(CFG& cfg, CfgNodeId id, const Node& cfg_node) {
    PartitionHint hint {.pp = cfg_node.pp};
    cfg.partition_hints[id] = hint;
}

inline ConstructionResult make_if(CFG& cfg, ParsedProgram& program, const Stmt& s) {

    assert(s.kind == IF_STMT);

    Ast& ast = program.ast;

    Node node {};
    node.stmt.kind = CFG_EXPR_GUARD;
    node.stmt.expr = ast_expr_to_cfg(cfg, cfg[s.as.if_stmt.guard]);
    node.stmt.lhs = ast_expr_to_cfg(cfg, cfg[s.as.if_stmt.guard]);
    Expr negated = expr_negate(ast[s.as.if_stmt.guard]);
    node.stmt.rhs = ast_expr_to_cfg(cfg, cfg[ast.add(negated)]);
    node.id = id_tracker;
    node.pp = SyntheticPP {id_tracker++};
    node.parents = {previous_node, {}};

    assert(s.as.if_stmt.then_branch.valid());

    CfgNodeId id = cfg.add(node);
    previous_node = id;

    ConstructionResult then_branch_res =
        make_block_node(cfg, program, ast[s.as.if_stmt.then_branch]);

    CfgNodeId last_then_id = then_branch_res.out;

    ConstructionResult else_branch_res;
    CfgNodeId last_else_id;

    bool has_else = s.as.if_stmt.else_branch.valid();

    if (has_else) {

        else_branch_res =
            make_block_node(cfg, program, ast[s.as.if_stmt.else_branch]);
        assert (else_branch_res.out.valid());
        last_else_id = else_branch_res.out;

        cfg.nodes[id.id].false_edge = else_branch_res.root;
    }

    CfgNodeId join = make_nop(cfg).root;
    // set the end point of control flow structure to the join node
    cfg.nodes[id.id].control_flow_data.exit_node = join;
    cfg.nodes[join.id].control_flow_data.entry_node = id;

    cfg.nodes[join.id].parents.p_l = last_then_id;
    if (has_else) {
        cfg.nodes[else_branch_res.out.id].true_edge = join;
        cfg.nodes[join.id].parents.p_r = last_else_id;

        assert (cfg.nodes[join.id].parents.p_l.valid());
        assert (cfg.nodes[join.id].parents.p_r.valid());
    }
    else {
        cfg.nodes[id.id].false_edge = join;
        assert (cfg.nodes[join.id].parents.p_l.valid());
    }

    cfg.nodes[id.id].true_edge = then_branch_res.root;
    cfg.nodes[then_branch_res.out.id].true_edge = join;

    annotate_trace_partition_hint(cfg, id, cfg.nodes[id.id]);

    ConstructionResult r = ConstructionResult {id, join};
    return r;
}

inline ConstructionResult make_while(CFG& cfg, ParsedProgram& program, const Stmt& s) {

    assert(s.kind == WHILE_STMT);

    Ast& ast = program.ast;

    Node node {};
    node.stmt.kind = CFG_EXPR_GUARD;
    node.stmt.expr = ast_expr_to_cfg(cfg, cfg[s.as.while_stmt.guard]);
    node.stmt.lhs = ast_expr_to_cfg(cfg, cfg[s.as.while_stmt.guard]);
    Expr negated = expr_negate(ast[s.as.while_stmt.guard]);
    node.stmt.rhs = ast_expr_to_cfg(cfg, cfg[ast.add(negated)]);
    node.id = id_tracker;
    node.pp = SyntheticPP {id_tracker++};
    node.parents = {previous_node, {}};

    CfgNodeId id = cfg.add(node);
    previous_node = id;

    assert(s.as.while_stmt.then_branch.valid());

    ConstructionResult then_branch_res =
        make_block_node(cfg,program, ast[s.as.while_stmt.then_branch]);

    CfgNodeId exit = make_nop(cfg).root;
    // set the end point of control flow structure to the join node
    cfg.nodes[id.id].control_flow_data.exit_node = exit;
    cfg.nodes[exit.id].control_flow_data.entry_node = id;

    cfg.nodes[id.id].true_edge = then_branch_res.root;
    cfg.nodes[id.id].false_edge = exit;

    cfg.nodes[then_branch_res.out.id].true_edge = id;
    cfg.nodes[id.id].parents.p_r = then_branch_res.out;

    assert (cfg.nodes[id.id].parents.p_l.valid());
    assert (cfg.nodes[id.id].parents.p_r.valid());

    ConstructionResult r = ConstructionResult {id, exit};
    return r;
}

ConstructionResult inner_get_cfg(CFG& cfg, const std::vector<StmtId>& stmt_list, ParsedProgram& program) {

    CfgNodeId root = make_nop(cfg).root;
    CfgNodeId prev = root;

    ConstructionResult r;

    for (StmtId s_id : stmt_list) {

        assert(s_id.valid());

        const auto& s = program.ast[s_id];

        switch (s.kind) {

        case ASSIGN_STMT: r = make_assign_node(cfg,s); break;
        case EXPR_STMT: r = make_expr_node(cfg, s); break;
        case ASSERT_STMT: r = make_assert_node(cfg, s); break;
        case DECL_STMT: r = make_decl_node(cfg, s); break;
        case RET_STMT: r = make_ret_node(cfg, s); break;
        case IF_STMT: r = make_if(cfg, program, s); break;
        case WHILE_STMT: r = make_while(cfg, program, s); break;
        case BLOCK_STMT:
            r = make_block_node(cfg, program, program.ast[s.as.block_stmt.block]);
            break;
        default:
            UNREACHABLE;
        }

        cfg.nodes[prev.id].true_edge = r.root;
        prev = r.out;

        // global used to assign parent fields
        previous_node = r.out;
    }

    assert (cfg[root].stmt.kind == CFG_NOP);
    assert (root.valid());
    assert (prev.valid());

    if (cfg[root].true_edge.valid()) {
        assert (cfg[root].true_edge.valid());
        return ConstructionResult {.root = cfg[root].true_edge, .out = prev};
    }

    return ConstructionResult {.root = root, .out = prev };

}

ConstructionResult inner_get_cfg(CFG& cfg, ParsedProgram& program) {
    return inner_get_cfg(cfg, program.inner, program);
}

CFG get_cfg(ParsedProgram& program) {

    CFG cfg {
        .nodes = {},
        .exprs = {},
        .partition_hints = {},
        .root = {},
        .exit_points = {},
        .parsed_program = program};

    CfgNodeId root = inner_get_cfg(cfg, program).root;
    cfg.root = root;
    return cfg;
}


std::string dump_expr(const CFG& cfg, CFGExprId expr_id) {

    const CFGExpr& expr = cfg[expr_id];

    switch (expr.kind) {
    case CFG_EXPR_LITERAL:
        return expr.identifier;
    case CFG_EXPR_VARIABLE: {
        std::string res = expr.identifier;
        return res;
    }
    case CFG_EXPR_FIELD_ACCESS: {
        assert (expr.left.valid());
        assert (expr.right.valid());
        return dump_expr(cfg, expr.left) + "." + dump_expr(cfg, expr.right);
    }
    case CFG_EXPR_UNARY: {
        return " ( " + expr.identifier + dump_expr(cfg, expr.left) + " ) ";
    }
    case CFG_EXPR_BINARY:
        if (expr.bin_op == OP_BINARY_ARRAY_ACCESS)
            return " ( " + dump_expr(cfg, expr.left) + " [ " + dump_expr(cfg, expr.right) + " ] ) ";
        else
            return " ( " + expr.identifier + " " + dump_expr(cfg, expr.left) + ", " + dump_expr(cfg, expr.right) + " ) ";
    case CFG_EXPR_INPUT:
        return " input (" + dump_expr(cfg, expr.left) + ", " + dump_expr(cfg, expr.right) + " ) ";
    case CFG_EXPR_NEW_ARRAY:
        return " new array [ " + dump_expr(cfg, expr.left) + " ] ";
    default:
        UNREACHABLE;
    }
}

static std::string dump_parents(const Node& n) {
#ifndef NDEBUG
    if (n.id > 1U)
        assert (n.parents.p_l.valid());
    else
        assert (!n.parents.p_l.valid() && !n.parents.p_r.valid());
#endif

    std::string res = "";
    res += "predecessors: "
        + ((n.parents.p_l.id != SIZE_MAX) ? std::to_string(n.parents.p_l.id) : "NONE")
        + ", " + (n.parents.p_r.valid() ? std::to_string(n.parents.p_r.id) : "");
    return res;
}

std::string cfg_dump_as_text(const CFG& cfg) {

    CfgNodeId entry = cfg.root;
    assert (entry.valid());

    std::set<CfgNodeId> seen;
    std::vector<CfgNodeId> todo {entry};

    std::string res = "";

    // TODO: if done recursively by entering in the true edges and stuff like that,
    // can even easily track the indentation and print it nicely

    while (!todo.empty()) {
        CfgNodeId n = todo.back();
        todo.pop_back();

        if (!n.valid() || !seen.insert(n).second) continue;

        res += "[ " + std::to_string(n.id) + " ]    ";

        switch (cfg[n].stmt.kind) {
        case CFG_DECLARATION:
            res += std::string(cfg[n].stmt.name.lexeme) + " = " + dump_expr(cfg, cfg[n].stmt.rhs);
            break;
        case CFG_ASSIGNMENT:
            res += dump_expr(cfg, cfg[n].stmt.lhs) + " = " + dump_expr(cfg, cfg[n].stmt.rhs) ;
            break;
        case CFG_EXPR:
            res += dump_expr(cfg, cfg[n].stmt.expr);
            break;
        case CFG_EXPR_GUARD:
            res += dump_expr(cfg, cfg[n].stmt.expr);
            break;
        case CFG_RETURN:
            res += "return " + dump_expr(cfg, cfg[n].stmt.expr);
            break;
        case CFG_ASSERT:
            res += "assert " + dump_expr(cfg, cfg[n].stmt.expr);
            break;
        case CFG_NOP:
            res += "NOP";
            break;
        }

        res += "\t\t" + dump_parents(cfg[n]);

        res += "\n";

        todo.push_back(cfg[n].true_edge);
        todo.push_back(cfg[n].false_edge);
    }

    return res;
}


std::string node_header(const CFG& cfg, CfgNodeId id) {

    assert (id.valid());
    const Node& n = cfg[id];

    std::string res = "";

    switch (n.stmt.kind) {
    case CFG_DECLARATION:
        res += std::string(n.stmt.name.lexeme) + " = " + dump_expr(cfg, n.stmt.rhs);
        break;
    case CFG_ASSIGNMENT:
        res += dump_expr(cfg, n.stmt.lhs) + " = " + dump_expr(cfg, n.stmt.rhs) ;
        break;
    case CFG_EXPR:
        res += dump_expr(cfg, n.stmt.expr);
        break;
    case CFG_EXPR_GUARD:
        res += dump_expr(cfg, n.stmt.expr);
        break;
    case CFG_RETURN:
        res += "return " + dump_expr(cfg, n.stmt.expr);
        break;
    case CFG_ASSERT:
        res += "assert " + dump_expr(cfg, n.stmt.expr);
        break;
    case CFG_NOP:
        res += "NOP";
        break;
    }

    return res;
}


template <DataflowAnalysis A>
std::string dump_cfg_as_dot(const CFG& cfg, NodeAnnotator annotate) {

    CfgNodeId entry = cfg.root;
    assert (entry.valid());

    std::set<CfgNodeId> seen;
    std::vector<CfgNodeId> todo {entry};

    std::string res = "";

    res += "digraph CFG {\n  node [shape=record, fontname=\"monospace\", fontsize=10, margin=\"0.4,0.08\"];\n";
    res += std::format("entry [shape=point];\n  entry -> n{};\n", entry.id);

    while (!todo.empty()) {
        CfgNodeId n_id = todo.back();
        todo.pop_back();

        const Node& n = cfg[n_id];

        if (!n_id.valid() || !seen.insert(n_id).second) continue;

        std::string header = std::format("[{}] {}", n_id.id, node_header(cfg, n_id));

        std::string body = annotate(n_id);

        std::string label = "\"{" + header + " | " + body + "}\"";

        std::string node_dump = std::format("  n{} [label={}];\n",
                n_id.id, label);

        res += node_dump;
        seen.insert(n_id);

        if (n.true_edge.valid()) {
            std::string edge_dump = std::format("  n{} -> n{};\n", n_id.id,
                    n.true_edge.id);
            res += edge_dump;
            todo.push_back(n.true_edge);
        }
        if (n.false_edge.valid()) {
            std::string edge_dump = std::format("  n{} -> n{};\n", n_id.id,
                    n.false_edge.id);
            res += edge_dump;
            todo.push_back(n.false_edge);
        }

    }

    res += "}\n";
    return res;
}


std::unordered_set<std::string> find_assigned_in_control_flow(const CFG& cfg, CfgNodeId id) {

    assert(id.valid());
    auto range = cfg.get_control_flow_range(id);
    std::unordered_set<std::string> vars {};

    for (const Node& node : range) {
        switch (node.stmt.kind) {
        case CFG_ASSIGNMENT: {
            assert(node.stmt.lhs.valid());
            std::string full_name = cfg_get_full_identifier(cfg, cfg[node.stmt.lhs]);
            vars.insert(full_name);
        }
        case CFG_DECLARATION:
        case CFG_EXPR:
        case CFG_EXPR_GUARD:
        case CFG_RETURN:
        case CFG_ASSERT:
        case CFG_NOP:
        default:
            break;
        }
    }

    return vars;
}

