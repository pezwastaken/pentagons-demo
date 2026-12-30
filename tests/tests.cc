
#define CATCH_CONFIG_MAIN   // Catch generates main() for you
#include "catch.hpp"

#include "../core_inc.hh"
#include "../core_inc.cc"

TEST_CASE("interval join", "[intervals]") {
    Interval a {.kind = SOME, .low = 0, .high = 10};
    Interval b {.kind = SOME, .low = 12, .high = 20};

    auto res = Interval::join(a, b);

    REQUIRE(res.kind == SOME);
    REQUIRE(res.low == 0);
    REQUIRE(res.high == 20);
}

TEST_CASE("constant array field access", "[intervals]") {

    std::string source = std::string("int[] a = new int[5];") +
            "int b = a.length;";

    std::vector<Token> tokens = scan_tokens(source);
    REQUIRE(!tokens.empty());

    Parser p = Parser {.ast = Ast {}, .tokens = tokens, .errors = {}, .pos = 0U};
    ParsedProgram program = parse_program(p, {});
    REQUIRE(!program.inner.empty());
    CFG cfg = get_cfg(program);
    REQUIRE(!cfg.nodes.empty());

    auto fixpoint_result = fixpoint_analyze<NonRelational<Interval>>(cfg);
}


/*
 *
 * upper bounds
 *
 */

TEST_CASE("ub top", "[strict upper bounds]") {
    SubDomain::State a = SubDomain::top_state();

    REQUIRE(a.env.empty());
    REQUIRE(a.kind == TOP);
}

TEST_CASE("ub top_join", "[strict upper bounds]") {
    SubDomain::State a = SubDomain::top_state();
    SubDomain::State b = SubDomain::top_state();

    auto c = SubDomain::join(a, b);

    REQUIRE(c.env.empty());
    REQUIRE(c.kind == TOP);
}

TEST_CASE("ub bottom_top_join", "[strict upper bounds]") {
    SubDomain::State a = SubDomain::bot_state();
    SubDomain::State b = SubDomain::top_state();

    auto c = SubDomain::join(a, b);

    REQUIRE(c.env.empty());
    REQUIRE(c.kind == TOP);
}

TEST_CASE("ub bottom_bottom_join", "[strict upper bounds]") {
    SubDomain::State a = SubDomain::bot_state();
    SubDomain::State b = SubDomain::bot_state();

    auto c = SubDomain::join(a, b);

    REQUIRE(c.env.empty());
    REQUIRE(c.kind == BOT);
}

TEST_CASE("ub bottom_some_join", "[strict upper bounds]") {
    SubDomain::State a = SubDomain::bot_state();
    SubDomain::State b = SubDomain::top_state();

    SubDomain::Sub s {.ub = {"x", "y"}};
    b.env.insert(std::make_pair("a", s));
    b.kind = SOME;

    auto c = SubDomain::join(a, b);

    REQUIRE(!c.env.empty());
    REQUIRE(c.kind == SOME);
    REQUIRE(c.env.contains("a"));
    REQUIRE(b.env["a"].ub == c.env["a"].ub);
}


TEST_CASE("ub_some_some_join", "[strict upper bounds]") {
    SubDomain::State a = SubDomain::top_state();
    SubDomain::State b = SubDomain::top_state();
    a.kind = SOME;
    b.kind = SOME;

    SubDomain::Sub s1 {.ub = {"x", "y"}};
    a.env.insert(std::make_pair("a", s1));

    SubDomain::Sub s2 {.ub = {"x", "y", "z"}};
    b.env.insert(std::make_pair("a", s2));

    auto c = SubDomain::join(a, b);

    REQUIRE(!c.env.empty());
    REQUIRE(c.kind == SOME);
    REQUIRE(c.env.contains("a"));
    REQUIRE(a.env["a"].ub == c.env["a"].ub);
}

