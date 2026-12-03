#pragma once


template<StateDomain D>
Satisfiability run_check(const CFG& cfg, const typename D::State& s, const Check& check) {
    const CFGExpr& e = check.expr;
    return D::satisfies(cfg, s, e);
}


template<StateDomain D>
std::vector<Satisfiability> run_array_access_check(const CFG& cfg, const std::vector<Check>& checks, const FixpointResult<D>& result) {

    using S = typename D::State;
    std::vector<Satisfiability> results {};
    results.reserve(checks.size());

    for (const Check& check : checks) {

        assert(check.cfg_node.valid());

        const S& state_at_node = result.node_states.at(check.cfg_node);

        assert(check.expr.kind == CFG_EXPR_BINARY);
        assert(check.expr.bin_op == OP_BINARY_LT);

        Satisfiability sat = run_check<D>(cfg, state_at_node, check);
        results.push_back(sat);
    }
    return results;
}




