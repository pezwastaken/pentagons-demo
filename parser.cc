#include <iostream>
#include <optional>

struct OpInfo {
    i32 prec;
    bool right_assoc;
};

static inline std::optional<UnaryOperatorKind> get_un_op_kind(TokenType t) {
    switch(t) {
    case MINUS: return OP_UNARY_NEG;
    case BANG: return OP_UNARY_LOG_NEG;
    default:
        UNREACHABLE;
        return std::nullopt;
    }
}

static inline std::optional<BinaryOperatorKind> get_bin_op_kind(TokenType t) {
    switch(t) {
    case PLUS:
        return OP_BINARY_ADD;
    case MINUS:
        return OP_BINARY_DIFF;
    case SLASH:
        return OP_BINARY_DIV;
    case STAR:
        return OP_BINARY_MUL;
    case BANG_EQUAL:
        return OP_BINARY_NE;
    case EQUAL_EQUAL:
        return OP_BINARY_EQ;
    case GREATER:
        return OP_BINARY_GT;
    case GREATER_EQUAL:
        return OP_BINARY_GE;
    case LESS:
        return OP_BINARY_LT;
    case LESS_EQUAL:
        return OP_BINARY_LE;
    case AND:
        return OP_BINARY_LOG_AND;
    case OR:
        return OP_BINARY_LOG_OR;
    default:
        UNREACHABLE;
        return std::nullopt;
    }
}

static inline OpInfo binary_op_info(TokenType t) {

    switch (t) {
    case OR: return OpInfo {2, false};
    case AND: return OpInfo {3, false};
    case BANG_EQUAL:
    case EQUAL_EQUAL: return OpInfo {4, false};
    case GREATER:
    case GREATER_EQUAL:
    case LESS:
    case LESS_EQUAL: return OpInfo {5, false};
    case PLUS:
    case MINUS: return OpInfo {6, false};
    case SLASH:
    case STAR: return OpInfo {7, false};
    default: return OpInfo {-1, false};
    }
}


static inline Token peek(const Parser& parser) {
    return parser.tokens[parser.pos];
}

static inline Token previous(const Parser& parser) {
    return parser.tokens[parser.pos - 1];
}

static inline bool more(const Parser& parser) {
    return peek(parser).type != END_OF_FILE;
}

static inline Token advance(Parser& parser) {
    if (more(parser)) ++parser.pos;
    return previous(parser);
}

static inline bool check_eq(const Parser& parser, TokenType t) {
    return peek(parser).type == t;
}

static inline bool match(Parser& parser, TokenType t) {
    if (!check_eq(parser, t)) return false;
    advance(parser);
    return true;
}

static inline std::optional<Token> expect(Parser& p, TokenType t) {
    if (check_eq(p, t)) return advance(p);
    return std::nullopt;
}

static inline ExprId parse_expr(Parser& parser, i32 min_prec = 1);

static inline ExprId make_literal (Parser& parser, Token t) {
    // Expr* e = arena_new<Expr>(parser.arena);
    Expr e {};
    e.kind = LITERAL_EXPR;
    e.token = t;
    e.type = t.literal.type;
    e.left = ExprId();
    e.right = ExprId();

    return parser.ast.add(e);
}

static inline ExprId make_variable (Parser& parser, Token t) {
    Expr e {};
    e.kind = VARIABLE_EXPR;
    e.token = t;
    e.type = StaticType::make_no_compound(INT);
    e.left = ExprId();
    e.right = ExprId();

    return parser.ast.add(e);
}

static inline ExprId make_binary (Parser& parser, Token op_token, BinaryOperatorKind op, ExprId left, ExprId right) {
    Expr e {};
    e.kind = BINARY_EXPR;
    e.token = op_token;
    e.bin_op = op;
    e.type = StaticType::make_no_compound(INT);
    e.left = left;
    e.right = right;

    return parser.ast.add(e);
}

