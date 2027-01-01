#pragma once

enum class Direction {
    FORWARD,
    BACKWARD,
};

template <class A>
concept DataflowAnalysis = requires(const CFG& cfg, const Node& n, CfgNodeId n_id, typename A::State s) {

    { A::bottom() } -> std::same_as<typename A::State>;
    { A::join(s, s) } -> std::same_as<typename A::State>;
    { A::transfer(cfg, n, s) } -> std::same_as<typename A::State>;
    { A::eq(s, s) } -> std::same_as<bool>;
    { A::dump_state(s) } -> std::same_as<std::string>;
};


template <DataflowAnalysis A>
struct DataflowResult {
    std::map<CfgNodeId, typename A::State> states;
};


using NodeAnnotator = std::function<std::string(CfgNodeId)>;

template <DataflowAnalysis A>
NodeAnnotator dataflow_get_cfg_annotator(const DataflowResult<A>& res) {
    return [&] (CfgNodeId id) -> std::string {
        return A::dump_state(res.states.at(id));
    };
}

