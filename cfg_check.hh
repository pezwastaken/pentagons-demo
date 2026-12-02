#pragma once

struct Check {
    CfgNodeId cfg_node;
    const Expr& expr;
};

std::vector<Check> find_array_access_checks(const CFG& cfg);