static inline ExprId make_unary (Parser& parser, Token op_token, ExprId inner) {

    Expr e {};
    e.kind = UNARY_EXPR;
    e.token = op_token;
    e.un_op = get_un_op_kind(op_token.type).value();

    // TODO this should be populated by the typechecker OR
    // could even be done by the parser by simply looking at the operator
    // (- -> int, ! -> bool)
    e.type = StaticType::make_no_compound(INT);
    e.left = inner;
    e.right = ExprId();

    return parser.ast.add(e);
}

static inline ExprId parse_input(Parser& parser) {

    Token kw = advance(parser);
    if (!match(parser, TokenType::LEFT_PAREN)) {
        parser.errors.push_back({.inner = "expected `(` after `input`"});
        return ExprId {};
    }

    ExprId left = parse_expr(parser);
    assert(left.valid());
    if (!match(parser, TokenType::COMMA)) {
        parser.errors.push_back({.inner = "expected `input(lo, hi)`"});
        return ExprId {};
    }

    ExprId right = parse_expr(parser);
    assert(right.valid());

    if (!match(parser, TokenType::RIGHT_PAREN)) {
        parser.errors.push_back({.inner = "expected `)` after `input`"});
        return ExprId {};
    }

    Expr e {};
    e.kind = INPUT_EXPR;
    e.token = kw;
    e.type = StaticType::make_no_compound(INT);
    e.left = left;
    e.right = right;

    return parser.ast.add(e);
}

static inline ExprId parse_new_array(Parser& parser) {

    Token kw = advance(parser);
    assert(kw.lexeme == "new" && kw.type == NEW);

    if (!match(parser, TokenType::INTID)) {
        parser.errors.push_back({.inner = "expected type `int` after `new` for arrays"});
        return ExprId {};
    }

    if (!match(parser, TokenType::LEFT_SQUARE)) {
        parser.errors.push_back({.inner = "expected `[` after `new`"});
        return ExprId {};
    }

    ExprId array_length_expr = parse_expr(parser);
    assert(array_length_expr.valid());

    if (!match(parser, TokenType::RIGHT_SQUARE)) {
        parser.errors.push_back({.inner = "expected `]` after array length expression"});
        return ExprId {};
    }

    Expr e {};
    e.kind = NEW_ARRAY_EXPR;
    e.token = kw;
    e.type = StaticType::make_array(INT);
    e.left = array_length_expr;
    e.right = ExprId();

    return parser.ast.add(e);
}

static inline ExprId parse_atom(Parser& parser) {

    switch (peek(parser).type) {
    case NUMBER:
    case FALSE:
    case TRUE: return make_literal(parser, advance(parser));
    case IDENTIFIER: {

        Token identifier = advance(parser);
        ExprId var_expr_id = make_variable(parser, identifier);

        // field access
        if (match(parser, TokenType::DOT)) {

            // consume field accesses and store them in the `left` expr of the previous one

            if (check_eq(parser, TokenType::IDENTIFIER)) {
                Token accessed_field_token = advance(parser);
                ExprId field_expr = make_variable(parser, accessed_field_token);

                Expr field_access_expr {};
                field_access_expr.kind = FIELD_ACCESS_EXPR;
                field_access_expr.token = DEFAULT_TOKEN;
                field_access_expr.type = StaticType::make_no_compound(INT);
                field_access_expr.left = var_expr_id;
                field_access_expr.right = field_expr;

                return parser.ast.add(field_access_expr);
            }
            else {
                parser.errors.push_back({.inner = "expected identifier after `.`"});
                return ExprId {};
            }
        }

        // array access
        if (match(parser, TokenType::LEFT_SQUARE)) {

            ExprId access_index = parse_expr(parser);
            if (!access_index.valid()) {
                parser.errors.push_back({.inner = "expected expression between `[]`"});
                return ExprId {};
            }

            if (!match(parser, TokenType::RIGHT_SQUARE)) {
                parser.errors.push_back({.inner = "expected `]` after expression"});
                return ExprId {};
            }

            // create a new binary op to access the array, left is the variable, right is the idx
            ExprId res = make_binary(parser, DEFAULT_TOKEN, OP_BINARY_ARRAY_ACCESS, var_expr_id, access_index);
            return res;
        }

        return var_expr_id;
    }
    case INPUT: return parse_input(parser);
    case NEW: return parse_new_array(parser);
    default:
        return ExprId{};
    }
}

