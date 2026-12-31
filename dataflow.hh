#pragma once

enum class Direction {
    FORWARD,
    BACKWARD,
};

template <class A>
concept DataflowAnalysis = requires(const CFG& cfg, const Node& n, typename A::State s) {

    { A::bottom() } -> std::same_as<typename A::State>;
    { A::join(s, s) } -> std::same_as<typename A::State>;
    { A::transfer(cfg, n, s) } -> std::same_as<typename A::State>;
    { A::eq(s, s) } -> std::same_as<bool>;
    { A::dump_state(s) } -> std::same_as<std::string>;

};






