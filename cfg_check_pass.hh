#pragma once


template<StateDomain D>
void run_array_access_check(const CFG& cfg, const std::vector<Check>& checks, const FixpointResult<D>& result) {

    using S = typename D::State;

    for (const Check& check : checks) {

        assert(check.cfg_node.valid());

        const S& state_at_node = result.node_states[check.cfg_node];

    }
}




