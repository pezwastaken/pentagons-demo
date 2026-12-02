#pragma once

struct Check {
    const Node& cfg_node;
    const Expr& expr;
};

std::vector<Check> find_array_access_checks(const CFG& cfg);

