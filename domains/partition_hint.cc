
#include <unordered_set>

PartitionHints find_partition_points(const CFG& cfg,
        const DataflowResult<PartitionHintAnalysis>& result) {

    PartitionHints hints {};
    for (const auto& [id, state] : result.states) {

        assert (id.valid());
        const Node& node = cfg[id];
        if (node.stmt.kind != CFG_NOP) continue;

        assert (node.control_flow_data.entry_node.valid());
        if (!state.live_variables.empty()) {

            CfgNodeId entry = node.control_flow_data.entry_node;
            assert (entry.valid());
            const Node& entry_node = cfg[entry];

            std::unordered_set<std::string> assigned = find_assigned_in_control_flow(cfg, entry);

            for (std::string live_vars : state.live_variables) {
                if (assigned.contains(live_vars)) {
                    PartitionHint hint {.pp = entry_node.pp};
                    hints.insert({entry, hint});
                }
            }
        }
    }
    return hints;
}


