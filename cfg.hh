#pragma once

#include <map>
#include <functional>
#include <unordered_set>

struct SyntheticPP {
    u32 line;
};


struct MergeHint {
    SyntheticPP pp;
};


struct CFGExprId {
    usize id = SIZE_MAX;

    bool valid() const {
        return id != SIZE_MAX;
    }

    bool operator<(const CFGExprId& other) const {
        return id < other.id;
    }
};

enum CFGExprKind {

    CFG_EXPR_LITERAL,
    CFG_EXPR_VARIABLE,
    CFG_EXPR_UNARY,
    CFG_EXPR_BINARY,
    CFG_EXPR_FN_CALL,
    CFG_EXPR_INPUT,
    CFG_EXPR_NEW_ARRAY,
    CFG_EXPR_FIELD_ACCESS,

};

inline CFGExprKind ast_expr_kind_to_cfg(ExprKind k) {
    switch (k) {
    case LITERAL_EXPR:
        return CFG_EXPR_LITERAL;
    case VARIABLE_EXPR:
        return CFG_EXPR_VARIABLE;
    case FIELD_ACCESS_EXPR:
        return CFG_EXPR_FIELD_ACCESS;
    case UNARY_EXPR:
        return CFG_EXPR_UNARY;
    case BINARY_EXPR:
        return CFG_EXPR_BINARY;
    case FN_CALL:
        return CFG_EXPR_FN_CALL;
    case INPUT_EXPR:
        return CFG_EXPR_INPUT;
    case NEW_ARRAY_EXPR:
        return CFG_EXPR_NEW_ARRAY;
    }
    UNREACHABLE;
}

struct CFGExpr {

    CFGExprKind kind;
    StaticType type;

    UnaryOperatorKind un_op;
    BinaryOperatorKind bin_op;

    std::string identifier; // used by variables
    Literal value;          //used by literals

    CFGExprId left;
    CFGExprId right;
};

enum CFGStmtKind {
    CFG_DECLARATION,
    CFG_ASSIGNMENT,
    CFG_EXPR,
    CFG_EXPR_GUARD,
    CFG_RETURN,
    CFG_ASSERT,
    CFG_NOP,
};

struct CFGStmt {

    Token name; // declaration
    CFGExprId lhs; // assignments   / true edge of guard
    CFGExprId rhs; // assignments/declarations  / false edge of guard

    CFGExprId expr; // expressions and guards

    CFGStmtKind kind = CFG_NOP;
};

struct CfgNodeId {
    usize id = SIZE_MAX;

    constexpr bool valid() const {
        return id != SIZE_MAX;
    }

    bool operator<(const CfgNodeId& other) const {
        return id < other.id;
    }

    bool operator==(const CfgNodeId& other) const {
        return id == other.id;
    }

};


struct Parents {
    CfgNodeId p_l;
    CfgNodeId p_r;
};

struct Node {
    CFGStmt stmt;

    CfgNodeId true_edge;
    CfgNodeId false_edge;

    Parents parents;

    // used by if/while to store info about where the control flow structure ends.
    // Exit nodes cache the id of the if/while that generated them (to avoid linear lookup)
    union {
        CfgNodeId exit_node;
        CfgNodeId entry_node;
    } control_flow_data {};

    SyntheticPP pp;

    usize id;
};

// used by trace partitioning domain
struct PartitionHint {
    SyntheticPP pp;
};

using PartitionHints = std::map<CfgNodeId, PartitionHint>;

struct CFG {

    std::vector<Node> nodes;
    std::vector<CFGExpr> exprs;

    PartitionHints trace_part_hints;

    CfgNodeId root;
    std::vector<CfgNodeId> exit_points;
    ParsedProgram& parsed_program;

    CfgNodeId add(const Node& n) {
        nodes.push_back(n);
        return {nodes.size() - 1};
    }

    CFGExprId add(const CFGExpr& n) {
        exprs.push_back(n);
        return {exprs.size() - 1};
    }

    const Node& operator[](CfgNodeId id) const {
        assert(id.valid());
        assert(id.id < nodes.size());
        return nodes[id.id];
    }

    const CFGExpr& operator[](CFGExprId id) const {
        assert(id.valid());
        assert(id.id < exprs.size());
        return exprs[id.id];
    }

    const Expr& operator[](ExprId id) const {
        return parsed_program.ast[id];
    }

    const Stmt& operator[](StmtId id) const {
        return parsed_program.ast[id];
    }

    CfgNodeId get_last_node_id() const {
        return CfgNodeId {.id = nodes.size() - 1U};
    }

    auto get_control_flow_range(CfgNodeId begin_id) const {
        assert(begin_id.valid());
        const Node& node = nodes[begin_id.id];
        CfgNodeId end_id = node.control_flow_data.exit_node;
        assert(end_id.valid());

        auto begin = nodes.begin() + begin_id.id;
        assert(begin->id == node.id);
        auto end = nodes.begin() + end_id.id;

        return std::ranges::subrange(begin, end);
    }

};

CFG get_cfg(ParsedProgram& program);

using NodeAnnotator = std::function<std::string(CfgNodeId)>;

std::string dump_cfg_as_dot(const CFG& cfg);
std::string dump_cfg_as_text(CFG cfg);

// finds the set of variables defined inside the specified control flow structure
std::unordered_set<std::string> find_assigned_in_control_flow(const CFG& cfg, CfgNodeId id);

inline std::string cfg_get_full_identifier(const CFG& cfg, const CFGExpr& e) {

        std::string base_identifier = e.identifier;

        if (e.kind == CFG_EXPR_FIELD_ACCESS) {
            std::string tmp = "";
            return cfg_get_full_identifier(cfg, cfg[e.left]) + "." + cfg_get_full_identifier(cfg, cfg[e.right]);
        }
        else {
            assert (e.kind == CFG_EXPR_VARIABLE);
            return base_identifier;
        }

        return base_identifier;
}