TEST_CASE("ub_some_some_join_2", "[strict upper bounds]") {
    SubDomain::State a = SubDomain::top_state();
    SubDomain::State b = SubDomain::top_state();
    a.kind = SOME;
    b.kind = SOME;

    SubDomain::Sub s1_1{.ub = {"x", "y"}};
    SubDomain::Sub s1_2 {.ub = {"z"}};
    a.env.insert(std::make_pair("a", s1_1));
    a.env.insert(std::make_pair("b", s1_2));

    SubDomain::Sub s2 {.ub = {"x", "y", "z"}};
    b.env.insert(std::make_pair("a", s2));

    auto c = SubDomain::join(a, b);

    REQUIRE(!c.env.empty());
    REQUIRE(c.kind == SOME);
    REQUIRE(c.env.contains("a"));
    REQUIRE(a.env["a"].ub == c.env["a"].ub);
    REQUIRE(!c.env.contains("b"));
}


TEST_CASE("interval analysis 1", "[intervals]") {

    std::string source = std::string("int a = 10;") +
        "\nassert (a == 10);";

    std::vector<Token> tokens = scan_tokens(source);
    REQUIRE(!tokens.empty());

    Parser p = Parser {.ast = Ast {}, .tokens = tokens, .errors = {}, .pos = 0U};
    ParsedProgram program = parse_program(p, {});
    REQUIRE(!program.inner.empty());
    CFG cfg = get_cfg(program);
    REQUIRE(!cfg.nodes.empty());
    auto fixpoint_result = fixpoint_analyze<NonRelational<Interval>>(cfg);

    for (const auto& [node_id, sat] : fixpoint_result.asserts_sat) {
        REQUIRE(sat == SAT_SAT);
    }
}

/*
 *
 * pentagons
 *
 */

TEST_CASE("pentagons join bot bot", "[pentagons]") {

    Pentagons::State s1 = Pentagons::bot_state();
    Pentagons::State s2 = Pentagons::bot_state();

    Pentagons::State res = Pentagons::join(s1, s2);

    REQUIRE(Pentagons::is_bottom(res));
    REQUIRE(!Pentagons::is_top(Pentagons::join(s1, s2)));
    REQUIRE(!Pentagons::is_reachable(s1));
    REQUIRE(!Pentagons::is_reachable(s1));
    REQUIRE(!Pentagons::is_reachable(Pentagons::join(s1, s2)));
}

TEST_CASE("pentagons leq bot top", "[pentagons]") {

    Pentagons::State s1 = Pentagons::bot_state();
    Pentagons::State s2 = Pentagons::top_state();

    Pentagons::State res = Pentagons::join(s1, s2);
    REQUIRE(Pentagons::is_top(res));
    REQUIRE(!Pentagons::is_bottom(res));
    REQUIRE(Pentagons::leq(s1, s2));
    REQUIRE(!Pentagons::leq(s2, s1));
}

TEST_CASE("pentagons analysis 1", "[pentagons]") {

    std::string source = std::string("int a = 10;") +
        "\nassert (a == 10);";

    std::vector<Token> tokens = scan_tokens(source);
    REQUIRE(!tokens.empty());

    Parser p = Parser {.ast = Ast {}, .tokens = tokens, .errors = {}, .pos = 0U};
    ParsedProgram program = parse_program(p, {});
    REQUIRE(!program.inner.empty());
    CFG cfg = get_cfg(program);
    REQUIRE(!cfg.nodes.empty());
    auto fixpoint_result = fixpoint_analyze<Pentagons>(cfg);

    for (const auto& [node_id, sat] : fixpoint_result.asserts_sat) {
        REQUIRE(sat == SAT_SAT);
    }
}