static inline ExprId parse_unary(Parser& parser) {

    switch (peek(parser).type) {

    case MINUS:
    case BANG: {
            Token op_token = advance(parser);
            ExprId inner = parse_expr(parser);
            return make_unary(parser, op_token, inner);
    }
    case LEFT_PAREN: {
            Token parens = advance(parser);
            ExprId inner = parse_expr(parser);
            ExprId res = make_unary(parser, parens, inner);
            if (!match(parser, TokenType::RIGHT_PAREN)) {
                // TODO:
                std::cout << "missing right paren" << std::endl;
            }
            return res;
    }
    default:
        return parse_atom(parser);
    }
}

// static inline Expr* parse_function_call(Parser& parser, Expr* fn_identifier) {
//
//     Expr* e = arena_new<Expr>(parser.arena);
//     e->kind = ExprKind::FN_CALL;
//     e->token = fn_identifier->token;
//     e->type = INT;
//
//     // Expr* args = arena_new_array<Expr>(parser.arena, size_t len)
//
//     assert(e->args.size() == 0);
//
//     std::cout << "parsing function call: peek: " << peek(parser).lexeme << std::endl;
//
//     // populate the args of the func call
//     while (!match(parser, TokenType::RIGHT_PAREN)) {
//
//         std::cout << "parsing function call: peek: " << peek(parser).lexeme << std::endl;
//
//         Expr* arg = parse_expr(parser);
//         e->args.push_back(arg);
//
//         if (match(parser, TokenType::RIGHT_PAREN)) {
//             break;
//         }
//         if (!match(parser, TokenType::COMMA)) {
//             parser.errors.push_back(
//                 ParseError {.inner = "each argument should be followed by a `,`"}
//             );
//             return nullptr;
//         }
//     }
//
//     std::cout << "parsed function call to identifier: " << e->token.lexeme
//         << " with " << e->args.size() << " arguments" << std::endl;
//     return e;
// }

static inline ExprId parse_expr(Parser& parser, i32 min_prec) {

    ExprId left = parse_unary(parser);

    while (true) {
        OpInfo info = binary_op_info(peek(parser).type);

        if (info.prec == -1 || info.prec < min_prec)
            break;

        Token op_token = advance(parser);

        int next_min = info.right_assoc ? info.prec : info.prec + 1;
        ExprId right = parse_expr(parser, next_min);

        BinaryOperatorKind op = get_bin_op_kind(op_token.type).value();
        left = make_binary(parser, op_token, op, left, right);
    }

    return left;

}

std::string dump_expr(const Ast& ast, ExprId expr_id) {

    const Expr& expr = ast[expr_id];

    switch (expr.kind) {
    case LITERAL_EXPR:
        return std::string(expr.token.lexeme);
    case VARIABLE_EXPR: {
        assert(!expr.left.valid());
        assert(!expr.right.valid());
        std::string res = std::string(expr.token.lexeme);
        return res;
    }
    case FIELD_ACCESS_EXPR: {
        assert(expr.left.valid());
        assert(expr.right.valid());
        return dump_expr(ast, expr.left) + "." + dump_expr(ast, expr.right);
    }
    case UNARY_EXPR: {
        return " ( " + std::string(expr.token.lexeme) + dump_expr(ast, expr.left) + " ) ";
    }
    case BINARY_EXPR:
        if (expr.bin_op == OP_BINARY_ARRAY_ACCESS)
            return " ( " + dump_expr(ast, expr.left) + " [ " + dump_expr(ast, expr.right) + " ] ) ";
        else
            return " ( " + std::string(expr.token.lexeme) + " " + dump_expr(ast, expr.left) + ", " + dump_expr(ast, expr.right) + " ) ";
    case INPUT_EXPR:
        return " input (" + dump_expr(ast, expr.left) + ", " + dump_expr(ast, expr.right) + " ) ";
    case NEW_ARRAY_EXPR:
        return " new array [ " + dump_expr(ast, expr.left) + " ] ";
    default:
        UNREACHABLE;
    }
}

