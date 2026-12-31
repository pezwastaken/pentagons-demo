#pragma once

#include <iostream>
#include <deque>

template <DataflowAnalysis D>
void backward_dataflow_fixpoint(const CFG& cfg) {

    using S = typename D::State;

    std::deque<const Node*> que;
    for (const auto& node: cfg.nodes) {
        que.push_back(&node);
    }

    std::map<const Node*, S> results;

    while (!que.empty()) {

        const Node* n = que.back();
        que.pop_back();

        S in {};
        if (n->true_edge.valid()) {
            if (results.contains(&cfg[n->true_edge])) {
                const S& s1 = results.at(&cfg[n->true_edge]);
                in = D::join(in, s1);
            }
        }

        if (n->false_edge.valid()) {
            if (results.contains(&cfg[n->false_edge])) {
                const S& s2 = results.at(&cfg[n->false_edge]);
                in = D::join(in, s2);
            }
        }

        S out = D::transfer(cfg, *n, in);

        if (!results.contains(n)
                || !(D::eq(results.at(n), out))) {

            results[n] = out;
            if (n->parents.p_l.valid()) {
                que.push_back(&cfg[n->parents.p_l]);
            }
            if (n->parents.p_r.valid()) {
                que.push_back(&cfg[n->parents.p_r]);
            }
        }
    }

    for (const auto& [node, state] : results) {
        std::cout << "state for node id: " << node->id << D::dump_state(state)
            << std::endl;
    }

}
