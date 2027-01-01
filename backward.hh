#pragma once

#include <iostream>
#include <deque>

template <DataflowAnalysis D>
DataflowResult<D> backward_dataflow_fixpoint(const CFG& cfg) {

    using S = typename D::State;

    assert (cfg.exit_points.size() > 0);

    std::deque<CfgNodeId> que;
    for (CfgNodeId exit : cfg.exit_points) {
        que.push_back(exit);
    }

    std::map<CfgNodeId, S> results;

    while (!que.empty()) {

        CfgNodeId n_id = que.back();
        que.pop_back();
        assert (n_id.valid());

        const Node& n = cfg[n_id];

        S in {};
        if (n.true_edge.valid()) {
            if (results.contains(n.true_edge)) {
                const S& s1 = results.at(n.true_edge);
                in = D::join(in, s1);
            }
        }

        if (n.false_edge.valid()) {
            if (results.contains(n.false_edge)) {
                const S& s2 = results.at(n.false_edge);
                in = D::join(in, s2);
            }
        }

        S out = D::transfer(cfg, n, in);

        if (!results.contains(n_id)
                || !(D::eq(results.at(n_id), out))) {

            results[n_id] = out;
            if (n.parents.p_l.valid()) {
                que.push_back(n.parents.p_l);
            }
            if (n.parents.p_r.valid()) {
                que.push_back(n.parents.p_r);
            }
        }
    }

    for (const auto& [node_id, state] : results) {
        std::cout << "state for node id: " << node_id.id << D::dump_state(state)
            << std::endl;
    }

    DataflowResult<D> df_res {.states = results};
    return df_res;

}