TEST_CASE("pentagons analysis 2 relational", "[pentagons]") {

    std::string source = std::string("int a = input(0,100);") +
        "\nint b = input(0, 100);" +
        "\nif (a < b) {\n assert(a < b);\n}";

    std::vector<Token> tokens = scan_tokens(source);
    REQUIRE(!tokens.empty());

    Parser p = Parser {.ast = Ast {}, .tokens = tokens, .errors = {}, .pos = 0U};
    ParsedProgram program = parse_program(p, {});
    REQUIRE(!program.inner.empty());
    CFG cfg = get_cfg(program);
    REQUIRE(!cfg.nodes.empty());
    auto fixpoint_result = fixpoint_analyze<Pentagons>(cfg);

    for (const auto& [node_id, sat] : fixpoint_result.asserts_sat) {
        REQUIRE(sat == SAT_SAT);
    }
}




/*
 *
 * trace partitioning
 *
 */

TEST_CASE("trace partitioning partition 1", "[trace partitioning]") {

    using Domain = TracePartitioning<NonRelational<Interval>>;

    Domain::init_token_table();

    Domain::State initial = Domain::initial_state();
    REQUIRE(Domain::tokens.directives.size() == 1);

    PartitionHint hint1 {.pp = {1U}};

    Domain::State out1 = Domain::partition(initial, hint1, true);

    REQUIRE(Domain::tokens.directives.size() == 2);
    REQUIRE(out1.states.size() == 1);

    PartitionHint hint2 {.pp = {2U}};

    Domain::State out2 = Domain::partition(out1, hint2, true);

    REQUIRE(Domain::tokens.directives.size() == 3);
    REQUIRE(out2.states.size() == 1);
}


TEST_CASE("trace partitioning partition 2", "[trace partitioning]") {

    using Domain = TracePartitioning<NonRelational<Interval>>;

    Domain::init_token_table();

    Domain::State initial = Domain::initial_state();
    REQUIRE(Domain::tokens.directives.size() == 1);

    PartitionHint hint1 {.pp = {1U}};

    Domain::State out1 = Domain::partition(initial, hint1, true);

    REQUIRE(Domain::tokens.directives.size() == 2);
    REQUIRE(out1.states.size() == 1);

    PartitionHint hint2 {.pp = {1U}};

    Domain::State out2 = Domain::partition(initial, hint2, false);

    REQUIRE(Domain::tokens.directives.size() == 3);
    REQUIRE(out2.states.size() == 1);

    auto res = Domain::join(out1, out2);

    REQUIRE(Domain::tokens.directives.size() == 3);
    REQUIRE (res.states.size() == 2);
}


TEST_CASE("trace partitioning partition leq 1", "[trace partitioning]") {

    using Domain = TracePartitioning<NonRelational<Interval>>;

    Domain::init_token_table();

    Domain::State initial = Domain::initial_state();
    REQUIRE(Domain::tokens.directives.size() == 1);

    PartitionHint hint1 {.pp = {1U}};

    Domain::State out1 = Domain::partition(initial, hint1, true);

    REQUIRE(Domain::tokens.directives.size() == 2);
    REQUIRE(out1.states.size() == 1);

    // TODO: not too sure about this, double check.
    // one is [empty -> S1'], the other is [l1t_empty -> S1'']
    REQUIRE(!Domain::leq(initial, out1));
}


TEST_CASE("trace partitioning partition leq 2", "[trace partitioning]") {

    using Domain = TracePartitioning<NonRelational<Interval>>;

    Domain::init_token_table();

    Domain::State initial = Domain::initial_state();
    REQUIRE(Domain::tokens.directives.size() == 1);

    PartitionHint hint1 {.pp = {1U}};

    Domain::State out1 = Domain::partition(initial, hint1, true);

    REQUIRE(Domain::tokens.directives.size() == 2);
    REQUIRE(out1.states.size() == 1);

    Domain::State out2 = Domain::join(
            Domain::partition(initial, hint1, true),
            Domain::partition(initial, hint1, false));

    REQUIRE(out2.states.size() == 2);
    REQUIRE(out2.kind == SOME);

    REQUIRE(Domain::leq(out1, out2));
}