static inline StmtId parse_statement(Parser& p);

static inline bool parse_possible_arr_decl(Parser& parser) {
    if (match(parser, LEFT_SQUARE)
            && match(parser, RIGHT_SQUARE)) {
        std::cout << "parsing array declaration" << std::endl;
        return true;
    }
    return false;
}

static inline StmtId parse_var_decl(Parser& parser) {

    Token type = advance(parser);
    assert(type.type == INTID);

    bool is_arr = parse_possible_arr_decl(parser);

    bool is_identifier = match(parser, IDENTIFIER);
    assert(is_identifier);
    if (!is_identifier)
        return StmtId {};

    Token name = previous(parser);

    ExprId init;
    if (match(parser, EQUAL)) init = parse_expr(parser);

    assert (init.valid());

    if (!match(parser, SEMICOLON)) return StmtId {};

    Stmt s = Stmt(DECL_STMT, type);
    s.as.decl.expr = init;
    s.as.decl.name = name;

    StmtId res = parser.ast.add(s);
    return res;
}

static inline StmtId parse_assignment_or_expr(Parser& parser) {

    ExprId lhs = parse_expr(parser);
    StmtId res {};

    if (match(parser, EQUAL)) {
        if (parser.ast[lhs].kind != VARIABLE_EXPR) {
            parser.errors.push_back({"assigning a value to an expression that is not an identifier"});
            return StmtId {};
        }


        ExprId init = parse_expr(parser);

        Stmt s = Stmt(ASSIGN_STMT, parser.ast[lhs].token);
        s.as.assign.target = lhs;
        s.as.assign.expr = init;
        res = parser.ast.add(s);
    }
    else {
        Stmt s = Stmt(EXPR_STMT, parser.ast[lhs].token);
        s.as.expr.expr = lhs;
        res = parser.ast.add(s);
    }

    if (!match(parser, SEMICOLON)) return StmtId {};

    return res;
}

static inline StmtId parse_if(Parser& p) {

    Token kw = advance(p);
    assert(kw.type == IF);
    if (!match(p, LEFT_PAREN)) p.errors.push_back({"expected left paren after if"});

    ExprId guard = parse_expr(p);

    if (!match(p, RIGHT_PAREN)) p.errors.push_back({"expected right paren after guard"});

    StmtId then_body = parse_statement(p);
    StmtId else_body {};

    if (match(p, ELSE)) else_body = parse_statement(p);

    Stmt if_stmt (IF_STMT, kw);
    if_stmt.kind = IF_STMT;
    if_stmt.token = kw;
    if_stmt.as.if_stmt.guard = guard;
    if_stmt.as.if_stmt.then_branch = then_body;
    if_stmt.as.if_stmt.else_branch = else_body;

    StmtId res = p.ast.add(if_stmt);
    return res;
}

static inline StmtId parse_assert(Parser& p) {

    Token kw = advance(p);
    assert(kw.type == ASSERT);
    if (!match(p, LEFT_PAREN)) p.errors.push_back({"expected left paren after assert"});

    ExprId guard = parse_expr(p);

    if (!match(p, RIGHT_PAREN)) p.errors.push_back({"expected right paren after assert expr"});

    Stmt assert_stmt (ASSERT_STMT, kw);
    assert_stmt.as.expr.expr = guard;

    if (!match(p, SEMICOLON)) return StmtId {};

    StmtId res = p.ast.add(assert_stmt);
    return res;
}

static inline StmtId parse_while(Parser& p) {

    Token kw = advance(p);
    assert(kw.type == WHILE);
    if (!match(p, LEFT_PAREN)) p.errors.push_back({"expected left paren after while"});

    ExprId guard = parse_expr(p);

    if (!match(p, RIGHT_PAREN)) p.errors.push_back({"expected right paren after guard"});

    StmtId then_body = parse_statement(p);

    Stmt while_stmt (WHILE_STMT, kw);
    while_stmt.as.while_stmt.guard = guard;
    while_stmt.as.while_stmt.then_branch = then_body;

    StmtId res = p.ast.add(while_stmt);
    return res;
}

