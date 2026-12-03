#pragma once


template<StateDomain D>
std::vector<Satisfiability> run_array_access_check(const CFG& cfg, const std::vector<Check>& checks, const FixpointResult<D>& result) {

    using S = typename D::State;
    std::vector<Satisfiability> results {};
    results.reserve(checks.size());

    for (const Check& check : checks) {

        assert(check.cfg_node.valid());

        const S& state_at_node = result.node_states.at(check.cfg_node);

        assert(check.expr.kind == BINARY_EXPR);
        assert(check.expr.bin_op == OP_BINARY_ARRAY_ACCESS);

        Satisfiability sat = D::run_check(cfg,  state_at_node, check);
        results.push_back(sat);
    }
    return results;
}




