#include "core_inc.hh"
#include "core_inc.cc"
#include "domains/partition_hint.hh"
#include "fixpoint.hh"

#include <iostream>
#include <string>


int main() {

    std::string source = read_file("./input.txt");
    std::cout << source << std::endl;
    std::cout << "-------end source-------" << std::endl;

    std::vector<Token> tokens = scan_tokens(source);

    std::cout << "scanned " << tokens.size() << " tokens" << std::endl;

    // for (Token t : tokens) {
    //     std::cout << t.lexeme << std::endl;
    //     std::cout << t.type << std::endl;
    //     std::cout << std::endl;
    // }

    Parser p = Parser {.ast = Ast {}, .tokens = tokens, .errors = {}, .pos = 0U};

    std::cout << "before parser" << std::endl;

    ParsedProgram program = parse_program(p, {});

    std::cout << "program has " << program.inner.size() << " statements" << std::endl;

    for (auto s : program.inner) {
        std::cout << dump_stmt(p.ast, s) << std::endl;
    }

    std::cout << "after parsing dump" << std::endl;

    CFG cfg = get_cfg(program);

    std::string cfg_text = cfg_dump_as_text(cfg);

    std::cout << "===============\n\n" << std::endl;
    std::cout << cfg_text << std::endl;

    std::vector<Check> pending_array_access_checks = find_array_access_checks(cfg);

    // bool done = write_cfg_dot(*program.ast, cfg, "out.dot");

    auto df_result = backward_dataflow_fixpoint<PartitionHintAnalysis>(cfg);
    auto partition_hints = find_partition_points(cfg, df_result);
    for (const auto& [id, hint] : partition_hints) {
        std::cout << "partition hint for id: " << id.id << " at location " << hint.pp.line << std::endl;
    }
    cfg.trace_part_hints = partition_hints;

    auto annotate_dataflow_pass = dataflow_get_cfg_annotator(df_result);

    std::string dot_dataflow_pass = dump_cfg_as_dot(cfg, annotate_dataflow_pass);

    std::cout << dot_dataflow_pass << std::endl;

    auto fixpoint_result = fixpoint_analyze<NonRelational<Interval>>(cfg);

    std::cout << "have results for " << fixpoint_result.asserts_sat.size() << " asserts" << std::endl;

    auto annotate_absint_pass = abs_domain_get_cfg_annotator(fixpoint_result);
    std::string dot_absint_pass = dump_cfg_as_dot(cfg, annotate_absint_pass);

    std::cout << dot_absint_pass << std::endl;

    // for (const auto& [node_id, sat] : fixpoint_result.asserts_sat) {
    //
    //     const Node& node = cfg[node_id];
    //
    //     switch (sat) {
    //     case SAT_UNKNOWN:
    //         std::cerr << "assert at line: " << node.pp.line << " MAY not hold" << std::endl;
    //         break;
    //     case SAT_SAT:
    //         std::cerr << "assert at line: " << node.pp.line << " ALWAYS holds" << std::endl;
    //         break;
    //     case SAT_UNSAT:
    //         std::cerr << "assert at line: " << node.pp.line << " NEVER holds" << std::endl;
    //         break;
    //     case SAT_BOT:
    //         std::cerr << "assert at line: " << node.pp.line << " has bottom state" << std::endl;
    //         break;
    //     }
    // }

    auto array_checks_results = run_array_access_check(cfg, pending_array_access_checks, fixpoint_result);
    for (usize i = 0U; i < array_checks_results.size(); ++i) {
        Satisfiability sat = array_checks_results[i];
        const Check& check = pending_array_access_checks[i];
        std::cout << "array access at line: " << cfg[check.cfg_node].pp.line << " has sat result: " << sat_str(sat) << std::endl;
    }

    // html_dump_fixpoint(cfg, fixpoint_result);
    //
    // arena_destroy(p.arena);

    return 0;
}