static inline StmtId parse_block(Parser& p) {

    Token kw = advance(p);
    assert(kw.type == LEFT_BRACE);

    Stmt block_stmt (BLOCK_STMT, kw);

    std::vector<StmtId> children;

    while (!check_eq(p, RIGHT_BRACE) && more(p)) {
        StmtId last = parse_statement(p);
        children.push_back(last);
    }

    if (!match(p, RIGHT_BRACE)) p.errors.push_back({"expected right brace closing block"});

    block_stmt.children = children;
    return p.ast.add(block_stmt);
}

static inline StmtId parse_return(Parser& p) {

    Token kw = advance(p);
    assert(kw.type == RETURN);

    ExprId expr = parse_expr(p);

    if (!match(p, SEMICOLON)) p.errors.push_back({"expected semicolon after return"});

    Stmt ret_stmt (RET_STMT, kw);
    ret_stmt.as.ret_stmt.expr = expr;
    assert (ret_stmt.as.ret_stmt.expr.valid());

    StmtId res = p.ast.add(ret_stmt);
    return res;
}

static inline StmtId parse_statement(Parser& p) {

    switch (peek(p).type) {
        case INTID:
            return parse_var_decl(p);
        case IF:
            return parse_if(p);
        case WHILE:
            return parse_while(p);
        case ASSERT:
            return parse_assert(p);
        case LEFT_BRACE:
            return parse_block(p);
        case RETURN:
            return parse_return(p);
        default:
            return parse_assignment_or_expr(p);
    }
}


ParsedProgram parse_program(Parser& p, std::vector<ParseError> errors) {

    std::vector<StmtId> res;

    while (more(p)) {
        auto s = parse_statement(p);
        res.push_back(s);
    }

    for (const ParseError& error : errors) {
        std::cerr << "PARSE ERROR: " << error.inner << std::endl;
    }

    return ParsedProgram {.inner = res, .ast = &p.ast};
}

static std::string with_indent(u32 c) {
    std::string res = "";
    for (u32 i = 0; i < c; ++i) {
        res += "\t";
    }
    return res;
}

std::string dump_stmt(const Ast& ast, StmtId s_id) {

    static u32 indent_count = 0U;

    assert(s_id.valid());
    const Stmt& s = ast[s_id];

    switch (s.kind) {
    case DECL_STMT:
        return std::string(s.token.lexeme) + " " + std::string(s.as.decl.name.lexeme) + " = " + (dump_expr(ast, s.as.decl.expr));
    case ASSIGN_STMT:
        return std::string(ast[s.as.assign.target].token.lexeme) + " = " + (dump_expr(ast, s.as.assign.expr));
    case EXPR_STMT:
        return (dump_expr(ast, s.as.expr.expr));
    case ASSERT_STMT:
        return ("assert (" + dump_expr(ast, s.as.expr.expr) + ")");
    case RET_STMT:
        assert (s.as.ret_stmt.expr.valid());
        return ("return " + dump_expr(ast, s.as.ret_stmt.expr));
    case IF_STMT: {
        auto res = "if " + dump_expr(ast, s.as.if_stmt.guard)
            + dump_stmt(ast, s.as.if_stmt.then_branch) + "else " +
            (s.as.if_stmt.else_branch.valid() ? dump_stmt(ast, s.as.if_stmt.else_branch) : "{ }");
        return res;
    }
    case WHILE_STMT: {
        auto res = "while " + dump_expr(ast, s.as.while_stmt.guard)
            + dump_stmt(ast, s.as.while_stmt.then_branch);
        return res;
    }
    case BLOCK_STMT:
        {
            std::string res = with_indent(indent_count) + "{\n";
            ++indent_count;

            for (StmtId s_id_children : s.children) {
                res += dump_stmt(ast, s_id_children);
            }

            --indent_count;
            res += with_indent(indent_count) + "\n}\n";
            return res;
        }
    default:
        UNREACHABLE;
    }
}


